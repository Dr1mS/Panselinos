// Pansélinos - Ciel lunaire (lot C)
#include "PanSkyMath.h"

#include <algorithm>
#include <cmath>

namespace PanSky
{
	double Dot(const FVec3& A, const FVec3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }

	FVec3 Cross(const FVec3& A, const FVec3& B)
	{
		return FVec3(A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X);
	}

	double Length(const FVec3& A) { return std::sqrt(Dot(A, A)); }

	FVec3 Normalize(const FVec3& A)
	{
		const double L = Length(A);
		return L > 0.0 ? A * (1.0 / L) : FVec3(0.0, 0.0, 0.0);
	}

	double AngleDeg(const FVec3& A, const FVec3& B)
	{
		// atan2 plutôt qu'acos : précis aussi pour les petits angles (disque solaire).
		return std::atan2(Length(Cross(A, B)), Dot(A, B)) * kRadToDeg;
	}

	FMat3 FMat3::operator*(const FMat3& B) const
	{
		const FVec3 C0(B.R0.X, B.R1.X, B.R2.X), C1(B.R0.Y, B.R1.Y, B.R2.Y), C2(B.R0.Z, B.R1.Z, B.R2.Z);
		FMat3 M;
		M.R0 = FVec3(Dot(R0, C0), Dot(R0, C1), Dot(R0, C2));
		M.R1 = FVec3(Dot(R1, C0), Dot(R1, C1), Dot(R1, C2));
		M.R2 = FVec3(Dot(R2, C0), Dot(R2, C1), Dot(R2, C2));
		return M;
	}

	FMat3 FMat3::Identity()
	{
		FMat3 M;
		M.R0 = FVec3(1, 0, 0);
		M.R1 = FVec3(0, 1, 0);
		M.R2 = FVec3(0, 0, 1);
		return M;
	}

	FMat3 FMat3::RotX(double ADeg)
	{
		const double C = std::cos(ADeg * kDegToRad), S = std::sin(ADeg * kDegToRad);
		FMat3 M;
		M.R0 = FVec3(1, 0, 0);
		M.R1 = FVec3(0, C, -S);
		M.R2 = FVec3(0, S, C);
		return M;
	}

	FMat3 FMat3::RotZ(double ADeg)
	{
		const double C = std::cos(ADeg * kDegToRad), S = std::sin(ADeg * kDegToRad);
		FMat3 M;
		M.R0 = FVec3(C, -S, 0);
		M.R1 = FVec3(S, C, 0);
		M.R2 = FVec3(0, 0, 1);
		return M;
	}

	static double Wrap360(double A)
	{
		A = std::fmod(A, 360.0);
		return A < 0.0 ? A + 360.0 : A;
	}

	double JulianDay(int Year, int Month, int Day, int Hour, int Minute, double Second)
	{
		// Meeus, chap. 7 (calendrier grégorien).
		if (Month <= 2)
		{
			Year -= 1;
			Month += 12;
		}
		const int A = Year / 100;
		const int B = 2 - A + A / 4;
		const double DayFraction = (Hour + (Minute + Second / 60.0) / 60.0) / 24.0;
		return std::floor(365.25 * (Year + 4716)) + std::floor(30.6001 * (Month + 1)) + Day + DayFraction + B - 1524.5;
	}

	double GmstDeg(double JD)
	{
		const double T = (JD - 2451545.0) / 36525.0;
		return Wrap360(280.46061837 + 360.98564736629 * (JD - 2451545.0) + 0.000387933 * T * T - T * T * T / 38710000.0);
	}

	double SolarLongitudeDeg(double JD)
	{
		const double T = (JD - 2451545.0) / 36525.0;
		const double L0 = 280.46646 + 36000.76983 * T + 0.0003032 * T * T;
		const double M = (357.52911 + 35999.05029 * T - 0.0001537 * T * T) * kDegToRad;
		const double C = (1.914602 - 0.004817 * T - 0.000014 * T * T) * std::sin(M)
			+ (0.019993 - 0.000101 * T) * std::sin(2.0 * M) + 0.000289 * std::sin(3.0 * M);
		const double Omega = (125.04 - 1934.136 * T) * kDegToRad;
		return Wrap360(L0 + C - 0.00569 - 0.00478 * std::sin(Omega));
	}

	FMat3 EquatorialToMoonFixed(const FVec3& SunDirME, double SolarLongitude)
	{
		const double SunLonME = std::atan2(SunDirME.Y, SunDirME.X) * kRadToDeg;
		const double Theta = SolarLongitude - SunLonME; // longitude écliptique de l'axe +X du repère ME
		return FMat3::RotZ(-Theta) * FMat3::RotX(-kObliquityDeg);
	}

	FVec3 EquatorialUnit(double RaDeg, double DecDeg)
	{
		const double Ra = RaDeg * kDegToRad, Dec = DecDeg * kDegToRad;
		return FVec3(std::cos(Dec) * std::cos(Ra), std::cos(Dec) * std::sin(Ra), std::sin(Dec));
	}

	FVec3 EarthCenterME() { return FVec3(kEarthMoonDistanceM, 0.0, 0.0); }

	void EarthBodyAxesME(const FMat3& EqToME, double Gmst, FVec3& OutX, FVec3& OutY, FVec3& OutZ)
	{
		const double C = std::cos(Gmst * kDegToRad), S = std::sin(Gmst * kDegToRad);
		OutX = EqToME.Apply(FVec3(C, S, 0.0));
		OutY = EqToME.Apply(FVec3(-S, C, 0.0));
		OutZ = EqToME.Apply(FVec3(0.0, 0.0, 1.0));
	}

