// Pansélinos - Carte et globe (lot E0-19) : vue, image et repères.
//
// Une seule projection pour la carte de poche et pour le globe du QG
// (Proposition) : la projection orthographique de la Lune centrée sur un
// point. À 3 km de large, c'est une carte à plat autour du joueur ; en
// dézoomant, la même vue devient la Lune entière vue de l'espace, sans
// changement de mode ni saut. « C'est la même carte que le globe du QG, en
// version de poche » (plan du hub, 15 décembre 2026).
//
// Le cœur produit des images en niveaux (0..255) et des repères placés en
// pixels ; la colle Unreal les colore : zones propres en blanc sur le relief
// gris (décision d'Adrien du 15 décembre), repères aux couleurs de la visière
// (ambre pour le QG et les dépôts, couleur de chaque coéquipier).
#pragma once

#include "Contracts/PanContracts.h"
#include "Map/PanMapCoverage.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::Map
{
	// ------------------------------------------------------------------------
	// Vue et projection.
	// ------------------------------------------------------------------------

	struct MapViewParams
	{
		Vec3d Center;              // point lune-fixe au centre de la carte (sa hauteur est ignorée)
		double WidthM = 3000.0;    // largeur visible au centre de la carte (m)
		double RotationRad = 0.0;  // 0 = nord en haut ; sinon cap du haut de la carte, sens horaire
		uint32_t WidthPx = 512;
		uint32_t HeightPx = 512;
	};

	class MapProjector
	{
	public:
		explicit MapProjector(const MapViewParams& InParams);

		const MapViewParams& Params() const { return Params_; }
		double MetersPerPixel() const { return Mpp; }

		/** Pixel d'un point lune-fixe (projeté sur la sphère de référence).
		 *  Faux s'il est sur la face cachée de la vue ; OutX/OutY restent remplis
		 *  (direction depuis le centre), pour les flèches de bord. */
		bool Project(const Vec3d& P, double& OutX, double& OutY) const;
		/** Point de la sphère de référence sous le pixel ; faux hors du disque. */
		bool Unproject(double X, double Y, Vec3d& Out) const;
		/** Cosinus de l'angle entre la normale au sol et l'axe de vue sous le
		 *  pixel (1 au centre, 0 au bord du disque) ; 0 hors du disque. */
		double ViewCosine(double X, double Y) const;
		/** Direction à l'écran (rad, sens horaire depuis le haut) d'un cap sur le sol (sens horaire depuis le nord). */
		double ScreenAngle(double HeadingRad) const { return HeadingRad - Params_.RotationRad; }

	private:
		MapViewParams Params_;
		double Mpp = 1.0;
		double Right[3] = {};
		double Up[3] = {};
		double Out_[3] = {};  // vers l'observateur (verticale du centre)
	};

	// ------------------------------------------------------------------------
	// Images.
	// ------------------------------------------------------------------------

	/** Lisibilité de la propreté sur la carte (Proposition) : un pixel où l'on a
	 *  nettoyé ne serait-ce qu'un trait de brosse vaut au moins MinVisible ; au-delà,
	 *  racine de la fraction propre. Le moindre passage reste donc visible à
	 *  toutes les échelles, jusqu'au point blanc sur la Lune entière. */
	struct CoverageStyle
	{
		double MinVisible = 0.35;
		/** En dessous de cette largeur de pixel (m), chaque pixel de vignette est
		 *  placé ; au-delà, la tuile entière tient en un point. */
		double TileAsPointAboveMpp = 8.0;
	};

	uint8_t CoverageDisplayValue(double Fraction, const CoverageStyle& Style = CoverageStyle());

	/** Fraction propre de chaque pixel de la vue (W × H, ligne par ligne, haut en
	 *  premier), passée par CoverageDisplayValue : 0 = rien de nettoyé. */
	void RasterCoverage(const MapCoverage& Coverage, const MapProjector& View, std::vector<uint8_t>& Out,
		const CoverageStyle& Style = CoverageStyle());

	/** Même chose en projection équirectangulaire (lon -180..180 de gauche à
	 *  droite, lat 90..-90 de haut en bas) : texture du globe 3D du QG. */
	void RasterCoverageEquirect(const MapCoverage& Coverage, uint32_t W, uint32_t H, std::vector<uint8_t>& Out,
		const CoverageStyle& Style = CoverageStyle());

	/** Relief sous la carte (fourni par la colle : MNT LOLA/SLDEM global, MNT
	 *  NAC local ; voir INTEGRATION.md). */
	class IReliefSampler
	{
	public:
		virtual ~IReliefSampler() = default;
		/** Hauteur (m) au-dessus de la sphère de référence ; faux sans donnée
		 *  (jamais de NaN : Unreal compile en /fp:fast). */
		virtual bool HeightM(double LatDeg, double LonDeg, double& OutM) const = 0;
	};

	/** Fond gris de la carte : disque de la Lune ombré (0 hors du disque, 1..255
	 *  dedans). Avec Relief : ombrage du relief par SunDir (direction lune-fixe
	 *  vers le Soleil, normée ; nulle = lumière venant de l'observateur). */
	void RasterRelief(const MapProjector& View, const IReliefSampler* Relief, const Vec3d& SunDir, std::vector<uint8_t>& Out);

	// ------------------------------------------------------------------------
	// Repères.
	// ------------------------------------------------------------------------

	/** Valeurs stables (colle, tests). La priorité d'affichage est MarkerPriority. */
	enum class MarkerKind : uint8_t
	{
		Self = 0,       // le joueur local (flèche)
		Teammate = 1,   // coéquipier (flèche à sa couleur)
		Hq = 2,         // QG (E0-18)
		Depot = 3,      // dépôt avancé (E0-18) ou trémie
		Objective = 4,  // repère d'objectif (E0-6)
		Heritage = 5,   // site patrimonial (E0-8)
		Rocket = 6,     // fusée en vol vers la Terre (E0-16), au-dessus de son pas de tir
		Capsule = 7,    // capsule de la station en approche (E0-18)
		Station = 8,    // station Albédo en orbite (GDD §3.8), sous sa trace
	};

	struct MapMarker
	{
		MarkerKind Kind = MarkerKind::Self;
		Vec3d Where;
		uint32_t Id = 0;
		uint8_t ColorIndex = 0;        // coéquipier : index de couleur de la visière
		double HeadingRad = 0.0;       // joueurs : cap, sens horaire depuis le nord
		std::string Label;             // texte déjà prêt (nom, « Apollo 11 ») ; vide = aucun
		int32_t ProgressPermil = -1;   // fusée en vol, capsule : avancement ; -1 = aucun
	};

	struct PlacedMarker
	{
		MapMarker Marker;
		float X = 0.f;
		float Y = 0.f;
		bool bOnEdge = false;          // hors de la vue : posé au bord, pointe vers lui
		float ScreenAngleRad = 0.f;    // bord : direction ; joueurs : cap à l'écran
		double DistanceM = -1.0;       // depuis le joueur local (-1 si inconnu)
		int GroupCount = 1;            // repères fondus dans celui-ci (lui compris)
	};

	struct MarkerStyle
	{
		float EdgeMarginPx = 14.f;     // retrait des repères posés au bord
		float MergePx = 10.f;          // deux repères plus proches se fondent (le plus prioritaire reste)
	};

	/** Quand deux repères se recouvrent, le plus prioritaire reste et compte
	 *  l'autre (Proposition) : vous, puis le QG, les dépôts, les coéquipiers,
	 *  l'objectif, le patrimoine, les fusées, les capsules, la station. Vu de
	 *  loin, toute l'équipe se range sous « QG + n ». */
	int MarkerPriority(MarkerKind Kind);

	/** Vrai pour les repères qui restent au bord quand ils sortent de la vue
	 *  (Proposition : de quoi retrouver l'équipe et rentrer vendre). */
	bool KeepsEdgePointer(MarkerKind Kind);

	/** Place les repères dans la vue. Self peut être nul (globe du QG). */
	void PlaceMarkers(const MapProjector& View, const std::vector<MapMarker>& Markers, const Vec3d* Self,
		std::vector<PlacedMarker>& Out, const MarkerStyle& Style = MarkerStyle());

	// ------------------------------------------------------------------------
	// Échelle et graticule.
	// ------------------------------------------------------------------------

	struct ScaleBar
	{
		double LengthM = 0.0;
		float LengthPx = 0.f;
		std::string Label;  // « 500 m », « 2 km »
	};

	/** Barre d'échelle ronde (1, 2 ou 5 × 10^k) d'au plus MaxPx pixels. */
	ScaleBar MakeScaleBar(double MetersPerPixel, float MaxPx);

	/** Méridiens et parallèles tous les StepDeg, en lignes brisées (pixels).
	 *  Seules les parties visibles sont gardées. */
	void BuildGraticule(const MapProjector& View, double StepDeg, std::vector<std::vector<float>>& OutPolylinesXY);
}
