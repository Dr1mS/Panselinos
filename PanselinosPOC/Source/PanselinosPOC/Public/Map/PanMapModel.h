// Pansélinos - Carte et globe (lot E0-19) : la carte de poche et le globe du QG.
//
// Décisions d'Adrien (15 décembre 2026) : la carte s'ouvre avec M ou « , »,
// partout ; les zones propres apparaissent en blanc ; le pourcentage de la
// Lune s'affiche avec tous ses zéros, à côté des m². Plan du hub : « Elle
// s'ouvre partout, sans arrêter la marche. Elle montre les zones propres, le QG
// et les dépôts, les coéquipiers, le patrimoine, les capsules et les fusées en
// vol. On zoome de 3 km autour de soi jusqu'à la Lune entière. »
//
// Ce fichier ne connaît ni les touches ni Unreal : la colle traduit M, « , »,
// la molette et la manette en MapAction (voir INTEGRATION.md), et dessine
// MapFrame. Tout ce qui n'est pas dans le plan ou le GDD est une Proposition.
#pragma once

#include "Map/PanMapText.h"
#include "Map/PanMapView.h"

#include <string>
#include <vector>

namespace Pan::Map
{
	using Pan::Contracts::GameTimeMs;

	enum class MapAction : uint8_t
	{
		Toggle = 0,     // M ou « , » (et la manette) : ouvre ou ferme
		Close = 1,      // Échap
		ZoomIn = 2,     // molette vers l'avant
		ZoomOut = 3,    // molette vers l'arrière
		Recenter = 4,   // globe du QG : revenir sur le QG (carte de poche : sans effet, elle suit le joueur)
	};

	/** Textes de la carte (français ; Proposition : à reprendre dans la table de
	 *  la visière quand E0-20 la reprend). */
	struct MapTexts
	{
		std::string Title = "CARTE";
		std::string GlobeTitle = "LA LUNE";
		std::string TeamArea = "Surface nettoyée";
		std::string MoonShare = "Lune";
		std::string SelfArea = "Dont vous";
		std::string HintPocket = "M ou , : fermer \xC2\xB7 molette : zoom";
		std::string HintGlobe = "Glisser : tourner \xC2\xB7 molette : zoom \xC2\xB7 F : revenir au QG";
	};

	/** Une ligne de chiffres : « Surface nettoyée  1 234 m² ». */
	struct MapLine
	{
		std::string Label;
		std::string Value;
	};

	/** Ce que la colle dessine. */
	struct MapFrame
	{
		bool bOpen = false;
		float Opacity = 0.f;                 // fondu d'ouverture (0 à 1)
		MapViewParams View;                  // vue courante (zoom animé)
		int ZoomStep = 0;                    // palier visé
		int NumZoomSteps = 0;
		bool bWholeMoon = false;             // la Lune entière tient dans la vue
		bool bGraticule = false;             // méridiens et parallèles à dessiner
		double GraticuleStepDeg = 0.0;
		std::string Title;
		std::vector<MapLine> Lines;
		ScaleBar Scale;
		std::vector<PlacedMarker> Markers;
		std::string Hint;
		/** La couverture ou la vue ont changé depuis la trame précédente : refaire l'image. */
		bool bImageDirty = true;
	};

	/** Entrées lues à chaque mise à jour (vues des autres lots, par la colle). */
	struct MapInputs
	{
		GameTimeMs NowMs = 0;
		Vec3d SelfPos;
		double SelfHeadingRad = 0.0;
		/** Surface nettoyée par toute la partie (cm²) : TeamCleanedCm2 de la
		 *  propreté (E0-1) chez l'hôte, CellTable chez un joueur (E0-10). */
		AreaCm2 TeamCleanedCm2 = 0;
		/** Sites balisés, comptés comme surface traitée (GDD §2.3) : entre dans le
		 *  pourcentage de la Lune (Proposition), pas dans les m² nettoyés. */
		AreaCm2 HeritageTreatedCm2 = 0;
		AreaCm2 SelfCleanedCm2 = 0;
		std::vector<MapMarker> Markers;   // sans le joueur local : la carte l'ajoute
		uint32_t CoverageRevision = 0;    // MapCoverage::Revision()
	};

