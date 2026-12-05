// Pansélinos - tests du lot E0-10 : positions des scénarios (flottant strict).
#include "coop_scenario.h"

#include <cmath>

namespace CoopScenario
{
	using namespace Pan::Contracts;

	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
	}

	Vec3d Ground(double EastM, double NorthM)
	{
		const double R = kMoonRadiusM + kGroundHeightM;
		const double Lat = kSiteLatDeg + NorthM / R * 180.0 / kPi;
		const double Lon = kSiteLonDeg + EastM / (R * std::cos(kSiteLatDeg * kPi / 180.0)) * 180.0 / kPi;
		return FromLatLonHeight(Lat, Lon, kGroundHeightM);
	}

	Vec3d Heading(const Vec3d& Where, double East, double North)
	{
		Vec3d E, N, U;
		LocalFrameAt(Where, E, N, U);
		const Vec3d D{ E.X * East + N.X * North, E.Y * East + N.Y * North, E.Z * East + N.Z * North };
		const double L = std::sqrt(D.X * D.X + D.Y * D.Y + D.Z * D.Z);
		return Vec3d{ D.X / L, D.Y / L, D.Z / L };
	}

	Vec3d Move(const Vec3d& Where, double EastM, double NorthM)
	{
		Vec3d E, N, U;
		LocalFrameAt(Where, E, N, U);
		const Vec3d P{ Where.X + E.X * EastM + N.X * NorthM, Where.Y + E.Y * EastM + N.Y * NorthM, Where.Z + E.Z * EastM + N.Z * NorthM };
		double Lat = 0.0, Lon = 0.0, H = 0.0;
		ToLatLonHeight(P, Lat, Lon, H);
		return FromLatLonHeight(Lat, Lon, kGroundHeightM);
	}
}
