// Pansélinos - Ciel lunaire (lot C) : tests hors moteur des calculs du ciel.
//   g++ -std=c++17 -O2 -Wall -Wextra -I PanselinosPOC/Source/PanselinosPOC/Private/Sky
//       tools/sky/test_skymath.cpp PanselinosPOC/Source/PanselinosPOC/Private/Sky/PanSkyMath.cpp -o test_skymath
//   ./test_skymath
#include "PanSkyMath.h"

#include <cmath>
#include <cstdio>

using namespace PanSky;

static int GFailures = 0;

static void Check(bool bOk, const char* What, double Value)
{
	std::printf("%s  %-62s %.6f\n", bOk ? "ok  " : "ECHEC", What, Value);
	if (!bOk)
	{
		++GFailures;
	}
}

static bool Near(double A, double B, double Tol) { return std::fabs(A - B) <= Tol; }

static FVec3 SiteME(double LatDeg, double LonDeg, double HeightM)
{
	const double R = kMoonRadiusM + HeightM;
	const double La = LatDeg * kDegToRad, Lo = LonDeg * kDegToRad;
	return FVec3(R * std::cos(La) * std::cos(Lo), R * std::cos(La) * std::sin(Lo), R * std::sin(La));
}

static FVec3 Direction(const FVec3& Site, double AzDeg, double ElDeg)
{
	const FVec3 Up = Normalize(Site);
	const FVec3 East = Normalize(Cross(FVec3(0, 0, 1), Up));
	const FVec3 North = Cross(Up, East);
	const double Az = AzDeg * kDegToRad, El = ElDeg * kDegToRad;
	return (North * std::cos(Az) + East * std::sin(Az)) * std::cos(El) + Up * std::sin(El);
}

