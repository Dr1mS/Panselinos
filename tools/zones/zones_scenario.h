// Pansélinos - tests de la coop à 8 sur 2 hôtes : positions et passages des
// scénarios, calculés en flottant strict (zones_scenario.cpp) pour que les
// entrées soient les mêmes dans toutes les configurations de compilation.
// Les positions des scénarios sont en millimètres entiers (est, nord) depuis
// l'étage de descente d'Apollo 11.
#pragma once

#include "Contracts/PanContracts.h"

#include <cstdint>

namespace ZoneScenario
{
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::Vec3d;

	constexpr double kSiteLatDeg = 0.67416;
	constexpr double kSiteLonDeg = 23.47314;
	constexpr double kGroundHeightM = -1900.0;

	/** Point au sol à (EastMm, NorthMm) du site. */
	Vec3d GroundMm(int64_t EastMm, int64_t NorthMm);

	/** Géométrie d'un passage de (E0, N0) à (E1, N1) mm : From, To, Up. */
	void StrokeGeometry(int64_t E0, int64_t N0, int64_t E1, int64_t N1, CleanStroke& Out);
}
