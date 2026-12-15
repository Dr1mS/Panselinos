// Pansélinos - Visière (lot E0-7)
// Modèle de la visière : ce qu'il faut afficher, calculé à partir des vues des
// autres lots, et les commandes que l'interface envoie (achat, choix d'outil).
//
// C++17 pur, aucun en-tête Unreal : testé hors moteur (tools/ui/). La colle
// Unreal (APanVisorHUD, widgets Slate) remplit VisorInputs à partir des vues
// des lots E0-1, E0-3, E0-4, E0-6 et E0-8, appelle Update, puis dessine Frame()
// sans rien décider elle-même.
//
// Règles (découpage, fiche E0-7, et contrats) :
// - l'interface ne lit que des vues et n'envoie que des commandes : un achat
//   sort d'ici sous forme de TxRequest, que la colle confie au routeur de
//   commandes (E0-10) ou à la Vérité (solo, hôte) ; jamais d'appel direct ;
// - tous les textes sont des clés de tables de chaînes (PanVisorText.h) ;
// - la propreté s'affiche en m², pas en pourcentage de cellule : l'octet d'une
//   cellule de ~1,5 km² ne bouge pas de toute l'ère 0 (constat E0-0) ;
// - leçons de MoonScape (document de gameplay) : l'objectif courant toujours
//   affiché avec son repère, une seule aide de touche à la fois, le débit de
//   l'équipe avant le sien, au plus 3 messages courts à l'écran, aucun outil
//   n'a de touche à lui (le choix d'outil se fait sur la visière).
//
// Ce qui n'est pas dans le GDD (disposition, seuils, fenêtres de temps,
// choix du prochain achat) est une Proposition de ce lot, voir tools/ui/README.md.
//
// Hub de l'ère 0 (lot E0-20, qui reprend ce dossier) : boussole en haut de la
// visière, livraison en route, pourcentage de la Lune, achat au mur
// d'équipement du QG et marque du prochain achat (PanVisorHub.h). Sans
// boussole ni mur fournis par la colle, la visière se comporte comme celle
// d'E0-7 (POC sans QG).
#pragma once

