// Pansélinos - Coop du gameplay (lot E0-10) : géométrie de l'hôte en flottant strict.
#include "PanCoopGeometry.h"

#include "../GroundPatch/PanFloatModel.h"

#include <cmath>

PAN_FP_STRICT_BEGIN

namespace Pan::Coop::Geometry
{
	namespace
	{
		Vec3d Mid(const Vec3d& A, const Vec3d& B)
		{
			return Vec3d{ 0.5 * (A.X + B.X), 0.5 * (A.Y + B.Y), 0.5 * (A.Z + B.Z) };
		}
	}

	Vec3d TileCenter(const MaskTileFrame& Frame)
	{
		const double Half = 0.5 * double(Frame.TexelsPerSide) * Frame.TexelSizeM;
		return Vec3d{
			Frame.Origin.X + (Frame.East.X + Frame.North.X) * Half,
			Frame.Origin.Y + (Frame.East.Y + Frame.North.Y) * Half,
			Frame.Origin.Z + (Frame.East.Z + Frame.North.Z) * Half };
	}

	double TileHalfDiagonalM(const MaskTileFrame& Frame)
	{
		return 0.5 * double(Frame.TexelsPerSide) * Frame.TexelSizeM * std::sqrt(2.0);
	}

	bool WithinReach(const Vec3d& Feet, const CleanStroke& Stroke, double ReachM)
	{
		const double A = Pan::Contracts::DistanceM(Feet, Stroke.From);
		const double B = Pan::Contracts::DistanceM(Feet, Stroke.To);
		return A <= ReachM && B <= ReachM;
	}

	bool WithinDistance(const Vec3d& Feet, const Vec3d& Point, double ReachM)
	{
		return Pan::Contracts::DistanceM(Feet, Point) <= ReachM;
	}

	bool StrokeMayTouch(const CleanStroke& Stroke, const Vec3d& Center, double HalfDiagM, double MarginM)
	{
		const double Length = Pan::Contracts::DistanceM(Stroke.From, Stroke.To);
		const double HalfWidth = double(Stroke.WidthMm) / 2000.0;
		const double Reach = 0.5 * Length + HalfWidth + HalfDiagM + MarginM;
		// Les tuiles sont posées sur la sphère de référence, le sol peut être
		// des kilomètres plus bas (Apollo 11 : -1 900 m) : on ramène le milieu du
		// passage sur la sphère du centre de la tuile, comme E0-1.
		const Vec3d M = Mid(Stroke.From, Stroke.To);
		const double LenM = std::sqrt(M.X * M.X + M.Y * M.Y + M.Z * M.Z);
		const double LenC = std::sqrt(Center.X * Center.X + Center.Y * Center.Y + Center.Z * Center.Z);
		if (!(LenM > 0.0)) return false;
		const double K = LenC / LenM;
		return Pan::Contracts::DistanceM(Vec3d{ M.X * K, M.Y * K, M.Z * K }, Center) <= Reach;
	}
}

PAN_FP_STRICT_END
