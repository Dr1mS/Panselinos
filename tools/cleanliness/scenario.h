// Pansélinos - Propreté (lot E0-1) : générateur de scénarios pour les tests.
// Tous les calculs en double vivent dans scenario.cpp, compilé en mode
// flottant strict : les entrées des tests sont les mêmes sur chaque
// compilateur, y compris quand le test lui-même est compilé en fast-math.
#pragma once

#include "Contracts/PanContracts.h"
#include "GroundPatch/PanDetMath.h"

namespace PanTest
{
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::LengthMm;
	using Pan::Contracts::Vec3d;

	/** Plan tangent local en un point (lat, lon en degrés, hauteur en m). */
	struct LocalPlane
	{
		Vec3d Origin;
		Vec3d East;
		Vec3d North;
		Vec3d Up;
	};

	LocalPlane MakePlane(double LatDeg, double LonDeg, double HeightM);

	/** Point du plan : Origin + X·East + Y·North (m). */
	Vec3d At(const LocalPlane& L, double XM, double YM);

	/** Point du plan décalé de (DX, DY) mm, en entiers (déplacements exacts en mm). */
	Vec3d AtMm(const LocalPlane& L, int64_t XMm, int64_t YMm);

	double Dist(const Vec3d& A, const Vec3d& B);

	/** Passage aléatoire centré en (CX, CY) m : longueur LenMm, angle tiré, largeur WidthMm.
	 *  Renvoie l'aire théorique (longueur 3D × largeur) en cm², en double. */
	double RandomStroke(PanGround::PanRng& Rng, const LocalPlane& L, double CXM, double CYM, int64_t LenMm, LengthMm WidthMm, CleanStroke& Out);

	/** Passage de A à B (points du plan en mm). */
	void StrokeMm(const LocalPlane& L, int64_t AXMm, int64_t AYMm, int64_t BXMm, int64_t BYMm, LengthMm WidthMm, CleanStroke& Out);

	/** Uniforme dans [Lo, Hi] (entier). */
	int64_t RandRange(PanGround::PanRng& Rng, int64_t Lo, int64_t Hi);
}
