// Pansélinos - Sol proche : entrées des tests, calculées en flottant strict
// (scenario.cpp) pour être identiques même quand le test est compilé en fast-math.
#pragma once

#include "Contracts/PanContracts.h"
#include "GroundPatch/PanGroundPatch.h"

#include <cstdint>
#include <vector>

namespace PanTest
{
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::LengthMm;
	using Pan::Contracts::Vec3d;

	constexpr double kApolloLat = 0.67408;
	constexpr double kApolloLon = 23.47297;

	struct LocalPlane
	{
		Vec3d Origin;
		Vec3d East;
		Vec3d North;
		Vec3d Up;
	};
	LocalPlane MakePlane(double LatDeg, double LonDeg, double HeightM);
	/** Origin + X·East + Y·North (m). */
	Vec3d At(const LocalPlane& L, double XM, double YM);
	double Dist(const Vec3d& A, const Vec3d& B);

	/** Patch de sol de test (relief synthétique doux), au site d'Apollo 11. */
	PanGround::PanPatchResult BuildTestPatch(uint64_t Seed, double SizeM, double LatDeg = kApolloLat, double LonDeg = kApolloLon);

	/** Passage de (AX, AY) à (BX, BY) m sur le plan. */
	void StrokeM(const LocalPlane& L, double AX, double AY, double BX, double BY, LengthMm WidthMm, CleanStroke& Out);

	/** Marche d'un joueur : pieds à chaque tick (DtS), au sol sauf pendant un
	 *  bond. Trajet : ligne droite, virage, bond, ligne droite. */
	void WalkSamples(const LocalPlane& L, double OffsetXM, double OffsetYM, double SpeedMps, double DtS, int Ticks,
		std::vector<Vec3d>& OutFeet, std::vector<uint8_t>& OutGrounded);

	/** Texture de hauteur périodique de test (N × N, pas PixelM) : creux et bosses
	 *  de 2 mm à 5 cm, comme la couche grain du régolithe. */
	void SyntheticGrain(int N, double PixelM, uint64_t Seed, std::vector<float>& Out);

	/** Angle en radians depuis des degrés (calcul strict). */
	double Deg(double D);
}
