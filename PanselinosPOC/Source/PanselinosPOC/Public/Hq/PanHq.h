// Pansélinos - QG évolutif (lot E0-18)
// Le QG qui pousse là où l'équipe a atterri, et qui grandit à chaque achat.
//
// Plan du hub validé par Adrien le 15 décembre 2026 (« Le QG vu de dehors »,
// « Un réseau qui suit le front », casiers) et son critère : rendre ce monde
// vivant par notre passage. Rien n'est placé d'avance : chaque module vient
// d'un achat de l'équipe et ne se pose que sur du sol que les joueurs ont
// nettoyé.
//
// Ce que fait ce cœur (C++17 pur, tenu par l'hôte, état répliqué par instantané) :
// 1. Quatre états du QG : Atterrissage, Préfabriqué, Base, QG. L'état est celui
//    du module construit le plus avancé (Data/Hq/qg_ere0.json).
// 2. Capsules de la station Albédo (GDD §3.8) : chaque achat d'outil ou de
//    machine descend en capsule sur une aire du QG ; l'outil est livré à
//    l'atterrissage (Proposition, réglable). Les petites améliorations restent
//    immédiates : elles n'ont pas de capsule.
// 3. Les coques vides deviennent des modules : la coque attend sur l'aire que
//    l'emplacement prévu soit propre, puis devient le hall, la salle du globe,
//    l'atelier ou le garage (Proposition).
// 4. Dépôts avancés : une balise plantée sur du propre, assez loin des autres
//    points de vente, payée par l'équipe ; une capsule y pose pylône, trémie
//    et petit pas de tir (Proposition, défaut retenu du plan : dès le milieu
//    de l'ère 0, pour vendre seulement).
// 5. QG d'attache et casiers : 16 casiers par QG, 16 de plus par vestiaire ;
//    un QG complet renvoie vers un autre (« Votre agence est complète. »).
//
// Ce qu'il ne fait pas : la vente par fusée et le silo (E0-16), les chiffres
// d'équilibrage (E0-17), la carte et le globe (E0-19), la boussole et le mur
// d'équipement (E0-20), les modèles et les sons (E0-21), la colle Unreal
// (intégration sur le PC). Voir tools/hq/INTEGRATION.md.
//
// Commandes : les achats de bâtiments (balise, vestiaire) voyagent sur le canal
// « transactions » du joueur (CommandId) ; rejouer une commande renvoie le
// résultat d'origine sans rien changer ni rien redébiter.
#pragma once

#include "Hq/PanHqData.h"
#include "Hq/PanHqProbe.h"

#include <map>
#include <string>
#include <vector>

namespace Pan::Hq
{
	using HqId = HqKey;          // KeyToId(clé du QG)
	using DepotId = uint32_t;    // même identifiant que Pan::Depot::DepotId (E0-3)

	/** Identifiant d'un dépôt avancé : KeyToId("depot_avance_<rang>"), rang à partir de 1. */
	DepotId ForwardDepotId(uint32_t Rank);

	// ------------------------------------------------------------------------
	// Événements du QG. Ils sont au contrat 6 depuis la v1.2 (lot E0-22), sous
	// les noms ci-dessous, avec GameEventType = 89 + HqEventType (qg_etape = 90
	// ... agence_complete = 100). La colle les relaie au bus par HqEventRelay.
	// ------------------------------------------------------------------------

	enum class HqEventType : uint8_t
	{
		None = 0,
		StageReached = 1,       // qg_etape : Value = HqStage, Ref = HqId
		CapsuleQueued = 2,      // capsule_en_attente : aucune aire libre ; Ref = n° de capsule
		CapsuleDescending = 3,  // capsule_descend : Value = heure d'atterrissage (ms), Ref = n° de capsule
		CapsuleLanded = 4,      // capsule_posee : Ref = n° de capsule
		NodeDelivered = 5,      // livraison : Ref = MatrixNodeId (outil ou machine utilisable)
		SlotNeedsCleaning = 6,  // emplacement_a_nettoyer : Value = part propre (‰), Ref = clé de l'emplacement
		ModuleBuilt = 7,        // module_construit : Value = HqStage après, Ref = clé du module
		BeaconPlaced = 8,       // balise_posee : Value = rang du dépôt, Ref = DepotId
		ForwardDepotOpened = 9, // depot_avance_ouvert : Value = rang du dépôt, Ref = DepotId
		LockerAssigned = 10,    // casier_attribue : Value = n° du casier, Ref = HqId
		AgencyFull = 11,        // agence_complete : Value = 0, Ref = QG proposé (0 : aucun)
	};

	constexpr int kNumHqEventTypes = 11;

