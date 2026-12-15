// Pansélinos - Contrats de l'ère 0 (lot E0-0)
// Contrat 5 : transactions, portefeuille d'équipe et Matrice de Productivité.
//
// GDD §3.2 : vente en Crédits Albédo, achats dans la Matrice partagée tenue par
// le créateur. GDD §3.5 règle 3 : trois monnaies. GDD §4.1 : la Vérité (hôte
// créateur) tient l'économie et la Matrice. GDD §4.4 : transactions
// idempotentes journalisées.
//
// Fourni par E0-4. Lu par E0-3 (vente au dépôt, modificateurs), E0-5
// (simulateur), E0-7 (vues), E0-8 (scan), E0-10 (transport des commandes).
#pragma once

#include "Contracts/PanContractsCore.h"
#include "Contracts/PanTools.h"
#include "Contracts/PanPlayer.h"

#include <string>
#include <vector>

namespace Pan::Contracts
{
	/** Les trois monnaies (GDD §3.5 règle 3). Valeurs stables. */
	enum class Currency : uint8_t
	{
		Credits = 0,        // Crédits Albédo (économie)
		Certification = 1,  // Points de Certification (surface, débloquent les ères)
		Heritage = 2,       // Dossiers Patrimoine (découverte, technologies, lore)
	};

	constexpr int kNumCurrencies = 3;

	/** Montant dans chacune des trois monnaies. */
	struct CurrencyAmounts
	{
		Amount Values[kNumCurrencies] = { 0, 0, 0 };

		constexpr Amount& operator[](Currency C) { return Values[static_cast<int>(C)]; }
		constexpr const Amount& operator[](Currency C) const { return Values[static_cast<int>(C)]; }
	};

	/** Produits vendables. Ère 0 : la poussière brute seulement (Proposition). */
	enum class ProductId : uint32_t
	{
		None = 0,
		RawDust = 1,
	};

	/** Nature d'une transaction. Valeurs stables. */
	enum class TxKind : uint8_t
	{
		None = 0,
		Sale = 1,           // Target = ProductId, Quantity = grammes vendus (vidage de la réserve au dépôt)
		Purchase = 2,       // Target = MatrixNodeId, Quantity = 1
		Scan = 3,           // Target = HeritageObjectId, Quantity = 1 (rapporte un Dossier Patrimoine)
		Certification = 4,  // émise par l'hôte : Target = 0, Quantity = cm² nettoyés à certifier
		Build = 5,          // ajout v1.2 (lot E0-22) : Target = BuildId, Quantity = 1 ; répétable (voir kEra0BuildKeys)
	};

	/** Bâtiments que l'équipe paie pour le hub (ajout v1.2, lot E0-22, à la
	 *  demande du lot E0-18). Contrairement à un nœud de la Matrice, qui ne
	 *  s'achète qu'une fois, un bâtiment s'achète autant de fois que l'équipe
	 *  le veut : chaque balise de dépôt avancé, chaque vestiaire. Le coût de
	 *  chacun se lit dans Data/Balance/hub_ere0.json (« <clé>.cout », lot
	 *  E0-17) ; la Vérité (E0-4) débite ce coût-là, jamais celui qu'un client
	 *  annonce. Ce qui se construit, où et quand, c'est le QG (E0-18) qui le
	 *  décide ; la commande TxKind::Build ne fait que payer.
	 *  Les clés sont celles de Pan::Hq::BuildKindKey : BuildId = KeyToId(clé). */
	inline constexpr const char* kEra0BuildKeys[] = {
		"depot_avance",  // dépôt avancé : balise, pylône, trémie et petit pas de tir (Hq::BuildKind::ForwardDepot)
		"vestiaire",     // vestiaire : 16 casiers de plus au QG (Hq::BuildKind::Changing)
	};

	constexpr int kNumEra0Builds = int(sizeof(kEra0BuildKeys) / sizeof(kEra0BuildKeys[0]));

	/** Commande de transaction, envoyée à la Vérité. */
	struct TxRequest
	{
		CommandId Id;            // séquence du canal « transactions » du joueur
		TxKind Kind = TxKind::None;
		uint32_t Target = 0;
		int64_t Quantity = 0;
		GameTimeMs TimeMs = 0;
	};

