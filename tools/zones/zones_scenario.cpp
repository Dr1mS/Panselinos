// Pansélinos - tests de la coop à 8 sur 2 hôtes : positions (flottant strict).
#include "zones_scenario.h"

#include <cmath>

namespace ZoneScenario
{
	using namespace Pan::Contracts;

	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
	}

	Vec3d GroundMm(int64_t EastMm, int64_t NorthMm)
	{
		const double R = kMoonRadiusM + kGroundHeightM;
		const double EastM = double(EastMm) / 1000.0;
		const double NorthM = double(NorthMm) / 1000.0;
		const double Lat = kSiteLatDeg + NorthM / R * 180.0 / kPi;
		const double Lon = kSiteLonDeg + EastM / (R * std::cos(kSiteLatDeg * kPi / 180.0)) * 180.0 / kPi;
		return FromLatLonHeight(Lat, Lon, kGroundHeightM);
	}

	void StrokeGeometry(int64_t E0, int64_t N0, int64_t E1, int64_t N1, CleanStroke& Out)
	{
		Out.From = GroundMm(E0, N0);
		Out.To = GroundMm(E1, N1);
		Vec3d East, North, Up;
		LocalFrameAt(Out.From, East, North, Up);
		Out.Up = Up;
	}
}
