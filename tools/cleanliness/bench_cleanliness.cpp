// Pansélinos - banc du lot E0-1 (propreté)
// Critères du découpage :
// - moins de 0,5 ms de CPU par trame pour 8 joueurs qui nettoient à l'aspirateur ;
// - au plus 64 tuiles en mémoire (40 Mo) pour 4 joueurs dispersés.
// Sortie : mesures, puis « OK » ou la liste des critères manqués (code 1).
#include "Cleanliness/PanCleanliness.h"
#include "scenario.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::Cleanliness;
using Clock = std::chrono::steady_clock;

namespace
{
	int GFailures = 0;

	void Require(bool bOk, const char* What)
	{
		if (!bOk)
		{
			++GFailures;
			std::printf("CRITERE MANQUE : %s\n", What);
		}
	}

	/** Critère de temps : bloquant en local, seulement signalé sur une machine de CI
	 *  (variable d'environnement CI), dont la vitesse n'est pas maîtrisée. */
	void RequireTime(bool bOk, const char* What)
	{
		if (bOk) return;
		if (std::getenv("CI") != nullptr)
		{
			std::printf("CRITERE DE TEMPS MANQUE (non bloquant en CI) : %s\n", What);
			return;
		}
		Require(bOk, What);
	}

	double Ms(Clock::duration D) { return std::chrono::duration<double, std::milli>(D).count(); }

	double Percentile(std::vector<double> V, double P)
	{
		if (V.empty()) return 0.0;
		std::sort(V.begin(), V.end());
		const size_t I = std::min(V.size() - 1, static_cast<size_t>(P * double(V.size())));
		return V[I];
	}

	double Mean(const std::vector<double>& V)
	{
		double S = 0.0;
		for (const double X : V) S += X;
		return V.empty() ? 0.0 : S / double(V.size());
	}

	StrokeLimits VacuumLimits()
	{
		StrokeLimits L;
		L.MaxDustG = int64_t(1) << 40;
		L.MaxWidthMm = 1000;
		L.MaxHeadSpeedMmPerS = 800;
		return L;
	}

	/** Un joueur à l'aspirateur : la tête avance en ligne droite, ou en
	 *  allers-retours (bandes de BandM mètres, espacées d'un mètre). */
	struct Walker
	{
		double X = 0.0;
		double Y = 0.0;
		double DirX = 1.0;
		double DirY = 0.0;
		double BandM = 0.0;   // 0 : ligne droite
		double Along = 0.0;
		int Lane = 0;
		uint32_t Seq = 0;
		PlayerId Player = 0;

		void Step(double DistM, double& OutX, double& OutY)
		{
			if (BandM <= 0.0)
			{
				X += DirX * DistM;
				Y += DirY * DistM;
			}
			else
			{
				Along += DistM;
				if (Along >= BandM)
				{
					Along = 0.0;
					++Lane;
					Y += 1.0;  // bande suivante (la tête fait 1 m)
				}
				else
				{
					X += (Lane % 2 == 0 ? 1.0 : -1.0) * DistM;
				}
			}
			OutX = X;
			OutY = Y;
		}
	};

	void BenchFrameCost()
	{
		CleanlinessAuthority A;
		const PanTest::LocalPlane L = PanTest::MakePlane(0.67408, 23.47297, -1900.0);
		const int NumPlayers = 8;
		const double Hz = 60.0;
		const double HeadSpeed = 0.8;  // m/s, aspirateur dorsal (GDD §3.4.1)
		std::vector<Walker> W(static_cast<size_t>(NumPlayers));
		for (int I = 0; I < NumPlayers; ++I)
		{
			// Huit joueurs en cercle autour de la Base Tranquillité, chacun vers l'extérieur.
			const double Angle = 6.283185307179586 * double(I) / double(NumPlayers);
			double S = 0.0, C = 0.0;
			PanGround::DetMath::SinCos(Angle, S, C);
			W[size_t(I)].X = 25.0 * C;
			W[size_t(I)].Y = 25.0 * S;
			W[size_t(I)].DirX = C;
			W[size_t(I)].DirY = S;
			W[size_t(I)].Player = PlayerId(I + 1);
		}
		std::vector<Vec3d> Focus(static_cast<size_t>(NumPlayers));
		std::vector<double> FrameMs;
		std::vector<double> ResidencyMs;
		const int Frames = int(60.0 * Hz);
		int64_t Area = 0;
		for (int F = 0; F < Frames; ++F)
		{
			for (int I = 0; I < NumPlayers; ++I) Focus[size_t(I)] = PanTest::At(L, W[size_t(I)].X, W[size_t(I)].Y);
			const Clock::time_point R0 = Clock::now();
			A.UpdateResidency(Focus);
			ResidencyMs.push_back(Ms(Clock::now() - R0));

			std::vector<CleanStroke> Strokes(static_cast<size_t>(NumPlayers));
			for (int I = 0; I < NumPlayers; ++I)
			{
				Walker& P = W[size_t(I)];
				const double X0 = P.X, Y0 = P.Y;
				double X1 = 0.0, Y1 = 0.0;
				P.Step(HeadSpeed / Hz, X1, Y1);
				CleanStroke& S = Strokes[size_t(I)];
				S.From = PanTest::At(L, X0, Y0);
				S.To = PanTest::At(L, X1, Y1);
				S.Up = L.Up;
				S.WidthMm = 1000;
				S.Tool = ToolId::BackpackVacuum;
				S.DurationMs = 17;
				S.Id.Player = P.Player;
				S.Id.Seq = ++P.Seq;
				S.TimeMs = int64_t(F) * 16;
			}
			const Clock::time_point T0 = Clock::now();
			for (const CleanStroke& S : Strokes)
			{
				const CleanResult R = A.ApplyStroke(S, VacuumLimits());
				Area += R.CleanedCm2;
			}
			FrameMs.push_back(Ms(Clock::now() - T0));
		}
		const double Want = double(NumPlayers) * 60.0 * HeadSpeed * 1.0 * 1e4;
		std::printf("trame, 8 aspirateurs à 60 Hz pendant 60 s : moyenne %.3f ms, p99 %.3f ms, max %.3f ms (%.1f m² nettoyés, %.1f attendus)\n",
			Mean(FrameMs), Percentile(FrameMs, 0.99), Percentile(FrameMs, 1.0), double(Area) / 1e4, Want / 1e4);
		std::printf("résidence par trame : moyenne %.3f ms, p99 %.3f ms, max %.3f ms (balayage quand un joueur a fait 8 m)\n",
			Mean(ResidencyMs), Percentile(ResidencyMs, 0.99), Percentile(ResidencyMs, 1.0));
		const MaskMemoryStats S = A.GetMemoryStats();
		std::printf("mémoire après 60 s : %zu tuiles chargées, %zu brutes (%.1f Mo), %zu compressées (%.2f Mo)\n",
			S.LoadedTiles, S.RawTiles, double(S.RawBytes) / 1048576.0, S.PackedTiles, double(S.PackedBytes) / 1048576.0);
		RequireTime(Mean(FrameMs) < 0.5, "moins de 0,5 ms par trame en moyenne pour 8 aspirateurs");
		RequireTime(Percentile(FrameMs, 0.99) < 0.5, "moins de 0,5 ms par trame au 99e centile pour 8 aspirateurs");
		Require(double(Area) > 0.97 * Want && double(Area) < 1.03 * Want, "aire nettoyée par les 8 aspirateurs à ±3 %");
	}

