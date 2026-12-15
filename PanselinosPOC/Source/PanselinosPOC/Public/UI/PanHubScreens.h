// Pansélinos - Écrans du hall du QG (lot E0-20)
// Le mur d'équipement (on s'améliore ici) et l'écran de l'Indice d'Albédo
// Corporate (on voit le travail fait), deux panneaux diégétiques du hall.
//
// Plan du hub validé par Adrien le 15 décembre 2026, « Le QG vu de dedans » :
// - le mur d'équipement : les outils accrochés au mur, ceux qu'on n'a pas encore
//   en silhouette avec leur prix ; on achète ici, sur la Matrice de Productivité
//   partagée (GDD §3.2) ; Tab reste disponible partout pour consulter et marquer ;
// - l'écran de l'Indice : le KPI « affiché au QG » du GDD §1.4 ; m² de l'équipe
//   et pourcentage de la Lune avec tous ses zéros, prochain objectif, contrats du
//   siège (E0-6), « collaborateur du mois » sur un ton RH.
// Maquette validée : /mnt/project-files/hub/int.jpg. Inspiré de Moon Sweepers
// sans le copier : silhouettes avec prix plutôt que des points d'interrogation,
// panneau dans le style de la visière Albédo, sans bandes de chantier.
//
// C++17 pur : ces écrans ne décident rien, ils mettent en forme des vues. La
// colle (SPanHubScreens, APanHubScreenActor) les dessine sur les panneaux du
// hall posés par le QG (E0-18). L'achat passe par la visière (VisorModel::
// OpenAtWall) : un seul chemin pour la commande, quel que soit l'écran.
#pragma once

#include "Contracts/PanContracts.h"
#include "UI/PanVisorHub.h"
#include "UI/PanVisorModel.h"
#include "UI/PanVisorText.h"

#include <string>
#include <vector>

namespace Pan::Visor
{
	// ------------------------------------------------------------------------
	// Mur d'équipement
	// ------------------------------------------------------------------------

	enum class WallItemState : uint8_t
	{
		Provided = 0,   // fourni au départ (brosse à dents, fusée Colis)
		Owned = 1,      // acheté par l'équipe
		Affordable = 2, // silhouette, achetable maintenant
		Available = 3,  // silhouette, prérequis faits, il manque des fonds
		Locked = 4,     // silhouette sombre, prérequis manquants
	};

	enum class WallGroup : uint8_t
	{
		Tools = 0,      // brosse à dents, balayette, balai-brosse, aspirateur
		Machines = 1,   // autolaveuse (garage du QG)
		Rockets = 2,    // fusées du pas de tir (E0-16)
		Gear = 3,       // équipement du joueur : bottes, saut, visière, combinaison (15 décembre 2026)
	};

	/** Amélioration d'un outil, affichée sous lui une fois l'outil acheté. */
	struct WallUpgrade
	{
		Ct::MatrixNodeId Node = 0;
		VisorText Name;
		VisorText Cost;
		VisorText Status;
		Tone StatusTone = Tone::Dim;
		WallItemState State = WallItemState::Locked;
		bool bHighlighted = false;
	};

	/** Un crochet du mur : un outil, une machine ou une fusée. */
	struct WallItem
	{
		Ct::MatrixNodeId Node = 0;     // 0 : fourni sans nœud
		WallGroup Group = WallGroup::Tools;
		std::string Key;               // clé de l'outil (« balayette »), de la machine ou de la fusée : choisit la silhouette
		VisorText Name;
		VisorText Price;               // vide si fourni ou acheté
		VisorText Status;              // « Fournie », « Achetée », « Il manque 12 CA », « Nécessite : Balayette »
		Tone StatusTone = Tone::Dim;
		WallItemState State = WallItemState::Locked;
		bool bSilhouette = true;       // pas encore à l'équipe
		bool bHighlighted = false;     // prochain achat conseillé (ou marqué par le joueur qui regarde)
		bool bInService = false;       // fusée en service au pas de tir
		std::vector<WallUpgrade> Upgrades;
	};

	struct WallFrame
	{
		VisorText Title;          // « MUR D'ÉQUIPEMENT »
		VisorText Subtitle;       // « Matrice de Productivité · achats partagés par l'équipe »
		VisorText Balance;        // « Solde de l'équipe : 1 240 CA »
		VisorText GroupTitles[4];
		VisorText Footer;         // « E : acheter ici · Tab : consulter partout »
		std::vector<WallItem> Items;  // par groupe, puis dans l'ordre de la Matrice
		uint64_t Signature = 0;       // change quand la liste change
	};

