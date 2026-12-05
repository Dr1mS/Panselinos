// Pansélinos - Propreté (lot E0-1) : générateur de scénarios, flottant strict.
#include "scenario.h"

#include "../../PanselinosPOC/Source/PanselinosPOC/Private/GroundPatch/PanFloatModel.h"

PAN_FP_STRICT_BEGIN

namespace PanTest
{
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

	Vec3d AtMm(const LocalPlane& L, int64_t XMm, int64_t YMm)
	{
		return At(L, double(XMm) / 1000.0, double(YMm) / 1000.0);
	}

	double Dist(const Vec3d& A, const Vec3d& B)
	{
		return Pan::Contracts::DistanceM(A, B);
	}

	int64_t RandRange(PanGround::PanRng& Rng, int64_t Lo, int64_t Hi)
	{
		const uint64_t Span = uint64_t(Hi - Lo) + 1;
		return Lo + int64_t(Rng.Next() % Span);
	}

	double RandomStroke(PanGround::PanRng& Rng, const LocalPlane& L, double CXM, double CYM, int64_t LenMm, LengthMm WidthMm, CleanStroke& Out)
	{
		const double Angle = Rng.Uniform01() * PanGround::DetMath::kTwoPi;
		double S = 0.0, C = 0.0;
		PanGround::DetMath::SinCos(Angle, S, C);
		const double Half = double(LenMm) / 2000.0;
		Out.From = At(L, CXM - C * Half, CYM - S * Half);
		Out.To = At(L, CXM + C * Half, CYM + S * Half);
		Out.Up = L.Up;
		Out.WidthMm = WidthMm;
		return Dist(Out.From, Out.To) * 100.0 * double(WidthMm) / 10.0;
	}

	void StrokeMm(const LocalPlane& L, int64_t AXMm, int64_t AYMm, int64_t BXMm, int64_t BYMm, LengthMm WidthMm, CleanStroke& Out)
	{
		Out.From = AtMm(L, AXMm, AYMm);
		Out.To = AtMm(L, BXMm, BYMm);
		Out.Up = L.Up;
		Out.WidthMm = WidthMm;
	}
}

PAN_FP_STRICT_END
