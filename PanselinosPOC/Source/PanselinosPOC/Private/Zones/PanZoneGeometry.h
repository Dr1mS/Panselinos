// Pansélinos - Coop à 8 joueurs sur 2 hôtes : géométrie des hôtes de zone
// (tuiles sous un passage, voisinage, points pour la bascule), compilée en
// flottant strict (PanZoneGeometry.cpp) pour que tous les PC prennent les
// mêmes décisions quel que soit le mode /fp du module.
#pragma once

#include "Contracts/PanContracts.h"

#include <vector>

namespace Pan::Zones::Geometry
{
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::MaskTileId;
	using Pan::Contracts::Vec3d;

	/** Tuiles des extrémités et des quatre coins de l'empreinte (6 valeurs,
	 *  doublons possibles). */
	void StrokeSampleTiles(const CleanStroke& Stroke, MaskTileId Out[6]);

	/** Where déplacé de (EastM, NorthM) dans son plan tangent (sans retour au sol). */
	Vec3d Offset(const Vec3d& Where, double EastM, double NorthM);

	/** Tuiles qui ont un point d'une grille de pas StepM à moins de RadiusM de Where. */
	void TilesAround(const Vec3d& Where, double RadiusM, double StepM, std::vector<MaskTileId>& Out);

	double DistanceM(const Vec3d& A, const Vec3d& B);
}