	FVec3 EarthDirectionFrom(const FVec3& ObserverME, double& OutAngularRadiusDeg)
	{
		const FVec3 D = EarthCenterME() - ObserverME;
		const double L = Length(D);
		OutAngularRadiusDeg = std::asin(std::min(1.0, kEarthRadiusM / L)) * kRadToDeg;
		return D * (1.0 / L);
	}

	void HorizontalCoords(const FVec3& ObserverME, const FVec3& DirME, double& OutElevationDeg, double& OutAzimuthDeg)
	{
		const FVec3 Up = Normalize(ObserverME);
		FVec3 East = Cross(FVec3(0, 0, 1), Up);
		if (Length(East) < 1e-12)
		{
			East = FVec3(0, 1, 0); // pôle : azimut arbitraire
		}
		East = Normalize(East);
		const FVec3 North = Cross(Up, East);
		const FVec3 D = Normalize(DirME);
		OutElevationDeg = std::asin(std::clamp(Dot(D, Up), -1.0, 1.0)) * kRadToDeg;
		OutAzimuthDeg = Wrap360(std::atan2(Dot(D, East), Dot(D, North)) * kRadToDeg);
	}

	bool RayHitsSphere(const FVec3& Origin, const FVec3& Dir, double Radius)
	{
		const FVec3 D = Normalize(Dir);
		const double B = Dot(Origin, D);
		const double C = Dot(Origin, Origin) - Radius * Radius;
		if (C <= 0.0)
		{
			return true; // origine à l'intérieur
		}
		if (B >= 0.0)
		{
			return false; // la sphère est derrière
		}
		return B * B - C >= 0.0;
	}

	double EarthPhaseAngleDeg(const FVec3& DirToEarth, const FVec3& DirToSun)
	{
		// Le Soleil est à l'infini : vu de la Terre, il est dans la même direction que vu de la Lune.
		// Phase = angle Soleil-Terre-Lune = angle entre (Terre→Soleil) et (Terre→Lune).
		return AngleDeg(DirToSun, -DirToEarth);
	}

	double IlluminatedFraction(double PhaseAngleDeg)
	{
		return 0.5 * (1.0 + std::cos(PhaseAngleDeg * kDegToRad));
	}

	double LambertPhase(double PhaseAngleDeg)
	{
		const double A = std::clamp(PhaseAngleDeg, 0.0, 180.0) * kDegToRad;
		return (std::sin(A) + (kPi - A) * std::cos(A)) / kPi;
	}

	double EarthshineLux(double PhaseAngleDeg, double SunLux)
	{
		const double R = kEarthRadiusM / kEarthMoonDistanceM;
		return SunLux * kEarthGeometricAlbedo * R * R * LambertPhase(PhaseAngleDeg);
	}

	double AdaptationLuminance(const FStarVisibilityInput& In, const FStarVisibilityTuning& T)
	{
		// Part du champ vertical sous l'horizon : là où se trouve le sol.
		const double GroundFraction = std::clamp((0.5 * In.VerticalFovDeg - In.ViewElevationDeg) / std::max(1.0, In.VerticalFovDeg), 0.0, 1.0);
		double L = T.DarkSkyLuminance;

		// Sol éclairé par le Soleil (luminance lambertienne réelle).
		const bool bDay = In.SunElevationDeg > -kSunAngularRadiusDeg;
		if (bDay)
		{
			const double SinEl = std::max(0.0, std::sin(In.SunElevationDeg * kDegToRad));
			const double GroundLum = kSunIlluminanceLux * SinEl * kMoonNormalAlbedo / kPi;
			L += (GroundFraction + T.PeripheralFraction) * GroundLum;
		}
		// Sol éclairé par la Terre.
		{
			const double SinEl = std::max(0.0, std::sin(In.EarthElevationDeg * kDegToRad));
			const double GroundLum = In.EarthshineLux * SinEl * kMoonNormalAlbedo / kPi;
			L += (GroundFraction + T.PeripheralFraction) * GroundLum;
		}
		// Éblouissement (Stiles-Holladay : L_voile = 10 E / θ², θ en degrés).
		auto Glare = [&T](double Lux, double AngleToSourceDeg)
		{
			const double A = std::clamp(AngleToSourceDeg, T.GlareMinAngleDeg, T.GlareMaxAngleDeg);
			return 10.0 * Lux / (A * A);
		};
		if (bDay && In.bCameraInSunlight)
		{
			L += Glare(kSunIlluminanceLux, In.ViewToSunDeg);
		}
		if (In.bEarthVisible)
		{
			L += Glare(In.EarthshineLux, In.ViewToEarthDeg);
		}
		return L;
	}

	double LimitingMagnitude(double BackgroundLuminance, const FStarVisibilityTuning& T)
	{
		return std::min(T.MaxLimitingMagnitude, T.LimitConstant - 1.25 * std::log10(std::max(1e-9, BackgroundLuminance)));
	}

	double AdaptLog10(double Current, double Target, double DeltaSeconds, double DarkTau, double BrightTau)
	{
		const double Tau = Target < Current ? DarkTau : BrightTau;
		if (Tau <= 0.0)
		{
			return Target;
		}
		return Current + (Target - Current) * (1.0 - std::exp(-DeltaSeconds / Tau));
	}
}
