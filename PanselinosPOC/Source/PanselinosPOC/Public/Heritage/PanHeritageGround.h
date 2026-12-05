// Pansélinos - lot E0-8 : aucun cratère ni bloc procédural sous les objets
// patrimoniaux. C++17 pur.
//
// Le patch de sol du lot B sème ses cratères et ses blocs par cellule de la
// cube-sphère (niveau featureLevel, ~167 m) et module leur nombre par une
// fonction de densité par lieu (craterDensityAt, rockDensityAt), évaluée au
// centre de chaque cellule. Ce fichier fournit ces fonctions pour les sites
// patrimoniaux : densité nulle pour toute cellule dont un cratère (rempart
// compris, formes v2 comprises) ou un bloc (éjectas compris) pourrait toucher
// l'emprise d'un objet, puis retour progressif à 1. Le rayon nul est calculé à
// partir des réglages du patch : il reste juste si on change ces réglages.
//
// Limite connue : une densité par cellule ne peut pas viser plus fin que la
// cellule ; la zone sans petits cratères est donc large (~400 m autour d'Apollo
// 11 avec les réglages v2). Une exclusion par disque dans le lot B serait plus
// fine : voir tools/heritage/INTEGRATION.md.
#pragma once

#include "Heritage/PanHeritageCatalog.h"
#include "GroundPatch/PanGroundPatch.h"

#include <vector>

namespace Pan::Heritage
{
	/** Rayons de protection autour du centre d'un site (m). */
	struct SiteClearance
	{
		SiteId Site = 0;
		double CenterLatDeg = 0.0;
		double CenterLonDeg = 0.0;
		double ObjectsExtentM = 0.0;   // distance du centre au bord de l'emprise la plus lointaine
		double CraterZeroM = 0.0;      // densité de cratères nulle pour une cellule dont le centre est plus près
		double RockZeroM = 0.0;        // idem pour les blocs (éjectas des cratères frais compris)
		double RampM = 0.0;            // retour linéaire à 1 sur cette distance
	};

	/** Borne du rayon d'un cratère du patch jusqu'au sommet de son rempart, en
	 *  rayons nominaux, toutes déformations v2 comprises (moitié de la borne
	 *  d'influence ReachFactorBound du lot B, qui inclut le tablier d'éjectas). */
	double CraterRimBoundFactor(const PanGround::PanGroundParams& Params);

	/** Plus grande demi-diagonale d'une cellule de semis près de Where (m). */
	double FeatureCellHalfDiagonalM(const Vec3d& Where, const PanGround::PanGroundParams& Params);

	/** Rayons de protection de chaque site pour ces réglages du patch. */
	std::vector<SiteClearance> ComputeClearances(const HeritageCatalog& Catalog,
		const PanGround::PanGroundParams& Params, double RampM = 150.0);

	/** Multiplicateur de densité en (lat, lon) : 0 dans le rayon nul, puis
	 *  linéaire jusqu'à 1. bRocks choisit le rayon des blocs ou des cratères. */
	double HeritageDensityAt(const std::vector<SiteClearance>& Clearances, double LatDeg, double LonDeg, bool bRocks);

	/** Branche les densités patrimoniales dans les réglages du patch, en les
	 *  multipliant par les densités déjà présentes (âge géologique, etc.).
	 *  Le catalogue n'est pas retenu : les rayons sont copiés. */
	void ApplyHeritageDensity(const HeritageCatalog& Catalog, PanGround::PanGroundParams& InOut, double RampM = 150.0);

	/** Disque d'exclusion fin, pour la proposition faite au lot B
	 *  (tools/heritage/propositions/groundpatch_exclusions.patch) : direction
	 *  unitaire lune-fixe du centre de l'objet et rayon d'emprise + marge. Une fois
	 *  le champ PanGroundParams::exclusions accepté par le fil POC, il remplace
	 *  ApplyHeritageDensity et garde les petits cratères jusqu'au pied des objets. */
	struct ExclusionDisc
	{
		double Dir[3] = { 1.0, 0.0, 0.0 };
		double RadiusM = 0.0;
		HeritageObjectId Object = 0;
	};

	std::vector<ExclusionDisc> MakeExclusionDiscs(const HeritageCatalog& Catalog, double MarginM = 0.5);

	/** Cratère ou bloc d'un patch qui touche l'emprise d'un objet. */
	struct GroundIntrusion
	{
		HeritageObjectId Object = 0;
		bool bRock = false;
		uint64_t FeatureId = 0;     // Crater::id ou Rock::seed
		double DistanceM = 0.0;     // distance horizontale entre centres
		double FeatureRadiusM = 0.0;
	};

	/** Contrôle d'un patch : liste des cratères (rempart borné par
	 *  CraterRimBoundFactor) et des blocs qui touchent l'emprise d'un objet. */
	std::vector<GroundIntrusion> FindGroundIntrusions(const HeritageCatalog& Catalog,
		const PanGround::PanPatchResult& Patch, const PanGround::PanGroundParams& Params);
}
