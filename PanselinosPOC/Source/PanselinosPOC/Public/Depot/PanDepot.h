// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Dépôt : vide la réserve d'un joueur, conditionne la poussière et la vend.
//
// GDD §3.2 (boucle courte) : je dépose au dépôt -> conditionnement -> vente en
// Crédits Albédo. Le dépôt est tenu par l'hôte (GDD §4.1 : objets) ; la vente
// est une transaction envoyée à la Vérité (E0-4, IEconomyAuthority).
//
// Conditionnement (Proposition) : la poussière part en lots entiers, de sorte
// que chaque vente rapporte exactement prix × quantité en Crédits entiers. Le
// lot est la plus petite masse dont le prix tombe juste :
// 1000 / pgcd(prix au kg, 1000) grammes (100 g à 10 Crédits/kg). Le reste
// attend dans le stock du dépôt et part avec le dépôt suivant. Rien n'est
// perdu, rien n'est arrondi, quel que soit l'arrondi choisi par E0-4.
//
// Commande (Proposition) : « vider au dépôt » voyage sur le canal
// « transactions » du joueur (CommandId). La vente qui en découle porte le
// même CommandId ; un dépôt sans vente (stock sous un lot) laisse donc un trou
// dans la séquence des transactions vue par E0-4. Une commande rejouée (même
// CommandId) renvoie le résultat d'origine sans rien changer.
//
// Mode silo (lot E0-16, hub de l'ère 0, Proposition) : quand bSellOnUnload est
// faux, vider au dépôt ne vend plus rien. Toute la poussière déposée va au
// stock, qui devient le silo du pas de tir : la fusée y puise (TakeStock) et
// l'équipe n'est payée qu'à l'arrivée de la fusée sur Terre. Le mode par
// défaut (vente immédiate) ne change pas, empreinte comprise.
//
// Entiers seulement, sauf la distance au dépôt.
#pragma once

#include "CleaningTools/PanReserve.h"
#include "Contracts/PanContracts.h"

#include <vector>

namespace Pan::Depot
{
	using namespace Pan::Contracts;

	/** Dépôt = KeyToId(clé) (ex. KeyToId("depot_tranquillite")). */
	using DepotId = uint32_t;

	struct DepotConfig
	{
		DepotId Depot = 0;
		Vec3d Position;                      // lune-fixe (m)
		double InteractRadiusM = 4.0;        // Proposition : portée de l'interaction
		ProductId Product = ProductId::RawDust;
		Amount PricePerKg = 0;               // Data/Balance/ (ToolBalance::RawDustPricePerKg)
		bool bSellOnUnload = true;           // faux : mode silo, la fusée vend (lot E0-16)
	};

	/** Commande « vider ma réserve », envoyée par le joueur. */
	struct UnloadRequest
	{
		CommandId Id;  // canal « transactions » du joueur
		DepotId Depot = 0;
		GameTimeMs TimeMs = 0;
	};

	enum class UnloadStatus : uint8_t
	{
		Accepted = 0,
		Malformed = 1,     // séquence nulle
		WrongDepot = 2,    // ce n'est pas ce dépôt
		TooFar = 3,        // joueur hors de portée
		Stale = 4,         // séquence trop ancienne pour être reconnue
	};

	struct UnloadResult
	{
		UnloadRequest Request;
		UnloadStatus Status = UnloadStatus::Accepted;
		bool bReplayed = false;      // commande déjà traitée : résultat d'origine
		MassG DepositedG = 0;        // vidé de la réserve du joueur
		MassG SoldG = 0;             // parti à la vente (multiple du lot)
		Amount ExpectedCredits = 0;  // SoldG × prix / 1000, exact
		bool bHasSale = false;
		TxRecord Sale;               // réponse de E0-4 (si bHasSale)
		MassG StockAfterG = 0;       // reste en attente au dépôt

		bool IsAccepted() const { return Status == UnloadStatus::Accepted; }
	};

	/** Masse d'un lot : plus petite masse (g) dont le prix en Crédits est entier. */
	MassG LotSizeG(Amount PricePerKg);

	class Depot
	{
	public:
		explicit Depot(const DepotConfig& InConfig);

		/** Vide la réserve du joueur dans le stock, vend les lots entiers à la
		 *  Vérité et émet « depot_vide » (si quelque chose a été déposé).
		 *  PlayerFeet : position du joueur connue de l'hôte. Si la Vérité refuse
		 *  la vente, la poussière reste au stock. */
		UnloadResult Unload(const UnloadRequest& Request, const Vec3d& PlayerFeet, CleaningTools::Reserve& PlayerReserve,
			IEconomyAuthority& Economy, IGameEventSink* Events);

		/** Mode silo : retire au plus MaxG du stock pour la fusée et renvoie ce
		 *  qui a été pris. Utilisable aussi en mode vente (reste sous un lot). */
		MassG TakeStock(MassG MaxG);
		/** Remet de la poussière au stock (livraison refusée par la Vérité). */
		void ReturnStock(MassG G);

		bool IsInReach(const Vec3d& PlayerFeet) const;
		/** Portée multipliée par le tuyau de vidage (PlayerModifiers::DepotReach,
		 *  amélioration de la Matrice du 15 décembre 2026). */
		bool IsInReach(const Vec3d& PlayerFeet, Permil ReachFactor) const;
		/** Recale la position (dépôt reposé sur le sol chargé) sans toucher au stock. */
		void SetPosition(const Vec3d& Where) { Cfg.Position = Where; }
		const DepotConfig& Config() const { return Cfg; }
		MassG StockG() const { return Stock; }
		MassG LotG() const { return Lot; }
		MassG TotalDepositedG() const { return TotalDeposited; }
		MassG TotalSoldG() const { return TotalSold; }
		MassG TotalTakenG() const { return TotalTaken; }  // parti vers les fusées (net des retours)
		Amount TotalCredits() const { return TotalCreditsExpected; }
		uint64_t StateHash() const;

		/** Nombre de commandes gardées par joueur pour reconnaître un doublon. */
		static constexpr uint32_t kReplayWindow = 64;

	private:
		struct PlayerLog
		{
			PlayerId Player = kNoPlayer;
			uint32_t HighestSeq = 0;
			std::vector<UnloadResult> Recent;  // au plus kReplayWindow, du plus ancien au plus récent
		};

		PlayerLog& LogOf(PlayerId Player);

		DepotConfig Cfg;
		MassG Lot = 1;
		MassG Stock = 0;
		MassG TotalDeposited = 0;
		MassG TotalSold = 0;
		MassG TotalTaken = 0;
		Amount TotalCreditsExpected = 0;
		std::vector<PlayerLog> Logs;  // triés par joueur
	};
}
