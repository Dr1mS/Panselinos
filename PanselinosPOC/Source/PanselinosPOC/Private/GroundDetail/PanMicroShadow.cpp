// Pansélinos - Détails du sol proche : carte d'horizon (chantier 3).
#include "GroundDetail/PanMicroShadow.h"

#include "PanGroundDetailCommon.h"

#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

PAN_FP_STRICT_BEGIN

namespace Pan::GroundDetail
{
	using namespace Pan::GroundDetail::Detail;
	namespace DetMath = PanGround::DetMath;

	namespace
	{
		struct Field
		{
			const float* H = nullptr;
			int W = 0, N = 0;
			bool bWrap = true;

			double At(int X, int Y) const
			{
				if (bWrap)
				{
					X %= W; if (X < 0) X += W;
					Y %= N; if (Y < 0) Y += N;
				}
				else
				{
					X = X < 0 ? 0 : (X >= W ? W - 1 : X);
					Y = Y < 0 ? 0 : (Y >= N ? N - 1 : Y);
				}
				return double(H[size_t(Y) * size_t(W) + size_t(X)]);
			}
			double Bilinear(double X, double Y) const
			{
				const double FX = DetMath::Floor(X), FY = DetMath::Floor(Y);
				const int IX = int(FX), IY = int(FY);
				const double TX = X - FX, TY = Y - FY;
				const double A = At(IX, IY), B = At(IX + 1, IY), C = At(IX, IY + 1), D = At(IX + 1, IY + 1);
				return (A + (B - A) * TX) + ((C + (D - C) * TX) - (A + (B - A) * TX)) * TY;
			}
			bool Inside(double X, double Y) const
			{
				return bWrap || (X >= 0.0 && Y >= 0.0 && X <= double(W - 1) && Y <= double(N - 1));
			}
		};

		// Distances de recherche (px) : chaque pixel jusqu'à 16, puis pas croissant
		// (~6 %) : 16 + ~50 échantillons pour 96 px. Mêmes distances partout.
		void SearchDistances(int MaxPx, std::vector<double>& Out)
		{
			Out.clear();
			double T = 1.0;
			while (T <= double(MaxPx))
			{
				Out.push_back(T);
				T = T < 16.0 ? T + 1.0 : T + DetMath::Floor(T * 0.0625 * 4.0 + 0.5) / 4.0;
			}
		}
	}

	bool BakeHorizon(const float* Heights, int Width, int Height, const HorizonBakeParams& Params, HorizonMap& Out)
	{
		Out = HorizonMap();
		if (!Heights || Width < 2 || Height < 2 || !(Params.PixelM > 0.0) || Params.MaxDistancePx < 1) return false;
		Field F{ Heights, Width, Height, Params.bWrap };
		std::vector<double> Dist;
		SearchDistances(Params.MaxDistancePx, Dist);
		double DX[kHorizonDirections], DY[kHorizonDirections];
		for (int D = 0; D < kHorizonDirections; ++D)
			DetMath::SinCos(double(D) * (DetMath::kTwoPi / double(kHorizonDirections)), DY[D], DX[D]);

		Out.Width = Width;
		Out.Height = Height;
		const size_t Px = size_t(Width) * size_t(Height);
		Out.Rgba0.assign(Px * 4, 0);
		Out.Rgba1.assign(Px * 4, 0);
		for (int Y = 0; Y < Height; ++Y)
			for (int X = 0; X < Width; ++X)
			{
				const double H0 = F.At(X, Y);
				for (int D = 0; D < kHorizonDirections; ++D)
				{
					double Best = 0.0; // pente max (tan de l'élévation), horizon plat au minimum
					for (double T : Dist)
					{
						const double SX = double(X) + DX[D] * T, SY = double(Y) + DY[D] * T;
						if (!F.Inside(SX, SY)) break;
						const double Slope = (F.Bilinear(SX, SY) - H0) / (T * Params.PixelM);
						if (Slope > Best) Best = Slope;
					}
					const double SinE = Best / DetMath::Sqrt(1.0 + Best * Best);
					double Q = DetMath::Floor(SinE * 255.0 + 0.5);
					if (Q > 255.0) Q = 255.0;
					const size_t I = (size_t(Y) * size_t(Width) + size_t(X)) * 4 + size_t(D & 3);
					(D < 4 ? Out.Rgba0 : Out.Rgba1)[I] = uint8_t(Q);
				}
			}
		uint64_t H = HashU64(kFnvOffset, uint64_t(Width));
		H = HashU64(H, uint64_t(Height));
		H = HashBytes(H, Out.Rgba0.data(), Out.Rgba0.size());
		H = HashBytes(H, Out.Rgba1.data(), Out.Rgba1.size());
		Out.Hash = H;
		return true;
	}

	double HorizonSinAt(const HorizonMap& Map, int X, int Y, int Direction)
	{
		if (Map.Width <= 0 || Map.Height <= 0) return 0.0;
		X %= Map.Width; if (X < 0) X += Map.Width;
		Y %= Map.Height; if (Y < 0) Y += Map.Height;
		Direction %= kHorizonDirections; if (Direction < 0) Direction += kHorizonDirections;
		const size_t I = (size_t(Y) * size_t(Map.Width) + size_t(X)) * 4 + size_t(Direction & 3);
		return double((Direction < 4 ? Map.Rgba0 : Map.Rgba1)[I]) / 255.0;
	}

	double HorizonLitFraction(const HorizonMap& Map, int X, int Y, double SunAzimuthRad, double SunElevationRad,
		double PenumbraSin)
	{
		// Même calcul que MicroShadowLit (MicroShadow.ush).
		double A = SunAzimuthRad / (DetMath::kTwoPi / double(kHorizonDirections));
		A -= double(kHorizonDirections) * DetMath::Floor(A / double(kHorizonDirections));
		const double D0 = DetMath::Floor(A);
		const double T = A - D0;
		const int I0 = int(D0) % kHorizonDirections, I1 = (int(D0) + 1) % kHorizonDirections;
		const double Hs = HorizonSinAt(Map, X, Y, I0) * (1.0 - T) + HorizonSinAt(Map, X, Y, I1) * T;
		const double S = DetMath::Sin(SunElevationRad);
		if (!(PenumbraSin > 0.0)) return S > Hs ? 1.0 : 0.0;
		double U = (S - (Hs - PenumbraSin)) / (2.0 * PenumbraSin);
		U = U < 0.0 ? 0.0 : (U > 1.0 ? 1.0 : U);
		return U * U * (3.0 - 2.0 * U);
	}

	bool RayShadowed(const float* Heights, int Width, int Height, const HorizonBakeParams& Params, int X, int Y,
		double SunAzimuthRad, double SunElevationRad)
	{
		Field F{ Heights, Width, Height, Params.bWrap };
		double SA, CA, SE, CE;
		DetMath::SinCos(SunAzimuthRad, SA, CA);
		DetMath::SinCos(SunElevationRad, SE, CE);
		const double Tan = SE / CE;
		const double H0 = F.At(X, Y);
		for (double T = 0.25; T <= double(Params.MaxDistancePx); T += 0.25)
		{
			const double SX = double(X) + CA * T, SY = double(Y) + SA * T;
			if (!F.Inside(SX, SY)) break;
			if (F.Bilinear(SX, SY) > H0 + Tan * T * Params.PixelM) return true;
		}
		return false;
	}
}

PAN_FP_STRICT_END