	/** Nom stable proposé pour le contrat 6 ; nullptr si inconnu. */
	const char* HqEventName(HqEventType Type);

	struct HqEvent
	{
		HqEventType Type = HqEventType::None;
		PlayerId Player = kNoPlayer;
		GameTimeMs TimeMs = 0;
		int64_t Value = 0;
		uint64_t Ref = 0;
		bool bHasWhere = false;
		Vec3d Where;
	};

	class IHqEventSink
	{
	public:
		virtual ~IHqEventSink() = default;
		virtual void OnHqEvent(const HqEvent& Event) = 0;
	};

	/** Événement du contrat 6 qui correspond (v1.2, lot E0-22) : même joueur,
	 *  heure, Value, Ref et lieu ; type = 89 + HqEventType. None si inconnu. */
	GameEvent HqEventToGameEvent(const HqEvent& Event);

	/** Relais des événements du QG vers le bus de jeu (hôte). À donner à
	 *  HqAuthority comme IHqEventSink ; la coop diffuse ensuite ces événements
	 *  d'hôte comme les autres. Sink non possédé ; nul : rien n'est relayé. */
	class HqEventRelay final : public IHqEventSink
	{
	public:
		explicit HqEventRelay(IGameEventSink* InSink) : Sink(InSink) {}
		void OnHqEvent(const HqEvent& Event) override;

	private:
		IGameEventSink* Sink = nullptr;
	};

	/** Débite l'équipe pour un bâtiment. Achat répétable, donc hors des nœuds
	 *  de la Matrice (un nœud ne s'achète qu'une fois) : TxKind::Build du
	 *  contrat 5 (v1.2). Doit être idempotent sur Id. En jeu : la trésorerie de
	 *  l'économie, Pan::Economy::HqTreasury (Economy/PanHqTreasury.h, lot
	 *  E0-22), qui débite le coût de Data/Balance/hub_ere0.json. */
	class IHqTreasury
	{
	public:
		virtual ~IHqTreasury() = default;
		virtual TxStatus Charge(const CommandId& Id, BuildKind Kind, const CurrencyAmounts& Cost, GameTimeMs TimeMs) = 0;
	};

	// ------------------------------------------------------------------------
	// État répliqué.
	// ------------------------------------------------------------------------

	enum class ModuleState : uint8_t
	{
		Planned = 0,   // rien au sol
		Reserved = 1,  // une capsule l'apporte ou attend sur l'aire : contour fantôme
		Built = 2,
	};

	/** Un emplacement d'un QG (même rang que dans HqData::Slots). */
	struct ModuleRecord
	{
		HqKey Slot = 0;
		HqKey Module = 0;
		ModuleState State = ModuleState::Planned;
		uint32_t Capsule = 0;           // capsule qui l'apporte (0 : aucune)
		PlayerId By = kNoPlayer;        // acheteur de la capsule (plaque du module)
		GameTimeMs BuiltMs = 0;
		Permil LastCleanPermil = 0;     // dernière mesure de l'empreinte
		bool bAskedCleaning = false;    // « emplacement_a_nettoyer » déjà émis
	};

	struct HqSite
	{
		HqId Id = 0;
		std::string Key;
		Vec3d Origin;                   // lune-fixe (m) : le dépôt du QG
		HqStage Stage = HqStage::Landing;
		GameTimeMs FoundedMs = 0;
		std::vector<ModuleRecord> Modules;
	};

	enum class CapsuleState : uint8_t
	{
		Queued = 0,      // aucune aire libre : reste à la station
		Descending = 1,
		Landed = 2,      // coque sur l'aire, en attente d'un emplacement propre
		Done = 3,        // livrée, coque devenue module ou dépôt
	};

	struct Capsule
	{
		uint32_t Id = 0;                // à partir de 1
		CapsuleState State = CapsuleState::Queued;
		BuildKind Build = BuildKind::None;  // None : achat de la Matrice
		MatrixNodeId Node = 0;
		HqId Hq = 0;
		HqKey Pad = 0;                  // 0 : se pose sur une balise
		HqKey TargetSlot = 0;           // 0 : aucun module
		uint32_t DepotRank = 0;         // dépôt avancé apporté (0 : aucun)
		Vec3d LandAt;
		PlayerId By = kNoPlayer;
		GameTimeMs OrderedMs = 0;
		GameTimeMs DepartMs = 0;
		GameTimeMs LandMs = 0;
	};

	struct ForwardDepot
	{
		uint32_t Rank = 0;              // à partir de 1
		DepotId Depot = 0;
		HqId Hq = 0;                    // QG le plus proche à la fondation
		Vec3d Where;
		PlayerId FoundedBy = kNoPlayer;
		GameTimeMs FoundedMs = 0;
		bool bOpen = false;             // vrai quand la capsule est posée
		uint32_t Capsule = 0;
	};

