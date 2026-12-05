// Pansélinos - GroundPatch
#include "GroundPatch/PanDetMath.h"
#include "PanFloatModel.h"

#include <cmath>

PAN_FP_STRICT_BEGIN

namespace PanGround
{
namespace DetMath
{
	// floor et sqrt sont exacts (IEEE-754) : identiques sur toute machine x64.
	double Floor(double X) { return std::floor(X); }
	double Sqrt(double X) { return std::sqrt(X); }

	// Réduction de Cody-Waite par pi/2 en trois morceaux (constantes de fdlibm).
	// Exacte pour |X| < ~1e6, très au-delà des angles utilisés ici.
	static const double PanPio2_1 = 1.57079632673412561417e+00;
	static const double PanPio2_2 = 6.07710050630396597660e-11;
	static const double PanPio2_3 = 2.02226624871116645580e-21;
	static const double PanTwoOverPi = 6.36619772367581382433e-01;

	static double PanKernelSin(double R)
	{
		const double R2 = R * R;
		double P = 1.0 / 355687428096000.0;
		P = -1.0 / 1307674368000.0 + R2 * P;
		P = 1.0 / 6227020800.0 + R2 * P;
		P = -1.0 / 39916800.0 + R2 * P;
		P = 1.0 / 362880.0 + R2 * P;
		P = -1.0 / 5040.0 + R2 * P;
		P = 1.0 / 120.0 + R2 * P;
		P = -1.0 / 6.0 + R2 * P;
		return R + R * R2 * P;
	}

	static double PanKernelCos(double R)
	{
		const double R2 = R * R;
		double P = 1.0 / 20922789888000.0;
		P = -1.0 / 87178291200.0 + R2 * P;
		P = 1.0 / 479001600.0 + R2 * P;
		P = -1.0 / 3628800.0 + R2 * P;
		P = 1.0 / 40320.0 + R2 * P;
		P = -1.0 / 720.0 + R2 * P;
		P = 1.0 / 24.0 + R2 * P;
		P = -0.5 + R2 * P;
		return 1.0 + R2 * P;
	}

	void SinCos(double X, double& OutSin, double& OutCos)
	{
		const double K = std::floor(X * PanTwoOverPi + 0.5);
		const double R = ((X - K * PanPio2_1) - K * PanPio2_2) - K * PanPio2_3;
		const double S = PanKernelSin(R);
		const double C = PanKernelCos(R);
		const int64_t Quadrant = int64_t(K) & 3;
		switch (Quadrant)
		{
		case 0: OutSin = S; OutCos = C; break;
		case 1: OutSin = C; OutCos = -S; break;
		case 2: OutSin = -S; OutCos = -C; break;
		default: OutSin = -C; OutCos = S; break;
		}
	}

	double Sin(double X) { double S, C; SinCos(X, S, C); return S; }
	double Cos(double X) { double S, C; SinCos(X, S, C); return C; }
	double Tan(double X) { double S, C; SinCos(X, S, C); return S / C; }

	double Atan(double X)
	{
		const bool bNeg = X < 0.0;
		if (bNeg) X = -X;
		bool bInv = false;
		if (X > 1.0) { X = 1.0 / X; bInv = true; }
		double Offset = 0.0;
		const double Tan15 = 0.26794919243112270647; // 2 - sqrt(3)
		const double Sqrt3 = 1.73205080756887729353;
		if (X > Tan15)
		{
			X = (X * Sqrt3 - 1.0) / (Sqrt3 + X);
			Offset = kPi / 6.0;
		}
		// |X| <= 0.268 : série de Taylor jusqu'à X^27.
		const double X2 = X * X;
		double P = 1.0 / 27.0;
		P = -1.0 / 25.0 + X2 * P;
		P = 1.0 / 23.0 + X2 * P;
		P = -1.0 / 21.0 + X2 * P;
		P = 1.0 / 19.0 + X2 * P;
		P = -1.0 / 17.0 + X2 * P;
		P = 1.0 / 15.0 + X2 * P;
		P = -1.0 / 13.0 + X2 * P;
		P = 1.0 / 11.0 + X2 * P;
		P = -1.0 / 9.0 + X2 * P;
		P = 1.0 / 7.0 + X2 * P;
		P = -1.0 / 5.0 + X2 * P;
		P = 1.0 / 3.0 + X2 * P;
		double Result = Offset + (X - X * X2 * P);
		if (bInv) Result = kHalfPi - Result;
		return bNeg ? -Result : Result;
	}

