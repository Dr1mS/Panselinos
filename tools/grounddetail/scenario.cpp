// Pansélinos - Sol proche : entrées des tests, flottant strict.
#include "scenario.h"

#include "GroundPatch/PanDetMath.h"
#include "../../PanselinosPOC/Source/PanselinosPOC/Private/GroundPatch/PanFloatModel.h"

PAN_FP_STRICT_BEGIN

namespace PanTest
{
	namespace DetMath = PanGround::DetMath;

	namespace
	{
		Vec3d Add(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		Vec3d Scale(const Vec3d& A, double S) { return Vec3d{ A.X * S, A.Y * S, A.Z * S }; }
	}

	LocalPlane MakePlane(double LatDeg, double LonDeg, double HeightM)
	{
		LocalPlane L;
		L.Origin = Pan::Contracts::FromLatLonHeight(LatDeg, LonDeg, HeightM);
		Pan::Contracts::LocalFrameAt(L.Origin, L.East, L.North, L.Up);
		return L;
	}

	Vec3d At(const LocalPlane& L, double XM, double YM)
	{
		return Add(L.Origin, Add(Scale(L.East, XM), Scale(L.North, YM)));
	}

	double Dist(const Vec3d& A, const Vec3d& B) { return Pan::Contracts::DistanceM(A, B); }

	double Deg(double D) { return D * DetMath::kDegToRad; }

	PanGround::PanPatchResult BuildTestPatch(uint64_t Seed, double SizeM, double LatDeg, double LonDeg)
	{
		PanGround::PanPatchRequest Req;
		Req.latDeg = LatDeg;
		Req.lonDeg = LonDeg;
		Req.seed = Seed;
		Req.sizeM = SizeM;
		Req.stepM = 0.5;
		const PanGround::PanHeightSampler Sampler = [](double La, double Lo)
		{
			double V[3];
			DetMath::LatLonToUnit(La, Lo, V);
			const double X = V[0] * 1737400.0, Y = V[1] * 1737400.0, Z = V[2] * 1737400.0;
			return -1900.0 + 20.0 * DetMath::Sin(X / 900.0) * DetMath::Cos(Y / 1300.0) + 6.0 * DetMath::Sin(Z / 500.0);
		};
		return PanGround::BuildGroundPatch(Req, Sampler);
	}

	void StrokeM(const LocalPlane& L, double AX, double AY, double BX, double BY, LengthMm WidthMm, CleanStroke& Out)
	{
		Out.From = At(L, AX, AY);
		Out.To = At(L, BX, BY);
		Out.Up = L.Up;
		Out.WidthMm = WidthMm;
	}

	void WalkSamples(const LocalPlane& L, double OffsetXM, double OffsetYM, double SpeedMps, double DtS, int Ticks,
		std::vector<Vec3d>& OutFeet, std::vector<uint8_t>& OutGrounded)
	{
		OutFeet.clear();
		OutGrounded.clear();
		for (int K = 0; K < Ticks; ++K)
		{
			const double S = SpeedMps * DtS * double(K);   // distance parcourue
			double X, Y;
			if (S < 6.0) { X = S; Y = 0.0; }
			else
			{
				// Quart de cercle de rayon 4 m, puis ligne droite vers le nord.
				const double A = (S - 6.0) / 4.0;
				if (A < 1.5707963267948966) { X = 6.0 + 4.0 * DetMath::Sin(A); Y = 4.0 - 4.0 * DetMath::Cos(A); }
				else { X = 10.0; Y = 4.0 + (S - 6.0 - 4.0 * 1.5707963267948966); }
			}
			const bool bAir = S > 9.0 && S < 10.2;   // un bond
			OutFeet.push_back(At(L, OffsetXM + X, OffsetYM + Y));
			OutGrounded.push_back(bAir ? 0 : 1);
		}
	}

	void SyntheticGrain(int N, double PixelM, uint64_t Seed, std::vector<float>& Out)
	{
		Out.assign(size_t(N) * size_t(N), 0.f);
		std::vector<double> H(size_t(N) * size_t(N), 0.0);
		const double Period = double(N) * PixelM;
		PanGround::PanRng R(PanGround::PanMix64(Seed ^ 0x475241494E5345ull));
		// Ondulation douce (périodique).
		for (int Y = 0; Y < N; ++Y)
			for (int X = 0; X < N; ++X)
			{
				const double U = double(X) / double(N) * DetMath::kTwoPi, V = double(Y) / double(N) * DetMath::kTwoPi;
				H[size_t(Y) * size_t(N) + size_t(X)] = 0.0006 * DetMath::Sin(3.0 * U + 1.0) * DetMath::Cos(2.0 * V)
					+ 0.0003 * DetMath::Sin(7.0 * U + 5.0 * V);
			}
		// Cratères (creux à rempart) et cailloux (bosses), distance périodique.
		auto Stamp = [&](double CX, double CY, double RM, double Amp, bool bCrater)
		{
			const int RPx = int(DetMath::Floor(RM * 1.6 / PixelM)) + 1;
			const int IX = int(DetMath::Floor(CX / PixelM)), IY = int(DetMath::Floor(CY / PixelM));
			for (int DY = -RPx; DY <= RPx; ++DY)
				for (int DX = -RPx; DX <= RPx; ++DX)
				{
					const double PX = (double(IX + DX) + 0.5) * PixelM - CX, PY = (double(IY + DY) + 0.5) * PixelM - CY;
					const double Rr = DetMath::Sqrt(PX * PX + PY * PY) / RM;
					double V = 0.0;
					if (bCrater)
					{
						if (Rr < 1.0) V = -Amp * (1.0 - Rr * Rr) + 0.15 * Amp * Rr * Rr;
						else if (Rr < 1.6) V = 0.15 * Amp * (1.6 - Rr) / 0.6;
					}
					else if (Rr < 1.0) V = Amp * DetMath::Sqrt(1.0 - Rr * Rr);
					if (V == 0.0) continue;
					int X = (IX + DX) % N; if (X < 0) X += N;
					int Y = (IY + DY) % N; if (Y < 0) Y += N;
					double& C = H[size_t(Y) * size_t(N) + size_t(X)];
					C = bCrater ? C + V : (C > V + C ? C : C + V);
				}
		};
		for (int K = 0; K < 40; ++K)
		{
			const double CX = R.Uniform01() * Period, CY = R.Uniform01() * Period;
			const double D = 0.004 + 0.08 * R.Uniform01() * R.Uniform01();
			Stamp(CX, CY, 0.5 * D, 0.1 * D, true);
		}
		for (int K = 0; K < 60; ++K)
		{
			const double CX = R.Uniform01() * Period, CY = R.Uniform01() * Period;
			const double D = 0.003 + 0.03 * R.Uniform01() * R.Uniform01();
			Stamp(CX, CY, 0.5 * D, 0.3 * D, false);
		}
		for (size_t I = 0; I < H.size(); ++I) Out[I] = float(H[I]);
	}
}

PAN_FP_STRICT_END
