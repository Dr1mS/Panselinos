// Pansélinos - Art et son du hub de l'ère 0 (lot E0-21)
// Réglages visuels et sonores du hub, lus dans PanselinosPOC/Data/HubArt/hub_art.json.
//
// Sources : plan « Hub de l'ère 0 : le QG du Groupe Albédo » (validé par Adrien
// le 15 décembre 2026, sections « La fusée vers la Terre », « Un monde vivant
// par notre passage » et « Découpage en lots »), GDD v0.10 §2.6 (Terre fixe
// dans le ciel), §3.8 (capsules de la station), §6 (réalisme sobre, silence
// lunaire, curseurs d'écart au réel). Tout le reste est une Proposition du lot.
//
// Le fichier n'a que des entiers (cm, mm/s, ms, millièmes, degrés) ; ce module
// les convertit en unités SI (m, s) en double pour le calcul des effets. Ce
// sont des effets visuels et sonores locaux à chaque machine : ils ne touchent
// ni à la Vérité ni à l'état de jeu.
//
// C++17 pur, sans Unreal.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::HubArt
{
	/** Apparence et souffle d'une fusée (clé = celle de Data/Launch/ere0.json, lot E0-16). */
	struct RocketLook
	{
		std::string Key;          // fusee_colis, fusee_navette_cargo, fusee_cargo, fusee_gros_porteur
		uint32_t Id = 0;          // KeyToId(Key), comme PadView::Rocket d'E0-16
		std::string Mesh;         // nom de l'asset (art/hub/meshes/<Mesh>.glb)
		double HeightM = 4.5;
		double DiameterM = 1.1;
		double AccelMs2 = 9.0;    // accélération nette à la montée
		double Glow = 0.45;       // éclat du moteur, 0..1
		double BlastRadiusM = 14; // rayon de l'auréole de souffle au plein
		uint32_t Grains = 500;    // grains d'éjectas affichés au décollage (avant curseur)
		double Plume = 0.45;      // opacité du panache éclairé, 0..1
	};

	struct PadLook
	{
		double ErectStart = 0.15;   // fraction de la préparation où l'érecteur commence à lever
		double ErectEnd = 0.85;
		double SlabRadiusM = 6.0;   // dalle de régolithe fritté : propre, pas d'éjectas dessus
		double BlinkSlowHz = 1.0;
		double BlinkFastHz = 4.0;
		double LastSecondS = 1.0;
	};

	struct FlightLook
	{
		double IgnitionS = 0.4;     // montée en poussée
		double HoldS = 0.6;         // la fusée reste posée, moteur allumé (le souffle part avant elle)
		double VerticalS = 3.0;
		double PitchS = 9.0;        // bascule vers la Terre
		double CutoffS = 40.0;      // extinction du moteur
		double TableStepS = 0.05;
		double MinElevationDeg = 20.0;  // cible si la Terre est basse ou absente (face cachée)
		double MinPointVisibility = 0.06;
	};

	struct PlumeLook
	{
		double CoreLengthDiameters = 3.0;
		double HalfAngleDeg = 55.0;
		double TrailStepS = 0.1;
		double TrailLifeS = 12.0;       // curseur « traînée » au maximum
		double TrailLifeRealS = 1.5;    // curseur à 0 (réel)
		double TrailExpansionMs = 25.0; // vitesse d'étalement d'un échantillon de traînée (m/s)
		double NozzleGlowS = 6.0;
	};

	struct BlastLook
	{
		double ImpingeDiameters = 12.0;  // hauteur (en diamètres) où le jet cesse d'arracher le sol
		double SpeedMinMs = 30.0;
		double SpeedMaxMs = 250.0;
		double AngleMinDeg = 1.0;
		double AngleMaxDeg = 7.0;
		double GravityMs2 = 1.62;        // réel : gravité lunaire
		double GrainSizeM = 0.06;
		double GrainSpread = 0.008;       // un sprite = paquet de fines qui s'étale (m par m parcouru)
		double HaloHalfLaunches = 6.0;   // décollages pour atteindre la moitié de l'auréole
		double HaloMinStrength = 0.15;
		double HaloStartRadius = 0.6;    // fraction du rayon au 1er décollage
	};

	struct HopperLook
	{
		double UnloadS = 2.2;  // = depot_caisse d'E0-9
		double ArcS = 0.65;
		uint32_t GrainsMin = 60;
		uint32_t GrainsMax = 900;
		double BeltSpeedMs = 1.2;
		double BeltSpacingM = 0.7;
	};

	struct EarthFlashLook
	{
		double RiseS = 0.12;
		double DecayS = 0.9;
		double RingS = 2.0;
		double MaxOffset = 0.6;  // fraction du rayon apparent de la Terre
		double Size = 0.25;      // rayon de l'éclat, fraction du rayon apparent de la Terre
	};

	struct CapsuleLook
	{
		double RetroS = 6.0;
		double BlastRadiusM = 9.0;
		uint32_t Grains = 350;
	};

	struct SoundLook
	{
		double SeismicSpeedMs = 100.0;   // réel : régolithe, expériences sismiques actives d'Apollo
		double ReferenceDistanceM = 30.0;
		double MaxDistanceM = 3000.0;
		double CountdownRadiusM = 150.0;
		double DebrisMaxRadiusM = 400.0;
		double FeetFadeS = 0.08;
		double ConveyorRadiusM = 3.0;
	};

	struct HubArtSettings
	{
		std::vector<RocketLook> Rockets;
		PadLook Pad;
		FlightLook Flight;
		PlumeLook Plume;
		BlastLook Blast;
		HopperLook Hopper;
		EarthFlashLook Earth;
		CapsuleLook Capsule;
		SoundLook Sound;

		/** Apparence d'une fusée par KeyToId de sa clé ; nullptr si inconnue. */
		const RocketLook* FindRocket(uint32_t Id) const;
		/** Réglages par défaut (les mêmes que hub_art.json), avec les 4 fusées. */
		static HubArtSettings Defaults();
	};

	/** Lit hub_art.json. Faux et une erreur en français si un champ manque, est
	 *  inconnu (hors « _… »), hors bornes, ou si une clé de fusée est en double. */
	bool LoadHubArtSettings(const std::string& JsonText, HubArtSettings& Out, std::string& OutError);

	/** Curseurs d'écart au réel du créateur de la partie (GDD §6, 0 = réel). */
	struct RealismSliders
	{
		double Trail = 1.0;         // persistance de la traînée : 0 = réelle (1,5 s), 1 = 12 s
		double DustVisibility = 0.0;  // « poussière soulevée plus visible » : 0 = réel, 1 = ×3 grains, ×2 taille
	};
}
