// Pansélinos - Économie de l'ère 0 (lot E0-4)
// La Vérité de l'économie : portefeuille d'équipe à trois monnaies, Matrice de
// Productivité partagée, registre de transactions numérotées et idempotentes,
// sauvegarde. Implémente Pan::Contracts::IEconomyAuthority (contrat 5).
//
// GDD §3.2 (vente en Crédits Albédo, Matrice partagée tenue par le créateur),
// §3.5 règles 3 et 4 (trois monnaies, multiplicateurs composés), §4.1 (la
// Vérité tient l'économie et la Matrice), §4.4 (transactions idempotentes
// journalisées).
//
// Deux rôles :
// - l'hôte créateur (bIsAuthority = true) reçoit les commandes par Submit et
//   tient le registre ;
// - chaque client garde un miroir (bIsAuthority = false) qui rejoue les
//   enregistrements acceptés, dans l'ordre du registre, par ApplyReplicated :
//   même état, même empreinte que l'hôte. Le transport est le travail de E0-10.
//
// C++17 pur, sans exception, sans flottant : même résultat sur chaque PC.
#pragma once

#include "Contracts/PanContracts.h"
#include "Economy/PanEconomyCatalog.h"

#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace Pan::Economy
{
	using namespace Pan::Contracts;

	/** Version du format de sauvegarde de l'économie. */
	constexpr uint32_t kSaveFormatVersion = 1;

	/** Nombre de séquences récentes dont la Vérité garde l'issue, par joueur
	 *  (Proposition E0-4). Une commande plus ancienne que la plus récente
	 *  moins cette fenêtre, et oubliée, est refusée en StaleSequence : jamais
	 *  rejouée, donc jamais de double dépense. Réglage technique, pas
	 *  d'équilibrage. */
	constexpr uint32_t kDefaultDedupWindow = 65536;

	struct EconomyOptions
	{
		bool bIsAuthority = true;
		uint32_t DedupWindow = kDefaultDedupWindow;
	};

	/** Ce que Load a trouvé. */
	struct LoadReport
	{
		bool bOk = false;
		std::string Error;           // vide si bOk
		bool bCatalogChanged = false; // Data/Balance/ a changé depuis la sauvegarde (rééquilibrage)
		uint64_t SavedStateHash = 0;
	};

	class EconomyAuthority final : public IEconomyAuthority
	{
	public:
		explicit EconomyAuthority(const EconomyCatalog& InCatalog, const EconomyOptions& InOptions = EconomyOptions());

		// ---------------------------------------------------------------
		// IEconomyAuthority
		// ---------------------------------------------------------------

		/** Traite une commande. Une commande déjà vue (même CommandId) renvoie
		 *  l'enregistrement d'origine sans rien changer. Une commande refusée ne
		 *  change rien et n'entre pas au registre (LedgerIndex = 0).
		 *  Règles par nature :
		 *  - Sale : Target = ProductId du catalogue, Quantity = g > 0. Crédits =
		 *    plancher((reste + g × prix) / 1000) ; le reste (en milli-Crédits)
		 *    est reporté sur la vente suivante du même produit (Proposition
		 *    E0-4 : rien ne se perd).
		 *  - Purchase : Target = MatrixNodeId, Quantity = 1. Refus dans l'ordre :
		 *    UnknownTarget, AlreadyOwned, Locked, InsufficientFunds.
		 *  - Scan : Target = HeritageObjectId (connu de E0-8 si la liste a été
		 *    donnée), Quantity = 1. Rapporte DossiersPerScan ; AlreadyScanned
		 *    ensuite.
		 *  - Build (contrats v1.2, lot E0-22) : Target = BuildId du catalogue
		 *    (LoadBuildCostsFromJson), Quantity = 1. Répétable : chaque commande
		 *    acceptée débite le coût du catalogue. Refus dans l'ordre :
		 *    UnknownTarget, InvalidQuantity, InsufficientFunds. N'émet aucun
		 *    événement (le QG, E0-18, émet balise_posee ou casier_attribue).
		 *    Voir Economy/PanHqTreasury.h pour le branchement au QG.
		 *  - Certification : émise par l'hôte seul (Player = kNoPlayer, sinon
		 *    NotAuthority), Target = 0, Quantity = cm² > 0. Points =
		 *    plancher((reste + cm²) / cm² par point), reste reporté.
		 *  Seq = 0 : StaleSequence. Nature inconnue : UnknownTarget.
		 *  Miroir client : NotAuthority. */
		TxRecord Submit(const TxRequest& Request) override;
		WalletView GetWallet() const override;
		void GetMatrix(std::vector<MatrixNodeView>& Out) const override;
		/** Produit des multiplicateurs des nœuds achetés pour cet outil, composés
		 *  dans l'ordre du catalogue (pas dans l'ordre d'achat) : le résultat ne
		 *  dépend pas de l'ordre des achats, ni d'une sauvegarde. */
		ToolModifiers GetToolModifiers(ToolId Tool) const override;
		bool IsToolUnlocked(ToolId Tool) const override;
		bool IsMachineUnlocked(MachineId Machine) const override;
		PlayerModifiers GetPlayerModifiers() const override { return PlayerMods; }
		bool IsFeatureUnlocked(FeatureId Feature) const override { return (Features & FeatureBit(Feature)) != 0; }
		uint64_t StateHash() const override;

		// ---------------------------------------------------------------
		// Hôte
		// ---------------------------------------------------------------

		/** Raccourci de l'hôte : soumet une commande sur son propre canal
		 *  (Player = kNoPlayer, séquence tenue ici et sauvegardée). Sert à la
		 *  Certification, et aux ventes si le dépôt (E0-3) les émet côté hôte. */
		TxRecord SubmitAsHost(TxKind Kind, uint32_t Target, int64_t Quantity, GameTimeMs TimeMs);

		/** Certifie des cm² nettoyés (Points de Certification). Raccourci de SubmitAsHost. */
		TxRecord CertifyCleanedArea(AreaCm2 Cm2, GameTimeMs TimeMs);

		/** Objets patrimoniaux scannables (E0-8, IHeritageQuery::GetObjects).
		 *  Tant que la liste n'est pas donnée, tout identifiant non nul est
		 *  accepté (Proposition E0-4, pour travailler sans E0-8). Pas sauvegardé :
		 *  la liste vient des données de E0-8 à chaque chargement. */
		void SetHeritageObjects(const std::vector<HeritageObjectId>& Objects);

		/** Reçoit les événements « vente », « achat », « achat_refuse »,
		 *  « outil_debloque », « machine_debloquee » (hôte seulement, à la
		 *  première issue d'une commande ; jamais pour un doublon). nullptr pour
		 *  ne rien émettre. Le pointeur n'est pas possédé. */
		void SetEventSink(IGameEventSink* Sink) { EventSink = Sink; }

		// ---------------------------------------------------------------
		// Miroir client (E0-10)
		// ---------------------------------------------------------------

		/** Rejoue un enregistrement accepté de l'hôte. Il doit être le suivant du
		 *  registre (LedgerIndex = taille + 1) ; le miroir recalcule l'issue
		 *  avec son catalogue et vérifie qu'il retrouve la même variation.
		 *  Renvoie false sans rien changer sinon (désynchronisation : demander
		 *  un instantané, c'est-à-dire une sauvegarde, à l'hôte). N'émet aucun
		 *  événement : ceux de l'hôte sont diffusés par E0-10. */
		bool ApplyReplicated(const TxRecord& Record);

		// ---------------------------------------------------------------
		// Vues supplémentaires (E0-7, E0-5)
		// ---------------------------------------------------------------

		/** Ce qui manque au portefeuille pour acheter ce nœud (0 partout si les
		 *  fonds suffisent ; coût entier si le nœud est inconnu ou déjà acheté :
		 *  voir l'état dans GetMatrix). */
		CurrencyAmounts MissingFor(MatrixNodeId Node) const;

		/** Spécification de base (catalogue) × modificateurs de la Matrice. */
		ToolSpec GetEffectiveToolSpec(ToolId Tool) const;

		bool IsNodePurchased(MatrixNodeId Node) const { return Owned.count(Node) != 0; }
		bool IsObjectScanned(HeritageObjectId Object) const { return Scanned.count(Object) != 0; }

		/** Registre des transactions acceptées, dans l'ordre (LedgerIndex = i + 1). */
		const std::vector<TxRecord>& GetLedger() const { return Ledger; }
		const EconomyCatalog& GetCatalog() const { return Catalog; }
		bool IsAuthority() const { return Options.bIsAuthority; }

		// ---------------------------------------------------------------
		// Sauvegarde
		// ---------------------------------------------------------------

		/** Instantané binaire, petit-boutiste, indépendant de la machine :
		 *  portefeuille, reports, nœuds achetés, objets scannés, registre
		 *  complet, issues récentes (pour l'idempotence après chargement),
		 *  empreinte du catalogue et de l'état, somme de contrôle. Sert aussi
		 *  d'instantané pour un client qui arrive ou se désynchronise. */
		std::vector<uint8_t> Save() const;

		/** Remplace tout l'état par celui de Bytes. Garde le catalogue et les
		 *  options de cet objet. Si le catalogue n'a pas changé, l'empreinte de
		 *  l'état chargé doit être celle de la sauvegarde (sinon échec). S'il a
		 *  changé (rééquilibrage de Data/Balance/), les soldes sont gardés et
		 *  les effets des nœuds achetés sont relus dans le nouveau catalogue ;
		 *  un nœud acheté qui n'y existe plus fait échouer le chargement. En cas
		 *  d'échec, l'état n'est pas modifié. */
		LoadReport Load(const std::vector<uint8_t>& Bytes);

		/** Rejoue un registre (celui d'une autre Vérité ou d'une sauvegarde) sur
		 *  un état neuf : chaque commande doit être acceptée au même rang avec la
		 *  même variation. Renvoie false et décrit le premier écart sinon. */
		static bool ReplayLedger(const EconomyCatalog& Catalog, const std::vector<TxRecord>& Records,
			EconomyAuthority& OutEconomy, std::string& OutError);

	private:
		struct PlayerChannel
		{
			uint32_t MaxSeq = 0;
			std::map<uint32_t, TxRecord> Recent;  // issues des séquences récentes (acceptées et refusées)
		};

		EconomyCatalog Catalog;
		EconomyOptions Options;
		IGameEventSink* EventSink = nullptr;

		// État de la partie (dans StateHash et la sauvegarde).
		CurrencyAmounts Balances;
		std::set<MatrixNodeId> Owned;
		std::set<HeritageObjectId> Scanned;
		std::map<uint32_t, int64_t> SaleCarryMilliCredits;  // par ProductId : reste en milli-Crédits
		AreaCm2 CertificationCarryCm2 = 0;
		uint32_t HostSeq = 0;
		std::vector<TxRecord> Ledger;
		uint64_t LedgerDigest = 0;

		// Idempotence (sauvegardé, hors StateHash : rejouer le registre seul
		// redonne la même empreinte).
		std::map<PlayerId, PlayerChannel> Channels;

		// Dérivé (recalculé depuis Owned et le catalogue).
		ToolModifiers Mods[kNumEra0Tools];
		bool ToolUnlocked[kNumEra0Tools] = {};
		std::set<MachineId> Machines;
		PlayerModifiers PlayerMods;  // joueur (toute l'équipe), ajout du 15 décembre 2026
		uint32_t Features = 0;       // masque FeatureBit

		// Liste de E0-8 (hors état).
		bool bHasHeritageList = false;
		std::set<HeritageObjectId> HeritageObjects;

		void ResetState();
		void RecomputeDerived();
		/** Calcule l'issue de Request sur l'état courant sans rien modifier :
		 *  statut, variation, effets. */
		TxStatus Evaluate(const TxRequest& Request, CurrencyAmounts& OutDelta, int64_t& OutNewCarry) const;
		/** Applique une issue acceptée (portefeuille, reports, nœuds, registre). */
		void Commit(TxRecord& Record, int64_t NewCarry);
		void Emit(GameEventType Type, const TxRequest& Request, int64_t Value, uint64_t Ref) const;
		void EmitOutcome(const TxRecord& Record) const;
		void Remember(const TxRecord& Record);
	};

	/** Empreinte d'un enregistrement (sert au registre et aux tests). */
	uint64_t HashTxRecord(uint64_t Hash, const TxRecord& Record);

	/** Nom stable d'un statut, pour les journaux (« accepte », « fonds_insuffisants »...). */
	const char* TxStatusName(TxStatus Status);
}