	struct LockerRecord
	{
		PlayerId Player = kNoPlayer;
		HqId Hq = 0;
		uint32_t Number = 0;            // à partir de 1
	};

	/** Un point où l'on vide sa réserve (pour E0-16, la boussole d'E0-20 et la carte d'E0-19). */
	struct SalePoint
	{
		DepotId Depot = 0;              // dépôt du QG : DepotId donné à AddHq
		bool bHq = false;
		HqId Hq = 0;
		Vec3d Where;
	};

	// ------------------------------------------------------------------------
	// Commandes.
	// ------------------------------------------------------------------------

	enum class BuildStatus : uint8_t
	{
		Accepted = 0,
		Malformed = 1,     // séquence nulle
		UnknownHq = 2,
		Locked = 3,        // l'état du QG ne le permet pas encore
		TooClose = 4,      // trop près d'un QG ou d'un dépôt
		NotClean = 5,      // empreinte pas assez propre
		NoSlot = 6,        // plus d'emplacement libre pour ce module
		Refused = 7,       // la trésorerie a refusé (voir Tx)
	};

	struct BeaconRequest
	{
		CommandId Id;      // canal « transactions »
		Vec3d Where;       // pied de la balise, lune-fixe
		GameTimeMs TimeMs = 0;
	};

	struct ChangingRequest
	{
		CommandId Id;      // canal « transactions »
		HqId Hq = 0;
		GameTimeMs TimeMs = 0;
	};

	struct BuildResult
	{
		CommandId Id;
		BuildKind Kind = BuildKind::None;
		BuildStatus Status = BuildStatus::Accepted;
		TxStatus Tx = TxStatus::Accepted;
		bool bReplayed = false;
		uint32_t Capsule = 0;
		uint32_t DepotRank = 0;
		DepotId Depot = 0;
		Permil MeasuredPermil = 0;     // part propre mesurée (balise)
		double NearestM = 0.0;         // distance au point de vente le plus proche (balise)

		bool IsAccepted() const { return Status == BuildStatus::Accepted; }
	};

	enum class HomeStatus : uint8_t
	{
		Accepted = 0,
		AlreadyHome = 1,
		Full = 2,          // « Votre agence est complète. » : voir Suggested
		UnknownHq = 3,
	};

	struct HomeResult
	{
		HomeStatus Status = HomeStatus::Accepted;
		HqId Hq = 0;
		uint32_t Number = 0;
		HqId Suggested = 0;  // QG le plus proche qui a de la place (0 : aucun)
	};

	// ------------------------------------------------------------------------
	// L'autorité du QG (hôte), ou sa copie (client, via ApplySnapshot).
	// ------------------------------------------------------------------------

	class HqAuthority
	{
	public:
		/** Data doit vivre plus longtemps que l'autorité. Events peut être nul. */
		HqAuthority(const HqData& InData, IHqEventSink* InEvents);

		/** Fonde un QG à l'endroit de l'atterrissage (Origin = dépôt du QG, DepotId
		 *  d'E0-3). Pose les modules initiaux (état Atterrissage). Renvoie son id,
		 *  0 si la clé existe déjà. */
		HqId AddHq(const std::string& Key, const Vec3d& Origin, DepotId HqDepot, GameTimeMs NowMs);

		/** Achat accepté par la Vérité (événement « achat » d'E0-4, Ref = nœud).
		 *  Crée la capsule si le nœud en a une ; rien sinon (amélioration
		 *  immédiate). Idempotent : un nœud n'a qu'une capsule. La capsule va au
		 *  QG d'attache de l'acheteur, ou au premier QG. Renvoie le n° de capsule. */
		uint32_t OnMatrixPurchase(MatrixNodeId Node, PlayerId Buyer, GameTimeMs NowMs);

		/** Le joueur plante une balise de dépôt avancé. */
		BuildResult PlaceBeacon(const BeaconRequest& Request, const IFootprintProbe& Probe, IHqTreasury& Treasury);

		/** Achat d'un vestiaire (16 casiers de plus) pour un QG. */
		BuildResult BuyChanging(const ChangingRequest& Request, IHqTreasury& Treasury);

		/** Arrivée d'un joueur : garde son casier (partie sauvegardée), sinon lui
		 *  en donne un au premier QG qui a de la place, sinon le met en attente. */
		HomeResult OnPlayerJoined(PlayerId Player, GameTimeMs NowMs);

		/** Le joueur choisit son QG d'attache (comme une affectation d'entreprise). */
		HomeResult ChooseHome(PlayerId Player, HqId Hq, GameTimeMs NowMs);

