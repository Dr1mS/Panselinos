// Pansélinos - Coop du gameplay (lot E0-10) : géométrie de l'hôte (portée,
// intérêt), compilée en flottant strict (PanCoopGeometry.cpp) pour que les
// décisions soient les mêmes quel que soit le mode /fp du module.
#pragma once

#include "Contracts/PanContracts.h"

namespace Pan::Coop::Geometry
{
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::MaskTileFrame;
	using Pan::Contracts::Vec3d;

	/** Centre du carré d'une tuile, et demi-diagonale de ce carré (m). */
	Vec3d TileCenter(const MaskTileFrame& Frame);
	double TileHalfDiagonalM(const MaskTileFrame& Frame);

	/** Vrai si les deux extrémités du passage sont à moins de ReachM des pieds. */
	bool WithinReach(const Vec3d& Feet, const CleanStroke& Stroke, double ReachM);

	/** Vrai si Point est à moins de ReachM des pieds (balise du hub, lot E0-22). */
	bool WithinDistance(const Vec3d& Feet, const Vec3d& Point, double ReachM);

	/** Vrai si le passage peut toucher un carré de centre Center et de
	 *  demi-diagonale HalfDiagM (test large : milieu du passage, ramené sur la
	 *  sphère du centre, à moins de demi-longueur + demi-largeur + HalfDiagM +
	 *  MarginM). */
	bool StrokeMayTouch(const CleanStroke& Stroke, const Vec3d& Center, double HalfDiagM, double MarginM);
}