int main()
{
	// --- Temps (exemples de Meeus, Astronomical Algorithms, 2e éd.) ---
	Check(Near(GmstDeg(JulianDay(1987, 4, 10, 0, 0, 0.0)), 197.693195, 1e-4), "GMST 1987-04-10 0h (Meeus 12.a : 197,693195)", GmstDeg(JulianDay(1987, 4, 10, 0, 0, 0.0)));
	Check(Near(GmstDeg(JulianDay(1987, 4, 10, 19, 21, 0.0)), 128.7378734, 1e-4), "GMST 1987-04-10 19:21 (Meeus 12.b : 128,7378734)", GmstDeg(JulianDay(1987, 4, 10, 19, 21, 0.0)));
	Check(Near(SolarLongitudeDeg(2448908.5), 199.90895, 0.01), "Longitude du Soleil 1992-10-13 (Meeus 25.a : 199,90895)", SolarLongitudeDeg(2448908.5));

	const double JdApollo = JulianDay(1969, 7, 20, 20, 17, 40.0);
	std::printf("      Alunissage d'Apollo 11 : JD %.5f, GMST %.3f°, longitude du Soleil %.3f°\n",
		JdApollo, GmstDeg(JdApollo), SolarLongitudeDeg(JdApollo));

	// --- Terre vue d'Apollo 11 ---
	const FVec3 Apollo = SiteME(0.67416, 23.47314, -1900.0);
	double EarthRadiusDeg = 0.0;
	const FVec3 ToEarth = EarthDirectionFrom(Apollo, EarthRadiusDeg);
	double El = 0.0, Az = 0.0;
	HorizontalCoords(Apollo, ToEarth, El, Az);
	Check(Near(2.0 * EarthRadiusDeg, 1.90, 0.02), "Diamètre apparent de la Terre (°)", 2.0 * EarthRadiusDeg);
	Check(Near(El, 66.5, 0.5), "Hauteur de la Terre vue d'Apollo 11 (°)", El);
	Check(Az > 260.0 && Az < 272.0, "Azimut de la Terre vue d'Apollo 11 (°, ouest)", Az);
	Check(!RayHitsSphere(Apollo, ToEarth, kMoonRadiusM + kLowestTerrainM), "Terre non masquée par la Lune à Apollo 11", 0.0);

	// --- Face cachée ---
	const FVec3 FarSide = SiteME(0.0, 180.0, 0.0);
	const FVec3 ToEarthFar = EarthDirectionFrom(FarSide, EarthRadiusDeg);
	HorizontalCoords(FarSide, ToEarthFar, El, Az);
	Check(El < -80.0, "Hauteur de la Terre sur la face cachée (°)", El);
	Check(RayHitsSphere(FarSide, ToEarthFar, kMoonRadiusM + kLowestTerrainM), "Terre masquée par la Lune sur la face cachée", 0.0);
	const FVec3 Limb = SiteME(0.0, 90.5, 0.0);
	HorizontalCoords(Limb, EarthDirectionFrom(Limb, EarthRadiusDeg), El, Az);
	Check(Near(El, -0.5, 0.3), "Terre au ras de l'horizon au limbe (lon 90,5°)", El);

	// --- Repère du ciel ---
	const double SunLonME = 100.0, LambdaSun = 117.6;
	const FVec3 SunME = FVec3(std::cos(SunLonME * kDegToRad), std::sin(SunLonME * kDegToRad), 0.0);
	const FMat3 EqToME = EquatorialToMoonFixed(SunME, LambdaSun);
	const double Eps = kObliquityDeg * kDegToRad, L = LambdaSun * kDegToRad;
	const FVec3 SunEq(std::cos(L), std::sin(L) * std::cos(Eps), std::sin(L) * std::sin(Eps));
	const FVec3 SunBack = EqToME.Apply(SunEq);
	Check(AngleDeg(SunBack, SunME) < 1e-9, "Le Soleil du catalogue retombe sur le Soleil du jeu (°)", AngleDeg(SunBack, SunME));
	const double Det = Dot(EqToME.R0, Cross(EqToME.R1, EqToME.R2));
	Check(Near(Det, 1.0, 1e-12), "Rotation propre (déterminant)", Det);
	FVec3 Ex, Ey, Ez;
	EarthBodyAxesME(EqToME, 123.0, Ex, Ey, Ez);
	Check(Near(Ez.Z, std::cos(Eps), 1e-9), "Axe de la Terre incliné de 23,44° sur le pôle lunaire", Ez.Z);
	Check(Near(Dot(Cross(Ex, Ey), Ez), 1.0, 1e-12), "Repère terrestre droitier", Dot(Cross(Ex, Ey), Ez));
	// Pôle nord céleste : doit être à ~23,4° du pôle lunaire (pôle lunaire ≈ pôle de l'écliptique).
	Check(Near(AngleDeg(EqToME.Apply(FVec3(0, 0, 1)), FVec3(0, 0, 1)), 23.4393, 1e-6), "Pôle céleste à 23,44° du pôle lunaire", AngleDeg(EqToME.Apply(FVec3(0, 0, 1)), FVec3(0, 0, 1)));

	// --- Phase et clair de Terre ---
	Check(Near(EarthshineLux(0.0), 15.3, 0.3), "Clair de Terre à Terre pleine (lux)", EarthshineLux(0.0));
	Check(Near(EarthshineLux(90.0) / EarthshineLux(0.0), 1.0 / kPi, 1e-9), "Clair de Terre au premier quartier / plein", EarthshineLux(90.0) / EarthshineLux(0.0));
	// Soleil derrière la Terre (vu de la Lune) : Terre nouvelle.
	Check(Near(EarthPhaseAngleDeg(FVec3(1, 0, 0), FVec3(1, 0, 0)), 180.0, 1e-9), "Soleil derrière la Terre : Terre nouvelle (phase 180°)", EarthPhaseAngleDeg(FVec3(1, 0, 0), FVec3(1, 0, 0)));
	Check(Near(EarthPhaseAngleDeg(FVec3(1, 0, 0), FVec3(-1, 0, 0)), 0.0, 1e-9), "Soleil dans le dos de la Lune : Terre pleine", EarthPhaseAngleDeg(FVec3(1, 0, 0), FVec3(-1, 0, 0)));

	// --- Visibilité des étoiles (proposition) ---
	const FVec3 SunPoc = Direction(Apollo, 90.0, 12.0);
	FStarVisibilityInput In;
	In.SunElevationDeg = 12.0;
	In.VerticalFovDeg = 60.0;
	In.ViewElevationDeg = 70.0;
	In.ViewToSunDeg = AngleDeg(SunPoc, Direction(Apollo, 270.0, 70.0));
	In.bCameraInSunlight = true;
	In.EarthshineLux = EarthshineLux(EarthPhaseAngleDeg(ToEarth, SunPoc));
	In.EarthElevationDeg = 66.5;
	const double MSun = LimitingMagnitude(AdaptationLuminance(In));
	Check(MSun < -1.2, "Jour, au soleil, regard vers le zénith : m_lim (aucune étoile)", MSun);
	In.ViewElevationDeg = 0.0;
	const double MSunH = LimitingMagnitude(AdaptationLuminance(In));
	Check(MSunH < -1.5, "Jour, au soleil, regard à l'horizon : m_lim", MSunH);
	In.ViewElevationDeg = 70.0;
	In.bCameraInSunlight = false;
	const double MShadow = LimitingMagnitude(AdaptationLuminance(In));
	Check(MShadow > -0.8 && MShadow < 0.8, "Jour, dans l'ombre, regard vers le zénith : quelques étoiles", MShadow);
	In.ViewElevationDeg = 0.0;
	const double MShadowH = LimitingMagnitude(AdaptationLuminance(In));
	Check(MShadowH < -1.2, "Jour, dans l'ombre, sol éclairé dans le champ : aucune", MShadowH);

	FStarVisibilityInput Night;
	Night.SunElevationDeg = -30.0;
	Night.bCameraInSunlight = false;
	Night.ViewElevationDeg = 70.0;
	Night.EarthshineLux = EarthshineLux(0.0);
	Night.EarthElevationDeg = 66.5;
	Night.bEarthVisible = true;
	Night.ViewToEarthDeg = 40.0;
	const double MNightNear = LimitingMagnitude(AdaptationLuminance(Night));
	Check(MNightNear > 2.5 && MNightNear < 4.5, "Nuit, face visible, Terre pleine, regard en l'air", MNightNear);
	Night.EarthshineLux = 0.0;
	Night.bEarthVisible = false;
	const double MNightFar = LimitingMagnitude(AdaptationLuminance(Night));
	Check(MNightFar > 6.0, "Nuit, face cachée, regard en l'air : ciel plein", MNightFar);

	// --- Adaptation ---
	double Log = 3.0;
	for (int I = 0; I < 60; ++I)
	{
		Log = AdaptLog10(Log, -3.0, 1.0 / 60.0);
	}
	Check(Log > 1.0 && Log < 2.0, "Vers le sombre : lent (log10 après 1 s, de 3 vers -3)", Log);
	Log = -3.0;
	for (int I = 0; I < 60; ++I)
	{
		Log = AdaptLog10(Log, 3.0, 1.0 / 60.0);
	}
	Check(Log > 2.4, "Vers le clair : rapide (log10 après 1 s, de -3 vers 3)", Log);

	std::printf("\n%s (%d échec(s))\n", GFailures == 0 ? "TOUS LES TESTS PASSENT" : "DES TESTS ÉCHOUENT", GFailures);
	return GFailures == 0 ? 0 : 1;
}
