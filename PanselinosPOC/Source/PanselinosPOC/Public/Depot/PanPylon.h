// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Pylône lumineux du dépôt, visible au-delà de l'horizon.
//
// Document de gameplay v0.2 (Proposition) : le dépôt porte un pylône lumineux
// visible au-delà de l'horizon. Pour un œil à 1,7 m, l'horizon lunaire est à
// ~2,4 km ; au-delà, seul ce qui dépasse en hauteur reste visible. Ces
// fonctions donnent la hauteur à dépasser et la largeur du faisceau pour qu'il
// garde quelques pixels à l'écran. Rendu seulement : pas besoin d'être
// identique d'un PC à l'autre.
#pragma once

#include "Contracts/PanContracts.h"

namespace Pan::Depot
{
	using namespace Pan::Contracts;

	/** Proposition : hauteur du faisceau (m). Visible jusqu'à ~20 km pour un œil
	 *  à 1,7 m, bien au-delà de la zone de jeu de la slice (~3 km). */
	constexpr double kPylonHeightM = 100.0;
	/** Proposition : largeur minimale du faisceau à l'écran (pixels). */
	constexpr double kPylonMinPixels = 3.0;
	/** Hauteur d'œil d'un astronaute debout (m). */
	constexpr double kEyeHeightM = 1.7;

	/** Distance à l'horizon (m) pour un œil à HeightM au-dessus d'une sphère de
	 *  rayon kMoonRadiusM (longueur de la tangente). */
	double HorizonDistanceM(double HeightM);

	/** Hauteur minimale (m) qu'un objet doit dépasser pour être vu à DistanceM
	 *  par un œil à EyeHeightM (sol lisse, sans relief). 0 en deçà de l'horizon. */
	double MinVisibleHeightM(double DistanceM, double EyeHeightM = kEyeHeightM);

	/** Distance maximale (m) à laquelle le sommet d'un pylône de HeightM se voit. */
	double MaxVisibleDistanceM(double HeightM, double EyeHeightM = kEyeHeightM);

	/** Largeur (m) que doit avoir le faisceau à DistanceM pour couvrir MinPixels
	 *  sur un écran de ScreenWidthPx pixels et de champ horizontal FovDeg. */
	double BeamWidthForPixelsM(double DistanceM, double FovDeg, double ScreenWidthPx, double MinPixels = kPylonMinPixels);
}
