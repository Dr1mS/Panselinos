// Pansélinos - Visière du hub (lot E0-20)
// Boussole, livraison en route et achat au mur d'équipement : ce que le hub de
// l'ère 0 ajoute à la visière du lot E0-7.
//
// Plan du hub validé par Adrien le 15 décembre 2026
// (https://claude.ai/artifact/Wq9ynB3QRbu3MuLasFQqTB), sections « Visière :
// boussole et anti-égarement », « Le QG vu de dedans », « La fusée vers la
// Terre » et réponse par défaut n° 1 (« on achète au mur d'équipement du QG ;
// Tab sert à consulter partout »). Maquettes validées : /mnt/project-files/hub/
// (launch.jpg pour la visière). Tout ce que le GDD ne contient pas est une
// Proposition (tools/ui/README.md, section « Hub »).
//
// C++17 pur, aucun en-tête Unreal. Le modèle de la visière (PanVisorModel.h)
// lit ces entrées et remplit ces blocs ; la colle les remplit depuis le QG
// (E0-18, PanHubVisorSources.h), le pas de tir (E0-16, PanHubVisorLaunch.h)
// et les joueurs, puis dessine.
#pragma once

#include "Contracts/PanContracts.h"
#include "UI/PanVisorText.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::Visor
{
	namespace Ct = Pan::Contracts;

	// ------------------------------------------------------------------------
	// Boussole (haut de la visière) : remplace le texte « 230 m au nord-est »
	// d'E0-7. Réponse à la leçon de MoonScape, où les joueurs se perdaient.
	// ------------------------------------------------------------------------

	/** Ce que porte un repère de la boussole. Valeurs stables (ordre = priorité des étiquettes). */
	enum class CompassKind : uint8_t
	{
		Objective = 0,     // repère de l'objectif courant (E0-6)
		Hq = 1,            // QG (point de vente et mur d'équipement)
		ForwardDepot = 2,  // dépôt avancé (point de vente)
		Capsule = 3,       // capsule de la station en approche (E0-18)
		Teammate = 4,      // coéquipier, à sa couleur
		Heritage = 5,      // site patrimonial (E0-8)
		Station = 6,       // station Albédo quand elle passe (GDD §3.8)
	};

	constexpr int kNumCompassKinds = 7;

	/** Un repère fourni par la colle (QG, dépôts, capsules, coéquipiers, station).
	 *  Les sites patrimoniaux et l'objectif sont ajoutés par le modèle lui-même. */
	struct CompassMarkerInput
	{
		CompassKind Kind = CompassKind::Hq;
		uint64_t Id = 0;               // stable d'une mise à jour à l'autre (DepotId, PlayerId, n° de capsule)
		Ct::Vec3d Where;               // lune-fixe (m)
		VisorText Name;                // vide : nom par défaut du type (« QG », « Dépôt avancé »...)
		int ColorIndex = 0;            // coéquipier : couleur de son casier, 0..7
		Ct::GameTimeMs EtaMs = -1;     // capsule : heure d'atterrissage
		bool bNoDistance = false;      // station : direction seulement (elle est en orbite)
	};

	/** Graduation de la boussole. */
	struct CompassTick
	{
		double X = 0.0;          // -1 (bord gauche) .. 1 (bord droit)
		int BearingDeg = 0;      // 0..345, tous les 15°
		bool bCardinal = false;  // N, NE, E... (tous les 45°)
		VisorText Label;         // « N », « NE »... vide pour les petites graduations
	};

	/** Un repère placé sur la boussole. */
	struct CompassMark
	{
		CompassKind Kind = CompassKind::Hq;
		uint64_t Id = 0;
		double X = 0.0;              // -1 .. 1 ; au bord si bClamped
		bool bClamped = false;       // hors du champ : collé au bord, flèche vers lui
		double DistanceM = 0.0;
		double RelativeDeg = 0.0;    // -180..180 par rapport au regard
		VisorText Label;             // « QG · 14 m », « Léa », « Capsule · 2:40 »
		Tone MarkTone = Tone::Normal;
		int ColorIndex = 0;
		bool bLarge = false;         // la cible du moment : grossit
		bool bPulse = false;         // réserve pleine : le point de vente le plus proche clignote doucement
		bool bLabel = true;          // faux : étiquette masquée (place prise par un repère plus important)
		int Row = 0;                 // 0 : sous la boussole ; 1 : une ligne plus bas
	};

	struct CompassFrame
	{
		bool bVisible = false;
		double HeadingDeg = 0.0;     // cap du regard, 0 = nord, 90 = est
		double FovDeg = 180.0;
		std::vector<CompassTick> Ticks;
		std::vector<CompassMark> Marks;  // dans l'ordre de dessin (les plus importants en dernier)
	};

	// ------------------------------------------------------------------------
	// Fusée vers la Terre (E0-16) : la vue du pas de tir, recopiée.
	// PR 24 non fusionnée : la visière ne dépend pas de ses en-têtes. La colle
	// remplit LaunchInput depuis Pan::Launch::PadView (PanHubVisorLaunch.h).
	// ------------------------------------------------------------------------

	enum class PadPhaseInput : uint8_t
	{
		Preparing = 0,   // même ordre que Pan::Launch::PadPhase
		Loading = 1,
		Countdown = 2,
	};

	struct FlightInput
	{
		uint32_t Number = 0;
		std::string RocketKey;        // « fusee_gros_porteur » ; nom : fusee.<clé> dans la table
		Ct::MassG PayloadG = 0;
		Ct::GameTimeMs LaunchMs = 0;
		Ct::GameTimeMs ArrivalMs = 0;
	};

	struct LaunchInput
	{
		bool bValid = false;
		Ct::Vec3d Pad;                    // pas de tir (lune-fixe)
		std::string RocketKey;            // fusée en service
		PadPhaseInput Phase = PadPhaseInput::Preparing;
		Ct::MassG PayloadG = 0;
		Ct::MassG LoadedG = 0;
		Ct::GameTimeMs PhaseEndMs = -1;
		Ct::MassG SiloG = 0;
		bool bBacklog = false;
		std::vector<FlightInput> InFlight;  // dans l'ordre des arrivées
		uint32_t FlightsLaunched = 0;
		uint32_t FlightsPaid = 0;
		Ct::MassG DeliveredG = 0;
		Ct::Amount CreditsEarned = 0;
		Ct::Amount PricePerKg = 0;        // Data/Balance/ (raw_dust_price_per_kg) : Crédits attendus à l'arrivée
	};

	/** Bas droite, au-dessus des Crédits : la livraison en route et la jauge du pas de tir. */
	struct DeliveryBlock
	{
		bool bVisible = false;
		VisorText Label;          // « LIVRAISON EN ROUTE »
		VisorText Flight;         // « Gros-porteur · 10 kg · +1 000 CA à l'arrivée »
		VisorText Eta;            // « Arrivée sur Terre dans 1:28 »
		VisorText More;           // « + 2 autres fusées en vol »
		VisorText Pad;            // « Fusée Colis : 12 / 25 g », « Fusée suivante en préparation »
		int32_t PadPermil = 0;
		bool bPadGauge = false;
		VisorText Silo;           // « Silo engorgé : 1,2 kg en attente »
		Tone SiloTone = Tone::Warning;
	};

	/** Nom d'une fusée (clé de Data/Launch/ : fusee.<clé> dans la table). */
	VisorText RocketName(const std::string& RocketKey);
	/** Durée « 1:28 », « 12:05 » (arrondie à la seconde supérieure : un compte à rebours n'est jamais en avance). */
	VisorText DurationText(Ct::GameTimeMs Ms);
	/** Crédits qu'une charge rapportera à l'arrivée : « 2,5 CA », « 1 000 CA ». */
	VisorText CreditsForPayload(Ct::MassG PayloadG, Ct::Amount PricePerKg);
	/** Pourcentage de la Lune « 0,000 000 026 363 % », mêmes chiffres que la carte (E0-19, Map/PanMapText.h). */
	VisorText MoonShareText(Ct::AreaCm2 Area);

	/** Cap d'un point vu d'un autre (0 = nord, 90 = est), dans le plan tangent. */
	double BearingDeg(const Ct::Vec3d& From, const Ct::Vec3d& To);
	/** Angle ramené dans ]-180, 180]. */
	double WrapDeg(double Deg);

	// ------------------------------------------------------------------------
	// Réglages du hub (Propositions, à caler au premier playtest).
	// ------------------------------------------------------------------------

	struct HubSettings
	{
		double CompassFovDeg = 180.0;        // champ de la boussole (maquette : N à SE sur les trois quarts)
		double CompassLabelGap = 0.04;       // marge entre deux étiquettes d'une même ligne (en largeur de boussole, -1..1)
		double CompassCharWidth = 0.021;     // largeur moyenne d'un caractère d'étiquette (police 12 pt, boussole à 44 % de l'écran 16:9)
		int CompassLabelRows = 2;
		double HeritageCompassM = 3000.0;    // sites patrimoniaux montrés en deçà
		double TeammateDistanceM = 150.0;    // au-delà, la distance s'ajoute au nom
		double WallReachM = 6.0;             // portée du mur d'équipement, depuis le centre du hall (rayon 4 m) ou de la capsule de l'équipe
		double PadLineM = 60.0;              // jauge du pas de tir montrée en deçà d'un point de vente
	};
}
