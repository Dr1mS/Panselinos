// Pansélinos - Carte et globe (lot E0-19) : passages d'outil pour les tests, flottant strict.
#include "map_scenario_support.h"

#include "PanFloatModel.h"

#include <cmath>

PAN_FP_STRICT_BEGIN

namespace MapTest
{
	Plane MakePlane(double LatDeg, double LonDeg)
	{
		Plane L;
		L.Origin = Pan::Contracts::FromLatLonHeight(LatDeg, LonDeg, 0.0);
		Pan::Contracts::LocalFrameAt(L.Origin, L.East, L.North, L.Up);
		return L;
	}

	Vec3d At(const Plane& L, double XM, double YM)
	{
		return Vec3d{ L.Origin.X + XM * L.East.X + YM * L.North.X,
			L.Origin.Y + XM * L.East.Y + YM * L.North.Y,
			L.Origin.Z + XM * L.East.Z + YM * L.North.Z };
	}

	int64_t Sweep(ICleanAuthority& Auth, const Plane& L, double AXM, double AYM, double BXM, double BYM, LengthMm WidthMm,
		uint32_t& Seq, int64_t& TimeMs)
	{
		const double DX = BXM - AXM;
		const double DY = BYM - AYM;
		const double Len = std::sqrt(DX * DX + DY * DY);
		const int N = int(Len / 3.5) + 1;
		int64_t Area = 0;
		Pan::Contracts::StrokeLimits Limits;
		Limits.MaxDustG = int64_t(1) << 40;
		Limits.MaxWidthMm = WidthMm;
		Limits.MaxHeadSpeedMmPerS = 2000;
		for (int K = 0; K < N; ++K)
		{
			const double T0 = double(K) / N;
			const double T1 = double(K + 1) / N;
			CleanStroke S;
			S.Id = Pan::Contracts::CommandId{ 1, ++Seq };
			S.Tool = Pan::Contracts::ToolId::PushBroom;
			S.From = At(L, AXM + DX * T0, AYM + DY * T0);
			S.To = At(L, AXM + DX * T1, AYM + DY * T1);
			S.Up = L.Up;
			S.WidthMm = WidthMm;
			S.DurationMs = uint32_t(Len / N * 1000.0 / 1.5) + 1;  // 1,5 m/s
			TimeMs += S.DurationMs;
			S.TimeMs = TimeMs;
			const Pan::Contracts::CleanResult R = Auth.ApplyStroke(S, Limits);
			Area += R.CleanedCm2;
		}
		return Area;
	}

	int64_t SweepRect(ICleanAuthority& Auth, const Plane& L, double X0M, double Y0M, double WM, double HM, LengthMm WidthMm,
		uint32_t& Seq, int64_t& TimeMs)
	{
		const double Step = double(WidthMm) / 1000.0 * 0.95;
		const double Half = double(WidthMm) / 2000.0;
		int64_t Area = 0;
		bool bForward = true;
		for (double Y = Y0M + Half; Y <= Y0M + HM - Half + 1e-9; Y += Step)
		{
			if (bForward) Area += Sweep(Auth, L, X0M, Y, X0M + WM, Y, WidthMm, Seq, TimeMs);
			else Area += Sweep(Auth, L, X0M + WM, Y, X0M, Y, WidthMm, Seq, TimeMs);
			bForward = !bForward;
		}
		return Area;
	}
}

PAN_FP_STRICT_END