#include "Contracts/PanContracts.h"
#include "UI/PanVisorHub.h"
#include "UI/PanVisorText.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::Visor
{
	namespace Ct = Pan::Contracts;

	// ------------------------------------------------------------------------
	// Réglages (Propositions, à caler au premier playtest)
	// ------------------------------------------------------------------------

	struct VisorSettings
	{
		Ct::GameTimeMs RateWindowMs = 10000;      // fenêtre du débit en m²/s (lissage)
		Ct::GameTimeMs ToastMs = 4000;            // durée d'un message court
		int MaxToasts = 3;                        // messages courts à l'écran au plus
		Ct::GameTimeMs MergeSalesMs = 2500;       // ventes rapprochées : un seul message
		Ct::GameTimeMs CodexMs = 15000;           // fiche de codex après un scan
		Ct::GameTimeMs ZoneRefusalMs = 2500;      // bandeau « outils coupés » après un refus en zone
		Ct::GameTimeMs EndBannerMs = 20000;       // bandeau de fin de l'ère 0
		Ct::GameTimeMs PurchasePendingMs = 4000;  // « achat en cours » sans réponse de l'hôte
		double ZoneWarnM = 25.0;                  // bandeau d'approche d'une zone patrimoniale
		double MarkerHereM = 8.0;                 // en deçà : « vous y êtes »
		int32_t ReserveAlmostPermil = 900;        // réserve presque pleine
		int32_t NeighborDiffPermil = 50;          // cellule voisine montrée si elle est plus sale de 5 points
		HubSettings Hub;                          // boussole, mur d'équipement, livraison (E0-20)
	};

	// ------------------------------------------------------------------------
	// Entrées (une photo des vues, prise par la colle à chaque mise à jour)
	// ------------------------------------------------------------------------

	enum class ObjectiveUnit : uint8_t
	{
		Count = 0,  // nombre d'événements
		Area = 1,   // cm², affichés en m²
	};

	enum class ObjectiveMarker : uint8_t
	{
		None = 0,
		World = 1,   // un point du monde (dépôt, chantier, site)
		Matrix = 2,  // l'écran de la Matrice
	};

	/** Objectif courant (E0-6 : ObjectiveView et ObjectiveDef). */
	struct ObjectiveInput
	{
		bool bValid = false;
		Ct::ObjectiveView View;                    // titre (clé Narrative), progression, marqueur
		ObjectiveUnit Unit = ObjectiveUnit::Count;
		ObjectiveMarker Marker = ObjectiveMarker::None;
		/** Ce que l'objectif fait acheter, s'il y a lieu (outil_debloque / machine_debloquee). */
		Ct::ToolId TargetTool = Ct::ToolId::None;
		Ct::MachineId TargetMachine = Ct::MachineId::None;
	};

	/** Un outil de l'ère 0 tel que la visière le propose (E0-3 : ToolCatalog). */
	struct ToolChoice
	{
		Ct::ToolId Tool = Ct::ToolId::None;
		bool bUnlocked = false;
		Ct::ToolSpec Effective;  // spécification effective (base × modificateurs)
	};

	/** Cellule voisine (contrat 1) et sa direction depuis la cellule du joueur. */
	struct NeighborCell
	{
		Ct::CellView View;
		int Direction = 0;  // 0 = nord, 1 = nord-est... 7 = nord-ouest
	};

	/** Libellés des touches, fournis par la colle (le schéma vient de E0-3). */
	struct KeyLabels
	{
		VisorText Visor = Ui("touche.visiere");
		VisorText Interact = Ui("touche.interagir");
		VisorText Primary = Ui("touche.principale");
	};

	struct VisorInputs
	{
		Ct::GameTimeMs NowMs = 0;  // horloge de partie
		bool bHasPosition = false;
		Ct::Vec3d Position;        // joueur local, repère lune-fixe (m)

		ObjectiveInput Objective;

		bool bHasLine = false;
		Ct::PenelopeLineView Line;  // ligne de P.É.N.É.L.O.P.E. en cours (E0-6)

		bool bHasTool = false;
		Ct::PlayerToolView Tool;    // outil équipé, réserve, cm² du joueur (E0-3)
		ToolChoice Tools[Ct::kNumEra0Tools];
		int NumTools = 0;

		bool bHasTeam = false;
		Ct::AreaCm2 TeamCleanedCm2 = 0;  // surface de l'équipe (E0-1)
		int NumPlayers = 1;

		bool bHasCell = false;
		Ct::CellView Cell;               // cellule du joueur (E0-1)
		NeighborCell Neighbors[8];
		int NumNeighbors = 0;

		bool bHasEconomy = false;
		Ct::WalletView Wallet;                     // portefeuille de l'équipe (E0-4)
		std::vector<Ct::MatrixNodeView> Matrix;    // nœuds de la Matrice (E0-4)

		bool bHasDepot = false;
		Ct::Vec3d Depot;            // dépôt le plus proche (E0-3)
		bool bDepotInReach = false;

		/** Dernier refus de passage du joueur local vu par la colle (CleanRefusal),
		 *  utile tant que le bus d'événements n'est pas branché. */
		uint8_t LastRefusal = 0;
		Ct::GameTimeMs LastRefusalMs = -1;

		KeyLabels Keys;

		// --- Hub de l'ère 0 (E0-20) -------------------------------------------

		/** Cap du regard (0 = nord, 90 = est). Sans lui, pas de boussole : le
		 *  repère de l'objectif redevient un texte (« 230 m au nord-est »). */
		bool bHasHeading = false;
		double HeadingDeg = 0.0;
		/** QG, dépôts avancés, capsules, coéquipiers, station (PanHubVisorSources.h). */
		std::vector<CompassMarkerInput> Markers;
		/** Mur d'équipement du QG d'attache. Avec lui, on n'achète qu'au mur
		 *  (Tab consulte et marque partout) ; sans lui, partout comme en E0-7. */
		bool bHasWall = false;
		Ct::Vec3d Wall;
		/** Pas de tir et fusées en vol (E0-16, PanHubVisorLaunch.h). */
		LaunchInput Launch;
	};

	// ------------------------------------------------------------------------
	// Sortie : la trame de la visière
	// ------------------------------------------------------------------------

	/** En haut à gauche : que faire maintenant. */
	struct ObjectiveBlock
	{
		bool bVisible = false;
		VisorText Label;               // « OBJECTIF »
		VisorText Title;               // clé de la table de P.É.N.É.L.O.P.E.
		VisorText Progress;            // « 312,4 m² / 1 000 m² » ; vide si l'objectif n'a qu'une étape
		int32_t ProgressPermil = 0;
		bool bProgressBar = false;
		VisorText Marker;              // « Repère : 230 m au nord-est », ou l'invitation à ouvrir la Matrice
		Tone MarkerTone = Tone::Dim;
		bool bWorldMarker = false;     // la colle dessine le repère dans le monde
		Ct::Vec3d MarkerWhere;
		VisorText MarkerDistance;      // texte sous le repère dans le monde
	};

	/** En haut à droite : le compteur d'équipe d'abord (document de gameplay). */
	struct TeamBlock
	{
		bool bVisible = false;
		VisorText Label;      // « ÉQUIPE · 4 joueurs »
		VisorText TeamRate;   // « 1,84 m²/s »
		VisorText OwnRate;    // « Vous : 0,61 m²/s »
		VisorText TeamTotal;  // « Nettoyé : 312,4 m² »
		VisorText Cell;       // « Cellule : 48,2 m² nettoyés sur 1,52 km² »
		VisorText Neighbor;   // vide tant que les cellules voisines se valent
		VisorText MoonShare;  // « soit 0,000 000 022 363 % de la Lune » (E0-20, décision d'Adrien)
		int64_t TeamRateMm2PerS = 0;
		int64_t OwnRateMm2PerS = 0;
	};

	/** En bas à gauche : l'outil et la réserve. */
	struct ToolBlock
	{
		bool bVisible = false;
		VisorText ToolName;
		VisorText Label;          // « RÉSERVE »
		VisorText Reserve;        // « 320 / 500 g »
		int32_t ReservePermil = 0;
		Tone ReserveTone = Tone::Normal;
		VisorText Hint;           // « Réserve pleine : videz-la au dépôt (E), 230 m au nord »
	};

	/** En bas à droite : les monnaies et le prochain achat. */
	struct WalletBlock
	{
		bool bVisible = false;
		VisorText Credits;        // « 1 240 CA »
		VisorText Others;         // « 31 PC · 1 DP » (vide si nuls)
		VisorText NextPurchase;   // « Prochain achat : Balayette · il manque 3 CA »
		Tone NextTone = Tone::Normal;
	};

	struct Banner
	{
		bool bVisible = false;
		VisorText Text;
		Tone BannerTone = Tone::Normal;
	};

	struct Subtitle
	{
		bool bVisible = false;
		VisorText Speaker;  // « P.É.N.É.L.O.P.E. »
		VisorText Text;     // clé de la table de P.É.N.É.L.O.P.E.
	};

	struct Toast
	{
		VisorText Text;
		Tone ToastTone = Tone::Normal;
		Ct::GameTimeMs UntilMs = 0;
	};

	struct CodexCard
	{
		bool bVisible = false;
		VisorText Label;   // « CODEX »
		VisorText Title;   // clé patrimoine.<objet>.nom
		VisorText Body;    // clé codex.<objet>
	};

	/** Une ligne de l'écran de la Matrice. */
	struct MatrixRow
	{
		Ct::MatrixNodeId Node = 0;
		Ct::MatrixNodeState State = Ct::MatrixNodeState::Locked;
		VisorText Name;        // « Balayette », « Balayette : vitesse ×1,5 »
		VisorText Effect;      // « Débit : 0,05 → 0,075 m²/s »
		VisorText Cost;        // « 150 CA »
		VisorText Status;      // « Acquis », « Il manque 12 CA », « Nécessite : Balayette », « Achat en cours… »
		Tone StatusTone = Tone::Dim;
		bool bAffordable = false;
		bool bHighlighted = false;  // le prochain achat conseillé
		bool bSelected = false;
		bool bPending = false;
		bool bMarked = false;       // marqué par le joueur comme prochain achat (E0-20)
	};

	struct ToolRow
	{
		Ct::ToolId Tool = Ct::ToolId::None;
		VisorText Name;
		VisorText Rate;       // « 0,05 m²/s »
		bool bUnlocked = false;
		bool bEquipped = false;
		VisorText Action;     // « Équipé » ou « Équiper »
	};

	/** Écran de la Matrice, ouvert par la touche de la visière. */
	struct MatrixScreen
	{
		bool bOpen = false;
		VisorText Title;
		VisorText Balance;    // « Solde de l'équipe : 1 240 CA · 31 PC »
		VisorText Legend;
		VisorText ToolsLabel;
		std::vector<ToolRow> Tools;
		std::vector<MatrixRow> Rows;
		int Highlighted = -1;  // indice dans Rows
		int Selected = -1;
		VisorText BuyLabel;    // « Acheter »
		bool bCanBuySelected = false;
		VisorText SelectedStatus;
		VisorText CloseHint;   // « Tab : fermer »
		uint64_t Signature = 0;  // change quand la liste change (la colle reconstruit alors ses widgets)

		// Hub (E0-20) : loin du mur, la Matrice se consulte et se marque ; au mur, elle s'achète.
		bool bAtWall = false;
		bool bConsultOnly = false;   // vrai : « Acheter » caché, « Marquer » à la place
		VisorText WallHint;          // « Achat au mur d'équipement du QG · 230 m »
		VisorText MarkLabel;         // « Marquer » ou « Retirer la marque »
		bool bCanMarkSelected = false;
		bool bSelectedMarked = false;
	};

	struct VisorFrame
	{
		Ct::GameTimeMs NowMs = 0;
		ObjectiveBlock Objective;
		TeamBlock Team;
		ToolBlock ToolPanel;
		WalletBlock Wallet;
		Banner HeritageBanner;   // « Zone patrimoniale : outils coupés à moins de 75 m du module »
		Banner EndBanner;        // autolaveuse débloquée
		Subtitle Line;
		std::vector<Toast> Toasts;  // le plus récent d'abord
		CodexCard Codex;
		VisorText KeyHint;       // une seule aide de touche à la fois
		MatrixScreen Matrix;
		CompassFrame Compass;    // haut centre (E0-20)
		DeliveryBlock Delivery;  // bas droite, au-dessus des Crédits (E0-20)
	};

	// ------------------------------------------------------------------------
	// Outils
	// ------------------------------------------------------------------------

	/** Débit mesuré sur une fenêtre glissante, en entiers (mm²/s). */
	class RateMeter
	{
	public:
		explicit RateMeter(Ct::GameTimeMs InWindowMs = 10000) : WindowMs(InWindowMs) {}
		void Reset();
		/** Ajoute un échantillon (horloge croissante ; un retour en arrière remet à zéro). */
		void Sample(Ct::GameTimeMs NowMs, Ct::AreaCm2 TotalCm2);
		/** Débit sur la fenêtre, en mm²/s (1 m²/s = 1 000 000). 0 tant que la fenêtre fait moins d'une seconde. */
		int64_t RateMm2PerS() const;

	private:
		struct Point
		{
			Ct::GameTimeMs T;
			Ct::AreaCm2 A;
		};
		Ct::GameTimeMs WindowMs;
		std::vector<Point> Points;
	};

	/** Aire : « 3,47 m² », « 312,4 m² », « 12 480 m² », « 1,25 km² » (tronquée : jamais plus que fait). */
	VisorText AreaText(Ct::AreaCm2 Cm2);
	/** Débit : « 0,002 m²/s », « 1,84 m²/s », « 12,5 m²/s » (arrondi). */
	VisorText RateText(int64_t Mm2PerS);
	/** Masse : « 850 g », « 3,2 kg » (tronquée). */
	VisorText MassText(Ct::MassG Grams);
	/** Réserve « 320 / 500 g » ou « 3,2 / 8 kg » (même unité des deux côtés). */
	VisorText ReserveText(Ct::MassG Grams, Ct::MassG CapacityG);
	/** Distance : « 7 m », « 230 m », « 1,4 km ». */
	VisorText DistanceText(double Meters);
	VisorText AmountText(Ct::Currency Currency, Ct::Amount Value);
	/** Montants non nuls joints par « + » (« 60 000 CA + 1 000 PC ») ; « 0 CA » si tout est nul. */
	VisorText CostText(const Ct::CurrencyAmounts& Amounts);
	/** « ×1,5 ». */
	VisorText FactorText(Ct::Permil Factor);
	VisorText ToolName(Ct::ToolId Tool);
	VisorText MachineName(Ct::MachineId Machine);
	/** Direction sur 8 secteurs de 45° : 0 = nord, 1 = nord-est... (East, North dans le plan tangent). */
	int CompassSector(double EastM, double NorthM);
	VisorText DirectionText(int Sector);
	/** Nom d'un nœud de la Matrice : « matrice.<clé> » s'il existe dans la table,
	 *  sinon tiré de ses effets (outil, outil : caractéristique ×facteur, machine). */
	VisorText NodeName(const Ct::MatrixNodeView& Node, const UiStrings& Strings);
	/** Équipement du joueur (bottes, saut, visière, combinaison ; 15 décembre 2026) :
	 *  un effet du joueur, une fonction, ou une amélioration de tous les outils à la fois. */
	bool IsGearNode(const Ct::MatrixNodeView& Node);
	/** Ce qui manque au portefeuille pour payer Cost (0 partout si les fonds suffisent). */
	Ct::CurrencyAmounts Missing(const Ct::CurrencyAmounts& Cost, const Ct::WalletView& Wallet);
	bool IsZero(const Ct::CurrencyAmounts& Amounts);

	/** Prochain achat conseillé (Proposition) :
	 *  1. si l'objectif courant fait acheter un outil ou une machine, le nœud qui
	 *     le débloque s'il est disponible, sinon son premier prérequis disponible
	 *     en remontant la chaîne ;
	 *  2. sinon, parmi les nœuds disponibles : le plus proche d'être payé (somme
	 *     de ce qui manque), puis le moins cher, puis la clé.
	 *  Renvoie l'indice dans Matrix, ou -1 si plus rien n'est achetable. */
	int PickNextPurchase(const std::vector<Ct::MatrixNodeView>& Matrix, const Ct::WalletView& Wallet,
		Ct::ToolId TargetTool, Ct::MachineId TargetMachine);

	/** Cellules voisines (8 directions) d'une cellule, par pas d'une taille de
	 *  cellule depuis son centre dans le plan tangent. Une même cellule n'apparaît
	 *  qu'une fois ; la cellule elle-même est exclue. Renvoie le nombre trouvé. */
	int NeighborCellIds(const Ct::Vec3d& CellCenter, Ct::CellId Cell, double CellSizeM, Ct::CellId OutIds[8], int OutDirections[8]);

	/** Centre (repère lune-fixe, sur la sphère de référence) d'une cellule. */
	Ct::Vec3d CellCenter(Ct::CellId Cell);

	// ------------------------------------------------------------------------
	// Le modèle
	// ------------------------------------------------------------------------

	class VisorModel final : public Ct::IGameEventSink
	{
	public:
		explicit VisorModel(Ct::PlayerId InLocalPlayer, const UiStrings& InStrings = UiStrings::French());

		VisorSettings Settings;

		/** Données patrimoniales (E0-8) : zones où les outils se coupent, sites, objets scannables. */
		void SetHeritage(const std::vector<Ct::ForbiddenZone>& InZones, const std::vector<Ct::HeritageSite>& InSites,
			const std::vector<Ct::HeritageObject>& InObjects);

		void SetLocalPlayer(Ct::PlayerId Player) { LocalPlayer = Player; }
		Ct::PlayerId GetLocalPlayer() const { return LocalPlayer; }

		/** Événements de la partie (bus du contrat 6). */
		void OnGameEvent(const Ct::GameEvent& Event) override;

		/** Recalcule la trame. À appeler ~10 fois par seconde (Proposition). */
		void Update(const VisorInputs& In);
		const VisorFrame& Frame() const { return Current; }

		// --- Écran de la Matrice ---------------------------------------------

		bool IsMatrixOpen() const { return bMatrixOpen; }
		/** Touche de la visière : ouvre (sélection sur le prochain achat conseillé) ou ferme. */
		void ToggleMatrix();
		void CloseMatrix();
		/** Sélectionne un nœud (clic sur sa ligne). Faux s'il n'est pas dans la liste. */
		bool SelectNode(Ct::MatrixNodeId Node);
		/** Bouton « Acheter » : remplit Out (commande Purchase du joueur local) si
		 *  le nœud sélectionné est disponible et payable. Seq : séquence suivante du
		 *  canal « transactions » du joueur (partagée avec les ventes de E0-3). */
		bool ConfirmPurchase(uint32_t Seq, Ct::TxRequest& Out);
		/** Nombre d'actions de l'interface depuis l'ouverture (critère : achat en 3 au plus). */
		int ActionsSinceOpen() const { return Actions; }

		/** Choix d'outil sur la visière : vrai si l'outil est débloqué (la colle appelle alors E0-3). */
		bool CanEquip(Ct::ToolId Tool) const;

		// --- Hub (E0-20) -------------------------------------------------------

		/** Vrai si la dernière mise à jour avait un mur d'équipement (achat au mur seulement). */
		bool HasWall() const { return bLastHasWall; }
		/** Vrai si le joueur était à portée du mur à la dernière mise à jour. */
		bool IsAtWall() const { return bLastAtWall; }
		/** Touche d'interaction devant le mur : ouvre la Matrice prête à acheter,
		 *  sélection sur l'achat marqué (ou conseillé). Faux si le joueur n'est
		 *  pas au mur. Achat en 2 actions : E, puis « Acheter ». */
		bool OpenAtWall();
		/** Bouton « Marquer » : le nœud sélectionné devient le prochain achat du
		 *  joueur (mis en avant sur la visière, la Matrice et le mur) ; le marquer
		 *  à nouveau retire la marque. Faux si rien n'est marquable. Marque
		 *  personnelle, non répliquée (Proposition). */
		bool MarkSelected();
		Ct::MatrixNodeId GetMarkedNode() const { return Marked; }
		void SetMarkedNode(Ct::MatrixNodeId Node) { Marked = Node; }

		const UiStrings& Strings() const { return Table; }

	private:
		void BuildObjective(const VisorInputs& In, VisorFrame& F);
		void BuildTeam(const VisorInputs& In, VisorFrame& F);
		void BuildTool(const VisorInputs& In, VisorFrame& F);
		void BuildWallet(const VisorInputs& In, VisorFrame& F);
		void BuildHeritage(const VisorInputs& In, VisorFrame& F);
		void BuildMatrix(const VisorInputs& In, VisorFrame& F);
		void BuildHints(const VisorInputs& In, VisorFrame& F);
		void BuildCompass(const VisorInputs& In, VisorFrame& F);
		void BuildDelivery(const VisorInputs& In, VisorFrame& F);
		/** Prochain achat : la marque du joueur si elle tient encore, sinon PickNextPurchase. */
		int NextIndex(const std::vector<Ct::MatrixNodeView>& Matrix, const Ct::WalletView& Wallet, Ct::ToolId Tool, Ct::MachineId Machine) const;
		/** Point de vente le plus proche parmi les repères (QG, dépôts avancés) ; -1 s'il n'y en a pas. */
		int NearestSalePoint(const VisorInputs& In, double& OutDistanceM) const;
		bool UsesCompass(const VisorInputs& In) const { return In.bHasHeading && In.bHasPosition; }
		void PushToast(VisorText Text, Tone T, Ct::GameTimeMs Now);
		VisorText SiteName(Ct::SiteId Site) const;
		int FindMatrixIndex(Ct::MatrixNodeId Node) const;
		VisorText NodeNameById(Ct::MatrixNodeId Node) const;
		const Ct::HeritageObject* FindObject(Ct::HeritageObjectId Id) const;
		const Ct::HeritageSite* FindSite(Ct::SiteId Id) const;

		const UiStrings& Table;
		Ct::PlayerId LocalPlayer = Ct::kNoPlayer;

		std::vector<Ct::ForbiddenZone> Zones;
		std::vector<Ct::HeritageSite> Sites;
		std::vector<Ct::HeritageObject> Objects;

		RateMeter TeamMeter;
		RateMeter OwnMeter;

		// État tiré des événements.
		std::vector<Toast> Toasts;
		Ct::GameTimeMs LastSaleMs = -1;
		Ct::Amount PendingSaleCredits = 0;
		Ct::GameTimeMs ZoneRefusalMs = -1;
		Ct::GameTimeMs CodexUntilMs = -1;
		Ct::HeritageObjectId CodexObject = 0;
		Ct::GameTimeMs EndBannerUntilMs = -1;
		Ct::GameTimeMs ClockMs = 0;  // horloge de la dernière mise à jour : sert aussi aux événements
		std::string LastObjectiveKey;
		Ct::ObjectiveId LastObjectiveId = 0;

		// Écran de la Matrice.
		bool bMatrixOpen = false;
		bool bSelectOnNextUpdate = false;
		Ct::MatrixNodeId SelectedNode = 0;
		Ct::MatrixNodeId PendingNode = 0;
		Ct::GameTimeMs PendingSinceMs = -1;
		int Actions = 0;
		std::vector<Ct::MatrixNodeView> LastMatrix;
		Ct::WalletView LastWallet;
		ToolChoice LastTools[Ct::kNumEra0Tools];
		int LastNumTools = 0;
		Ct::ToolId LastTargetTool = Ct::ToolId::None;
		Ct::MachineId LastTargetMachine = Ct::MachineId::None;

		// Hub (E0-20).
		Ct::MatrixNodeId Marked = 0;
		bool bLastHasWall = false;
		bool bLastAtWall = false;
		bool bSeenLaunch = false;
		uint32_t LastFlightsLaunched = 0;

		VisorFrame Current;
	};
}