	struct PocketMapConfig
	{
		/** Largeurs visibles des paliers de zoom (m) : de 3 km à la Lune entière
		 *  (diamètre 3 475 km), environ ×2 par cran (Proposition). */
		std::vector<double> ZoomWidthsM = { 3000.0, 6000.0, 12000.0, 25000.0, 50000.0, 100000.0, 200000.0,
			400000.0, 800000.0, 1600000.0, 3700000.0 };
		/** Palier à l'ouverture (Proposition : toujours 3 km, là où l'on travaille). */
		int OpenStep = 0;
		/** Demi-vie de l'animation du zoom (s). */
		double ZoomHalfLifeS = 0.07;
		/** Durée du fondu d'ouverture et de fermeture (s). */
		double FadeS = 0.12;
		/** Nord en haut (Proposition : la boussole de la visière, E0-20, donne le cap). */
		bool bNorthUp = true;
		/** Taille de l'image de la carte (pixels), choisie par la colle selon l'écran. */
		uint32_t ImagePx = 720;
		/** Graticule au-delà de cette largeur visible (m). */
		double GraticuleAboveM = 150000.0;
		/** Refaire l'image au plus tant de fois par seconde quand seule la couverture change. */
		double CoverageRefreshHz = 2.0;
		MapTexts Texts;
	};

	/** Lignes de chiffres communes à la carte et au globe. */
	void BuildMapLines(const MapInputs& In, const MapTexts& Texts, std::vector<MapLine>& Out);

	/** Graticule adapté à la largeur visible (0 = aucun). */
	double GraticuleStepFor(double WidthM, double AboveM);

	/** Carte de poche : s'ouvre partout, suit le joueur, ne bloque pas la marche. */
	class PocketMap
	{
	public:
		explicit PocketMap(const PocketMapConfig& InConfig = PocketMapConfig());

		void Apply(MapAction Action);
		void Update(const MapInputs& In, double DtS);

		bool IsOpen() const { return bOpen; }
		/** Vrai si la carte doit recevoir la molette (ouverte, même pendant le fondu de fermeture non). */
		bool WantsWheel() const { return bOpen; }
		const MapFrame& Frame() const { return Frame_; }
		const PocketMapConfig& Config() const { return Cfg; }

	private:
		PocketMapConfig Cfg;
		MapFrame Frame_;
		bool bOpen = false;
		int Step = 0;
		double WidthM = 3000.0;
		double Opacity = 0.0;
		double SinceImageS = 1e9;
		uint32_t LastCoverageRevision = 0xFFFFFFFFu;
		double LastImageWidthM = -1.0;
		Vec3d LastImageCenter;
	};

	struct HqGlobeConfig
	{
		std::vector<double> ZoomWidthsM = { 3700000.0, 1600000.0, 800000.0, 400000.0, 200000.0, 100000.0, 50000.0,
			25000.0, 12000.0, 6000.0, 3000.0 };
		/** Rotation lente au repos (degrés de longitude par seconde, Proposition : un tour en 2 min). */
		double IdleSpinDegPerS = 3.0;
		/** Reprise de la rotation après tant de secondes sans geste. */
		double IdleAfterS = 10.0;
		/** Glisser de tant de pixels fait tourner d'un degré, à pleine Lune (Proposition). */
		double DragPxPerDeg = 4.0;
		double ZoomHalfLifeS = 0.1;
		uint32_t ImagePx = 1024;
		double GraticuleAboveM = 150000.0;
		/** En deçà, le globe 3D laisse place à la carte à plat sur la table holographique (Proposition). */
		double Globe3DAboveM = 300000.0;
		MapTexts Texts;
	};

	/** Globe holographique du QG : la Lune entière, qu'on fait tourner et qu'on
	 *  zoome jusqu'à la carte locale. Ne suit personne : il revient sur le QG. */
	class HqGlobe
	{
	public:
		explicit HqGlobe(const Vec3d& HqPos, const HqGlobeConfig& InConfig = HqGlobeConfig());

		void Apply(MapAction Action);
		/** Glisser (pixels de l'image) : tourne le globe sous le doigt. */
		void Drag(double DXPx, double DYPx);
		void Update(const MapInputs& In, double DtS);

		const MapFrame& Frame() const { return Frame_; }
		/** Vrai tant que la vue est assez large pour un globe 3D (texture équirectangulaire). */
		bool ShowAs3DGlobe() const { return WidthM >= Cfg.Globe3DAboveM; }
		double CenterLatDeg() const { return LatDeg; }
		double CenterLonDeg() const { return LonDeg; }

	private:
		HqGlobeConfig Cfg;
		MapFrame Frame_;
		Vec3d Hq;
		double LatDeg = 0.0;
		double LonDeg = 0.0;
		int Step = 0;
		double WidthM = 3700000.0;
		double IdleS = 0.0;
		uint32_t LastCoverageRevision = 0xFFFFFFFFu;
		double LastImageWidthM = -1.0;
		double LastImageLat = 1e9, LastImageLon = 1e9;
	};
}