	struct WallInputs
	{
		std::vector<Ct::MatrixNodeView> Matrix;
		Ct::WalletView Wallet;
		Ct::ToolId StartingTool = Ct::ToolId::Toothbrush;
		/** Fusée en service et fusée fournie (E0-16) ; vides sans pas de tir. */
		std::string ServiceRocketKey;
		std::string StartingRocketKey;
		/** Mis en avant : la marque du joueur qui regarde, sinon le prochain achat conseillé (0 : aucun). */
		Ct::MatrixNodeId Highlight = 0;
		KeyLabels Keys;
	};

	/** Met le mur en forme. */
	WallFrame BuildEquipmentWall(const WallInputs& In, const UiStrings& Strings = UiStrings::French());

	// ------------------------------------------------------------------------
	// Écran de l'Indice d'Albédo Corporate
	// ------------------------------------------------------------------------

	/** Surface nettoyée par un joueur depuis le début de la partie (E0-3 : PlayerCleanedCm2). */
	struct PlayerScore
	{
		Ct::PlayerId Player = Ct::kNoPlayer;
		VisorText Name;                // Literal(nom du joueur)
		Ct::AreaCm2 CleanedCm2 = 0;
	};

	struct IndexInputs
	{
		Ct::GameTimeMs NowMs = 0;
		Ct::AreaCm2 TeamCleanedCm2 = 0;
		int NumPlayers = 1;
		ObjectiveInput Objective;      // contrat du siège en cours (E0-6)
		int ContractsDone = 0;         // objectifs de la chaîne remplis
		int ContractsTotal = 0;
		bool bHasEconomy = false;
		std::vector<Ct::MatrixNodeView> Matrix;
		Ct::WalletView Wallet;
		LaunchInput Launch;            // fusées livrées et en vol (E0-16)
		std::vector<PlayerScore> Players;
	};

	struct IndexSettings
	{
		Ct::GameTimeMs MonthMs = 10 * 60 * 1000;   // un « mois » d'entreprise : 10 min de partie (Proposition)
		Ct::GameTimeMs RateWindowMs = 30000;       // débit affiché, lissé sur 30 s
		int NumQuips = 4;                          // rh.mois_1..N, tour à tour
	};

	struct IndexFrame
	{
		VisorText Title;          // « INDICE D'ALBÉDO CORPORATE »
		VisorText Area;           // « 8 400 m² »
		VisorText MoonShare;      // « soit 0,000 000 022 145 % de la Lune »
		VisorText Remaining;      // « Reste à blanchir : 37 932 328 090 980 m² »
		VisorText Rate;           // « Débit de l'équipe : 3,1 m²/s »
		VisorText ObjectiveLabel; // « CONTRAT DU SIÈGE EN COURS »
		VisorText ObjectiveTitle; // clé de P.É.N.É.L.O.P.E.
		VisorText ObjectiveProgress;
		int32_t ObjectivePermil = 0;
		bool bObjectiveBar = false;
		VisorText Contracts;      // « Contrats remplis : 4 / 9 »
		VisorText NextPurchase;   // « Prochain investissement : Balai-brosse industriel · il manque 120 CA »
		VisorText Rockets;        // « Fusées livrées : 12 · 3,4 kg · 340 CA »
		VisorText RocketsInFlight;// « En vol : 2 »
		VisorText EmployeeLabel;  // « COLLABORATEUR·RICE DU MOIS »
		VisorText EmployeeName;
		VisorText EmployeeDetail; // « 1 240 m² ce mois-ci »
		VisorText EmployeeQuip;   // ton RH
		VisorText Slogan;         // GDD §1.4
		VisorText Disclaimer;
	};

	/** L'écran de l'Indice. Garde l'état du « mois » (collaborateur du mois) et le débit. */
	class IndexBoard
	{
	public:
		explicit IndexBoard(const UiStrings& InStrings = UiStrings::French());

		IndexSettings Settings;

		/** Recalcule l'écran (quelques fois par seconde suffit). */
		const IndexFrame& Update(const IndexInputs& In);
		const IndexFrame& Frame() const { return Current; }

		/** Collaborateur du mois en titre (kNoPlayer avant la fin du premier mois). */
		Ct::PlayerId EmployeeOfTheMonth() const { return Winner; }

	private:
		struct Baseline
		{
			Ct::PlayerId Player = Ct::kNoPlayer;
			Ct::AreaCm2 Cm2 = 0;
		};

		const UiStrings& Table;
		RateMeter Meter;
		bool bStarted = false;
		Ct::GameTimeMs MonthStartMs = 0;
		int64_t MonthIndex = 0;
		std::vector<Baseline> Baselines;   // surfaces au début du mois en cours
		Ct::PlayerId Winner = Ct::kNoPlayer;
		Ct::AreaCm2 WinnerCm2 = 0;
		VisorText WinnerName;
		IndexFrame Current;
	};
}
