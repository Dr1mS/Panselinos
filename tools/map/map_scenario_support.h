// Pansélinos - Carte et globe (lot E0-19) : passages d'outil pour les tests.
// Tous les calculs en double vivent dans map_scenario_support.cpp, compilé en
// flottant strict : les mêmes passages sur chaque compilateur, même quand le
// test est compilé en fast-math (même méthode que tools/cleanliness/scenario).
#pragma once

#include "Contracts/PanContracts.h"

#include <cstdint>
#include <vector>

namespace MapTest
{
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::ICleanAuthority;
	using Pan::Contracts::LengthMm;
	using Pan::Contracts::Vec3d;

	/** Site d'Apollo 11 (étage de descente, Data/Heritage/apollo11.json). */
	constexpr double kApollo11LatDeg = 0.67416;
	constexpr double kApollo11LonDeg = 23.47314;

	struct Plane
	{
		Vec3d Origin;
		Vec3d East;
		Vec3d North;
		Vec3d Up;
	};

	Plane MakePlane(double LatDeg, double LonDeg);
	/** Point du plan : Origin + XM·East + YM·North. */
	Vec3d At(const Plane& L, double XM, double YM);

	/** Fait passer un outil de largeur WidthMm de A à B (m dans le plan), en
	 *  morceaux d'au plus 3,5 m, sur l'autorité. Renvoie l'aire nettoyée (cm²). */
	int64_t Sweep(ICleanAuthority& Auth, const Plane& L, double AXM, double AYM, double BXM, double BYM, LengthMm WidthMm,
		uint32_t& Seq, int64_t& TimeMs);

	/** Nettoie un rectangle en allers-retours (bandes de largeur WidthMm, recouvrement
	 *  de 5 %), comme un joueur qui tond une pelouse. */
	int64_t SweepRect(ICleanAuthority& Auth, const Plane& L, double X0M, double Y0M, double WM, double HM, LengthMm WidthMm,
		uint32_t& Seq, int64_t& TimeMs);
}