		/** Fait avancer capsules, constructions et casiers en attente. */
		void Tick(GameTimeMs NowMs, const IFootprintProbe& Probe);

		// --- Lecture ---
		const HqData& Data() const { return Cfg; }
		const std::vector<HqSite>& Sites() const { return SitesList; }
		const HqSite* FindHq(HqId Hq) const;
		const std::vector<Capsule>& Capsules() const { return CapsuleList; }
		const std::vector<ForwardDepot>& ForwardDepots() const { return Depots; }
		const std::vector<LockerRecord>& Lockers() const { return LockerList; }
		const std::vector<PlayerId>& WaitingPlayers() const { return Waiting; }
		const LockerRecord* LockerOf(PlayerId Player) const;
		uint32_t LockerCapacity(HqId Hq) const;
		uint32_t LockersUsed(HqId Hq) const;
		/** État le plus avancé de tous les QG de l'équipe. */
		HqStage TeamStage() const;
		/** Vrai si l'outil ou la machine de ce nœud peut servir : nœud sans
		 *  capsule, capsule posée, ou livraison à l'achat (bToolOnLanding faux).
		 *  Ne dit pas si le nœud est acheté : c'est la Matrice (E0-4). */
		bool IsNodeDelivered(MatrixNodeId Node) const;
		/** Points de vente : QG puis dépôts avancés ouverts, par rang. */
		void GetSalePoints(std::vector<SalePoint>& Out) const;
		/** Position lune-fixe d'un emplacement ou d'une aire d'un QG. */
		Vec3d LocalToWorld(const HqSite& Site, int32_t EastCm, int32_t NorthCm) const;
		Vec3d SlotWorld(const HqSite& Site, const SlotDef& Slot) const;
		/** Altitude d'une capsule au-dessus de son point d'atterrissage (m) :
		 *  décélération constante, vitesse nulle au contact. */
		double CapsuleAltitudeM(const Capsule& Cap, GameTimeMs NowMs) const;
		/** Lumières du QG visibles la nuit (la colle les allume au coucher du Soleil). */
		bool HasNightLights(const HqSite& Site) const { return Site.Stage >= Cfg.NightLightsStage; }
		bool HasVisibleLockers(const HqSite& Site) const { return Site.Stage >= Cfg.LockersVisibleStage; }

		// --- Réplication et sauvegarde ---
		/** Instantané de tout l'état répliqué (petit-boutiste, indépendant de la machine). */
		void WriteSnapshot(std::vector<uint8_t>& Out) const;
		/** Remplace l'état par un instantané (client, chargement). Faux si illisible :
		 *  l'état ne change pas. Le journal des commandes n'en fait pas partie. */
		bool ApplySnapshot(const std::vector<uint8_t>& In);
		/** Empreinte de l'état répliqué (hash de l'instantané). */
		uint64_t StateHash() const;

	private:
		void Emit(HqEventType Type, PlayerId Player, GameTimeMs NowMs, int64_t Value, uint64_t Ref, const Vec3d* Where = nullptr);
		HqSite* FindHqMut(HqId Hq);
		ModuleRecord* FindRecord(HqSite& Site, HqKey Slot);
		int FindFreeSlot(const HqSite& Site, HqKey Module) const;
		bool PadBusy(HqId Hq, HqKey Pad) const;
		bool TryDepart(Capsule& Cap, GameTimeMs NowMs);
		void Land(Capsule& Cap, GameTimeMs NowMs);
		bool TryBuild(Capsule& Cap, GameTimeMs NowMs, const IFootprintProbe& Probe);
		void RefreshStage(HqSite& Site, GameTimeMs NowMs);
		uint32_t SmallestFreeLocker(HqId Hq) const;
		HqId SuggestHome(const Vec3d& From) const;
		void AssignWaiting(GameTimeMs NowMs);
		const BuildResult* FindReplay(const CommandId& Id) const;
		BuildResult Remember(const BuildResult& Result);

		const HqData& Cfg;
		IHqEventSink* Events = nullptr;

		std::vector<HqSite> SitesList;
		std::vector<DepotId> HqDepots;          // même rang que SitesList
		std::vector<Capsule> CapsuleList;
		std::vector<ForwardDepot> Depots;
		std::vector<LockerRecord> LockerList;   // triés par joueur
		std::vector<PlayerId> Waiting;          // ordre d'arrivée
		std::vector<MatrixNodeId> Delivered;    // nœuds livrés, triés
		GameTimeMs NextCheckMs = 0;

		std::map<uint64_t, BuildResult> Journal; // commandes déjà traitées (hôte seulement)
	};
}