	void BenchMemory(const char* Name, double BandM)
	{
		CleanlinessAuthority A;
		const PanTest::LocalPlane L = PanTest::MakePlane(0.67408, 23.47297, -1900.0);
		const int NumPlayers = 4;
		const double Hz = 20.0;
		const double HeadSpeed = 0.8;
		std::vector<Walker> W(static_cast<size_t>(NumPlayers));
		for (int I = 0; I < NumPlayers; ++I)
		{
			// Joueurs dispersés : 1 km entre eux.
			W[size_t(I)].X = 1000.0 * double(I);
			W[size_t(I)].Y = -500.0 * double(I % 2);
			W[size_t(I)].BandM = BandM;
			W[size_t(I)].Player = PlayerId(I + 1);
		}
		size_t MaxRawTiles = 0, MaxRawBytes = 0, MaxTotalBytes = 0, MaxLoaded = 0;
		std::vector<Vec3d> Focus(static_cast<size_t>(NumPlayers));
		const int Seconds = 15 * 60;
		double MaxResidencyMs = 0.0;
		for (int Sec = 0; Sec < Seconds; ++Sec)
		{
			for (int I = 0; I < NumPlayers; ++I) Focus[size_t(I)] = PanTest::At(L, W[size_t(I)].X, W[size_t(I)].Y);
			const Clock::time_point R0 = Clock::now();
			A.UpdateResidency(Focus);
			MaxResidencyMs = std::max(MaxResidencyMs, Ms(Clock::now() - R0));
			for (int K = 0; K < int(Hz); ++K)
			{
				for (int I = 0; I < NumPlayers; ++I)
				{
					Walker& P = W[size_t(I)];
					const double X0 = P.X, Y0 = P.Y;
					double X1 = 0.0, Y1 = 0.0;
					P.Step(HeadSpeed / Hz, X1, Y1);
					CleanStroke S;
					S.From = PanTest::At(L, X0, Y0);
					S.To = PanTest::At(L, X1, Y1);
					S.Up = L.Up;
					S.WidthMm = 1000;
					S.Tool = ToolId::BackpackVacuum;
					S.DurationMs = 50;
					S.Id.Player = P.Player;
					S.Id.Seq = ++P.Seq;
					A.ApplyStroke(S, VacuumLimits());
				}
			}
			const MaskMemoryStats S = A.GetMemoryStats();
			MaxRawTiles = std::max(MaxRawTiles, S.RawTiles);
			MaxRawBytes = std::max(MaxRawBytes, S.RawBytes);
			MaxTotalBytes = std::max(MaxTotalBytes, S.RawBytes + S.PackedBytes + S.DormantBytes);
			MaxLoaded = std::max(MaxLoaded, S.LoadedTiles);
		}
		const MaskMemoryStats S = A.GetMemoryStats();
		std::printf("mémoire, 4 joueurs dispersés, %s, 15 min : au plus %zu tuiles brutes (%.1f Mo), %.1f Mo en tout avec les tuiles compressées et au repos ; %zu tuiles chargées au plus ; %.1f m² nettoyés ; %zu tuiles au repos (%.2f Mo) ; résidence max %.2f ms\n",
			Name, MaxRawTiles, double(MaxRawBytes) / 1048576.0, double(MaxTotalBytes) / 1048576.0, MaxLoaded,
			double(A.TeamCleanedCm2()) / 1e4, S.DormantTiles, double(S.DormantBytes) / 1048576.0, MaxResidencyMs);
		Require(MaxRawTiles <= 64, "au plus 64 tuiles brutes pour 4 joueurs dispersés");
		Require(MaxTotalBytes <= size_t(40) * 1024 * 1024, "au plus 40 Mo de masque pour 4 joueurs dispersés");
	}
}

int main()
{
	BenchFrameCost();
	BenchMemory("en ligne droite", 0.0);
	BenchMemory("en allers-retours de 30 m", 30.0);
	if (GFailures != 0)
	{
		std::printf("%d critère(s) manqué(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
