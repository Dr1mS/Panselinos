// Pansélinos - Détails du sol proche (lot « sol proche », chantier 1 : les pierres)
// Cailloux et graviers semés de 1,5 à 30 cm autour des joueurs.
//
// C++17 pur, aucune dépendance Unreal. Voir tools/grounddetail/README.md et
// INTEGRATION.md.
//
// Principe (PROPOSITION, document « Détails du sol à hauteur de joueur ») :
// - les cailloux sont purement visuels : aucune collision, aucun octet réseau ;
// - ils sont semés par cellule de la cube-sphère, depuis la graine de la partie
//   et l'identifiant de cellule : chaque PC obtient les mêmes cailloux ;
// - quatre classes de taille, chacune avec son niveau de cellule et sa distance
//   d'affichage (les plus petits seulement près du joueur) ;
// - densité N(>D) = K × D^-gamma par m² (K = 0,0011, gamma = 2,5 : ~33 cailloux
//   de 1,5 à 3 cm et ~0,2 de 12 à 30 cm par m², ordre de grandeur des photos
//   d'Apollo 11), plus dense près des cratères frais ;
// - les graviers de moins de 3 cm disparaissent dans la zone nettoyée (drapeau
//   Pebble_HideWhenClean, lu par le matériau avec le masque de propreté).
//
// Garanties : même graine + même cellule + mêmes réglages => mêmes instances,
// dans le même ordre, sur toute machine x64 (maths de PanGround::DetMath,
// flottant strict). Une cellule ne dépend pas du patch qui l'a demandée, sauf la
// hauteur de pose z (lue dans le patch, identique sur la zone commune de deux
// patchs de la même ancre).
#pragma once

#include "GroundPatch/PanGroundPatch.h"

#include <cstdint>
#include <vector>

namespace Pan::GroundDetail
{
	constexpr uint32_t kGroundDetailVersion = 1;

	/** Classe de taille : [MinDiameterM, MaxDiameterM[, semée par cellule de
	 *  niveau CellLevel, affichée jusqu'à VisibleRadiusM du joueur. */
	struct PebbleBand
	{
		double MinDiameterM = 0.015;
		double MaxDiameterM = 0.03;
		int CellLevel = 21;           // ~1,3 m au centre d'une face
		double VisibleRadiusM = 8.0;
	};

	struct PebbleParams
	{
		/** N(>D) = DensityK × D^-Exponent par m² (D en m). PROPOSITION. */
		double DensityK = 0.0011;
		double Exponent = 2.5;
		/** Curseur du créateur de partie (identique pour tous), 1 = défaut. */
		double DensityScale = 1.0;
		/** Optionnel : multiplicateur local (âge géologique, points d'intérêt).
		 *  Fonction pure, lue au centre de la cellule. */
		PanGround::PanDensitySampler DensityAt;

		/** Classes de taille (PROPOSITION : ~21 000 instances visibles). */
		std::vector<PebbleBand> Bands = {
			{ 0.015, 0.03, 21, 8.0 },
			{ 0.03, 0.06, 20, 20.0 },
			{ 0.06, 0.12, 19, 40.0 },
			{ 0.12, 0.30, 18, 60.0 },
		};

		/** Nombre de maillages de cailloux (PanRockMesh, style Pebble). */
		int VariantCount = 12;
		/** Sous ce diamètre, le caillou disparaît dans la zone nettoyée. */
		double HideWhenCleanBelowM = 0.03;

		/** Plus de cailloux près des cratères frais du patch : multiplicateur
		 *  1 + FreshCraterBoost × fraîcheur × (r / R)^-2 hors du cratère. */
		double FreshCraterBoost = 3.0;
		double FreshCraterMaxDegradation = 0.3;
		double FreshCraterRangeRadii = 3.0;

		/** Aucun caillou dans ces disques (objets patrimoniaux, E0-8). */
		std::vector<PanGround::PanExclusionDisc> Exclusions;

		double MoonRadiusM = 1737400.0;
	};

	enum PebbleFlags : uint8_t
	{
		Pebble_None = 0,
		Pebble_HideWhenClean = 1 << 0,
	};

	/** Un caillou, dans le repère du patch (comme PanGround::Rock). */
	struct PebbleInstance
	{
		float X = 0.f, Y = 0.f, Z = 0.f; // point de pose : (x, y) du centre, z = sol du patch
		float DiameterM = 0.f;
		float YawRad = 0.f;               // rotation autour de la verticale
		float TiltXRad = 0.f;             // petite inclinaison (posé de travers)
		float TiltYRad = 0.f;
		float Burial = 0.f;               // part de la hauteur sous le sol (0,2 à 0,5)
		float Squash = 1.f;               // aplatissement vertical (0,5 à 0,9)
		float Albedo = 1.f;               // multiplicateur d'albédo (1,0 à 1,35 : roche plus claire que la poussière)
		uint8_t Variant = 0;              // maillage, 0 .. VariantCount-1
		uint8_t Band = 0;
		uint8_t Flags = Pebble_None;
		uint64_t Id = 0;                  // identifiant global stable
	};

	/** Cellules d'une classe dont un point est à moins de RadiusM de (CenterX,
	 *  CenterY) dans le repère du patch, triées. Le patch sert de repère. */
	void PebbleCellsNear(const PanGround::PanPatchResult& Patch, double CenterX, double CenterY,
		double RadiusM, int CellLevel, std::vector<uint64_t>& OutCells);

	/** Cailloux d'une cellule pour une classe. Ceux qui tombent hors du patch
	 *  (ou dans son fondu de bord) ou dans un disque d'exclusion sont omis ; les
	 *  autres ne dépendent que de (Seed, Cell, BandIndex, Params). Ajoute à Out. */
	void GeneratePebbleCell(const PanGround::PanPatchResult& Patch, uint64_t Seed, uint64_t Cell,
		int BandIndex, const PebbleParams& Params, std::vector<PebbleInstance>& Out);

	/** Tous les cailloux visibles autour de (CenterX, CenterY) : pour chaque
	 *  classe, cellules proches puis cailloux à moins de VisibleRadiusM.
	 *  Ordre : classe, cellule, rang dans la cellule. */
	void ScatterPebbles(const PanGround::PanPatchResult& Patch, uint64_t Seed, double CenterX, double CenterY,
		const PebbleParams& Params, std::vector<PebbleInstance>& Out);

	/** Nombre moyen de cailloux par m² d'une classe (densité de base). */
	double PebbleBandDensityPerM2(const PebbleParams& Params, int BandIndex);

	/** Hauteur du patch (repère du patch) en (X, Y), interpolée sur le réseau.
	 *  Faux hors du patch. */
	bool PatchHeightAt(const PanGround::PanPatchResult& Patch, double X, double Y, double& OutZ);

	/** Empreinte d'une liste de cailloux (tests de déterminisme). */
	uint64_t HashPebbles(const std::vector<PebbleInstance>& Pebbles);
}