	/** Issue d'une transaction. Valeurs stables. */
	enum class TxStatus : uint8_t
	{
		Accepted = 0,
		StaleSequence = 1,      // séquence trop ancienne pour être reconnue
		InsufficientFunds = 2,
		Locked = 3,             // prérequis de la Matrice manquants
		AlreadyOwned = 4,       // nœud déjà acheté
		AlreadyScanned = 5,     // objet déjà scanné par l'équipe
		UnknownTarget = 6,        // Build : bâtiment absent de Data/Balance/hub_ere0.json
		InvalidQuantity = 7,      // Build : Quantity différente de 1
		NotAuthority = 8,       // cette machine ne tient pas l'économie
	};

	/** Enregistrement d'une transaction. Une commande déjà traitée (même
	 *  CommandId) renvoie l'enregistrement d'origine, sans rien changer : le
	 *  client peut renvoyer une commande sans risque de double dépense. Une
	 *  transaction refusée ne change rien et ne prend pas de place au journal. */
	struct TxRecord
	{
		TxRequest Request;
		TxStatus Status = TxStatus::Accepted;
		uint64_t LedgerIndex = 0;  // rang dans le journal à partir de 1 ; 0 si refusée
		CurrencyAmounts Delta;     // variation du portefeuille d'équipe (dépense < 0)

		constexpr bool IsAccepted() const { return Status == TxStatus::Accepted; }
	};

	/** Portefeuille de l'équipe. */
	struct WalletView
	{
		CurrencyAmounts Balances;
		uint64_t LedgerSize = 0;  // nombre de transactions acceptées
	};

	enum class MatrixNodeState : uint8_t
	{
		Locked = 0,     // prérequis manquants
		Available = 1,  // achetable si les fonds suffisent
		Purchased = 2,
	};

	enum class MatrixEffectKind : uint8_t
	{
		UnlockTool = 1,     // Tool devient disponible
		ToolModifier = 2,   // Tool.Stat × Factor
		UnlockMachine = 3,  // Machine devient achetable ou disponible (autolaveuse : fin de slice)
		PlayerModifier = 4, // Joueur.Player × Factor, toute l'équipe (ajout du 15 décembre 2026, PanPlayer.h)
		UnlockFeature = 5,  // Feature devient disponible pour toute l'équipe (ajout du 15 décembre 2026)
	};

	struct MatrixEffect
	{
		MatrixEffectKind Kind = MatrixEffectKind::UnlockTool;
		ToolId Tool = ToolId::None;
		ToolStat Stat = ToolStat::Width;
		Permil Factor = kPermilOne;
		MachineId Machine = MachineId::None;
		PlayerStat Player = PlayerStat::MoveSpeed;  // PlayerModifier
		FeatureId Feature = FeatureId::None;        // UnlockFeature
	};

	/** Nœud de la Matrice tel que l'interface l'affiche. */
	struct MatrixNodeView
	{
		MatrixNodeId Node = 0;
		std::string Key;                       // clé dans Data/Balance/ et la table de chaînes
		MatrixNodeState State = MatrixNodeState::Locked;
		CurrencyAmounts Cost;                  // coût (positif)
		std::vector<MatrixNodeId> Requires;
		std::vector<MatrixEffect> Effects;
	};

	/** Économie de l'équipe, tenue par la Vérité (E0-4). */
	class IEconomyAuthority
	{
	public:
		virtual ~IEconomyAuthority() = default;
		virtual TxRecord Submit(const TxRequest& Request) = 0;
		virtual WalletView GetWallet() const = 0;
		virtual void GetMatrix(std::vector<MatrixNodeView>& Out) const = 0;
		/** Produit des multiplicateurs des nœuds achetés pour cet outil. */
		virtual ToolModifiers GetToolModifiers(ToolId Tool) const = 0;
		virtual bool IsToolUnlocked(ToolId Tool) const = 0;
		virtual bool IsMachineUnlocked(MachineId Machine) const = 0;
		/** Produit des multiplicateurs du joueur achetés (toute l'équipe), plafonnés
		 *  (PanPlayer.h). Par défaut : aucun (ajout du 15 décembre 2026, sans
		 *  obliger les autres réalisations à changer). */
		virtual PlayerModifiers GetPlayerModifiers() const { return PlayerModifiers(); }
		/** Fonction débloquée par la Matrice. Par défaut : aucune. */
		virtual bool IsFeatureUnlocked(FeatureId Feature) const { (void)Feature; return false; }
		/** Empreinte de tout l'état (rejouer le même journal => même empreinte). */
		virtual uint64_t StateHash() const = 0;
	};
}