	double Atan2(double Y, double X)
	{
		if (X > 0.0) return Atan(Y / X);
		if (X < 0.0) return (Y >= 0.0) ? Atan(Y / X) + kPi : Atan(Y / X) - kPi;
		if (Y > 0.0) return kHalfPi;
		if (Y < 0.0) return -kHalfPi;
		return 0.0;
	}

	double Asin(double X)
	{
		return Atan2(X, std::sqrt((1.0 - X) * (1.0 + X)));
	}

	static const double PanLn2Hi = 6.93147180369123816490e-01;
	static const double PanLn2Lo = 1.90821492927058770002e-10;
	static const double PanInvLn2 = 1.44269504088896338700e+00;

	double Exp(double X)
	{
		if (X > 709.0) return HUGE_VAL;
		if (X < -745.0) return 0.0;
		const double K = std::floor(X * PanInvLn2 + 0.5);
		const double R = (X - K * PanLn2Hi) - K * PanLn2Lo; // |R| <= 0.35
		double P = 1.0 / 87178291200.0; // 1/14!
		P = 1.0 / 6227020800.0 + R * P;
		P = 1.0 / 479001600.0 + R * P;
		P = 1.0 / 39916800.0 + R * P;
		P = 1.0 / 3628800.0 + R * P;
		P = 1.0 / 362880.0 + R * P;
		P = 1.0 / 40320.0 + R * P;
		P = 1.0 / 5040.0 + R * P;
		P = 1.0 / 720.0 + R * P;
		P = 1.0 / 120.0 + R * P;
		P = 1.0 / 24.0 + R * P;
		P = 1.0 / 6.0 + R * P;
		P = 0.5 + R * P;
		P = 1.0 + R * P;
		P = 1.0 + R * P;
		return std::ldexp(P, int(K)); // ldexp est exact
	}

	double Log(double X)
	{
		if (!(X > 0.0)) return -HUGE_VAL;
		int E = 0;
		double M = std::frexp(X, &E); // exact, M dans [0.5, 1)
		if (M < 0.70710678118654752440) { M *= 2.0; E -= 1; }
		const double F = (M - 1.0) / (M + 1.0); // |F| <= 0.172
		const double F2 = F * F;
		double P = 1.0 / 23.0;
		P = 1.0 / 21.0 + F2 * P;
		P = 1.0 / 19.0 + F2 * P;
		P = 1.0 / 17.0 + F2 * P;
		P = 1.0 / 15.0 + F2 * P;
		P = 1.0 / 13.0 + F2 * P;
		P = 1.0 / 11.0 + F2 * P;
		P = 1.0 / 9.0 + F2 * P;
		P = 1.0 / 7.0 + F2 * P;
		P = 1.0 / 5.0 + F2 * P;
		P = 1.0 / 3.0 + F2 * P;
		const double LogM = 2.0 * (F + F * F2 * P);
		const double DE = double(E);
		return DE * PanLn2Hi + (DE * PanLn2Lo + LogM);
	}

	double Pow(double X, double Y)
	{
		if (X <= 0.0) return 0.0;
		return Exp(Y * Log(X));
	}

	double Cbrt(double X)
	{
		if (X == 0.0) return 0.0;
		const bool bNeg = X < 0.0;
		const double A = bNeg ? -X : X;
		double Y = Exp(Log(A) * (1.0 / 3.0));
		Y = Y - (Y * Y * Y - A) / (3.0 * Y * Y); // un pas de Newton
		return bNeg ? -Y : Y;
	}

	void LatLonToUnit(double LatDeg, double LonDeg, double Out[3])
	{
		double SLat, CLat, SLon, CLon;
		SinCos(LatDeg * kDegToRad, SLat, CLat);
		SinCos(LonDeg * kDegToRad, SLon, CLon);
		Out[0] = CLat * CLon;
		Out[1] = CLat * SLon;
		Out[2] = SLat;
	}

	void UnitToLatLon(const double V[3], double& OutLatDeg, double& OutLonDeg)
	{
		const double H = std::sqrt(V[0] * V[0] + V[1] * V[1]);
		OutLatDeg = Atan2(V[2], H) * kRadToDeg;
		OutLonDeg = Atan2(V[1], V[0]) * kRadToDeg;
	}
}
}

PAN_FP_STRICT_END
