// Pansélinos - tests du lot E0-10 : positions des scénarios, calculées en
// flottant strict (coop_scenario.cpp) pour que les passages soient les mêmes
// dans toutes les configurations de compilation.
#pragma once

#include "Contracts/PanContracts.h"

namespace CoopScenario
{
	using Pan::Contracts::Vec3d;

	/** Site d'Apollo 11 (étage de descente, GDD §2.3) et hauteur du sol (m). */
	constexpr double kSiteLatDeg = 0.67416;
	constexpr double kSiteLonDeg = 23.47314;
	constexpr double kGroundHeightM = -1900.0;

	/** Point au sol à (EastM, NorthM) du site, à la hauteur du sol. */
	Vec3d Ground(double EastM, double NorthM);

	/** Direction locale (est, nord) au point Where, normée. */
	Vec3d Heading(const Vec3d& Where, double East, double North);

	/** Where déplacé de (EastM, NorthM) dans son plan tangent, ramené à la hauteur du sol. */
	Vec3d Move(const Vec3d& Where, double EastM, double NorthM);
}
