// Pansélinos - banc GroundPatch
// Échantillonneur de hauteur synthétique, déterministe, qui imite SLDEM2015 :
// grille lat/lon au pas de ~59 m, interpolation bicubique, relief mare doux
// (ondulations de quelques km, ~-1 900 m sous la sphère de référence) et deux
// grands cratères près du site Apollo 11 pour avoir des pentes.
// N'utilise que PanDetMath : identique sur toutes les machines.
#pragma once

#include "GroundPatch/PanDetMath.h"

#include <vector>

namespace PanBench
{
	using namespace PanGround;

	struct SyntheticSampler
	{
		double RadiusM = 1737400.0;
		double PixelDeg = 59.0 / (1737400.0 * DetMath::kDegToRad); // ~0,001946°

		double Smooth(double LatDeg, double LonDeg) const
		{
			double V[3];
			DetMath::LatLonToUnit(LatDeg, LonDeg, V);
			const double X = V[0] * RadiusM, Y = V[1] * RadiusM, Z = V[2] * RadiusM;
			double H = -1900.0;
			H += 40.0 * DetMath::Sin(X / 2200.0) * DetMath::Cos(Y / 3100.0);
			H += 25.0 * DetMath::Sin(Z / 1700.0 + 0.3 * X / 1000.0);
			H += 12.0 * DetMath::Cos((Y + Z) / 900.0);
			// Deux cratères résolus par la donnée (D = 900 m et 2,4 km).
			H += Bowl(V, 0.70, 23.49, 450.0, 90.0);
			H += Bowl(V, 0.62, 23.43, 1200.0, 220.0);
			return H;
		}

		double Bowl(const double V[3], double CLat, double CLon, double RadiusCraterM, double DepthM) const
		{
			double C[3];
			DetMath::LatLonToUnit(CLat, CLon, C);
			const double DX = V[0] - C[0], DY = V[1] - C[1], DZ = V[2] - C[2];
			const double Dist = DetMath::Sqrt(DX * DX + DY * DY + DZ * DZ) * RadiusM;
			const double R = Dist / RadiusCraterM;
			if (R < 1.0) return -DepthM * (1.0 - R * R) + 0.06 * DepthM * R * R;
			if (R < 2.0) return 0.06 * DepthM * (1.0 / (R * R * R) - 0.125) / 0.875;
			return 0.0;
		}

		double Node(int64_t A, int64_t B) const
		{
			// Petit bruit par pixel, comme le bruit de mesure d'un MNT.
			const uint64_t Hh = PanMix64(uint64_t(A) * 0x9E3779B97F4A7C15ull ^ uint64_t(B) * 0xC2B2AE3D27D4EB4Full);
			const double Jitter = (double(Hh >> 11) * (1.0 / 9007199254740992.0) - 0.5) * 1.5;
			return Smooth(double(A) * PixelDeg, double(B) * PixelDeg) + Jitter;
		}

		// Raster en mémoire (comme une tuile SLDEM chargée) sur une fenêtre lat/lon ;
		// hors fenêtre, calcul direct (plus lent, même résultat).
		std::vector<double> Raster;
		int64_t RA0 = 0, RB0 = 0, RNA = 0, RNB = 0;

		void BuildWindow(double LatDeg, double LonDeg, double HalfSizeDeg)
		{
			RA0 = int64_t(DetMath::Floor((LatDeg - HalfSizeDeg) / PixelDeg));
			RB0 = int64_t(DetMath::Floor((LonDeg - HalfSizeDeg) / PixelDeg));
			RNA = int64_t(2.0 * HalfSizeDeg / PixelDeg) + 3;
			RNB = RNA;
			Raster.resize(size_t(RNA * RNB));
			for (int64_t A = 0; A < RNA; ++A)
				for (int64_t B = 0; B < RNB; ++B)
					Raster[size_t(A * RNB + B)] = Node(RA0 + A, RB0 + B);
		}

		double Fetch(int64_t A, int64_t B) const
		{
			const int64_t LA = A - RA0, LB = B - RB0;
			if (LA >= 0 && LB >= 0 && LA < RNA && LB < RNB) return Raster[size_t(LA * RNB + LB)];
			return Node(A, B);
		}

		// Interpolation bicubique (Catmull-Rom) du raster : c'est ce que devrait faire
		// l'échantillonneur réel. Une interpolation bilinéaire laisse des facettes de
		// 59 m bien visibles en lumière rasante.
		static void Weights(double T, double W[4])
		{
			const double T2 = T * T, T3 = T2 * T;
			W[0] = 0.5 * (-T3 + 2.0 * T2 - T);
			W[1] = 0.5 * (3.0 * T3 - 5.0 * T2 + 2.0);
			W[2] = 0.5 * (-3.0 * T3 + 4.0 * T2 + T);
			W[3] = 0.5 * (T3 - T2);
		}

		double operator()(double LatDeg, double LonDeg) const
		{
			const double FA = LatDeg / PixelDeg, FB = LonDeg / PixelDeg;
			const double A0 = DetMath::Floor(FA), B0 = DetMath::Floor(FB);
			double WA[4], WB[4];
			Weights(FA - A0, WA);
			Weights(FB - B0, WB);
			const int64_t IA = int64_t(A0), IB = int64_t(B0);
			double Sum = 0.0;
			for (int K = 0; K < 4; ++K)
			{
				double Row = 0.0;
				for (int L = 0; L < 4; ++L) Row += WB[L] * Fetch(IA - 1 + K, IB - 1 + L);
				Sum += WA[K] * Row;
			}
			return Sum;
		}
	};
}
