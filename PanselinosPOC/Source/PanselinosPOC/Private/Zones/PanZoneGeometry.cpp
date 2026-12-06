// Pansélinos - Coop à 8 joueurs sur 2 hôtes : géométrie en flottant strict.
#include "PanZoneGeometry.h"

#include "Cleanliness/PanCleanliness.h"

#include "../GroundPatch/PanFloatModel.h"

#include <algorithm>
#include <cmath>

PAN_FP_STRICT_BEGIN

namespace Pan::Zones::Geometry
{
	using Pan::Cleanliness::CleanlinessAuthority;

	namespace
	{
		Vec3d Cross(const Vec3d& A, const Vec3d& B)
		{
			return Vec3d{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X };
		}

		bool Normalize(Vec3d& V)
		{
			const double L = std::sqrt(V.X * V.X + V.Y * V.Y + V.Z * V.Z);
			if (!(L > 1.0e-12)) return false;
			V = Vec3d{ V.X / L, V.Y / L, V.Z / L };
			return true;
		}
	}

	void StrokeSampleTiles(const CleanStroke& Stroke, MaskTileId Out[6])
	{
		Out[0] = CleanlinessAuthority::TileIdAt(Stroke.From);
		Out[1] = CleanlinessAuthority::TileIdAt(Stroke.To);
		Vec3d Dir{ Stroke.To.X - Stroke.From.X, Stroke.To.Y - Stroke.From.Y, Stroke.To.Z - Stroke.From.Z };
		Vec3d Up = Stroke.Up;
		if (!Normalize(Up))
		{
			Up = Stroke.From;
			Normalize(Up);
		}
		Vec3d Side;
		if (Normalize(Dir))
		{
			Side = Cross(Dir, Up);
		}
		else
		{
			Vec3d East, North, U;
			Pan::Contracts::LocalFrameAt(Stroke.From, East, North, U);
			Side = East;
		}
		if (!Normalize(Side)) Side = Vec3d{ 0.0, 0.0, 0.0 };
		const double H = double(Stroke.WidthMm) / 2000.0;
		const Vec3d S{ Side.X * H, Side.Y * H, Side.Z * H };
		Out[2] = CleanlinessAuthority::TileIdAt(Vec3d{ Stroke.From.X + S.X, Stroke.From.Y + S.Y, Stroke.From.Z + S.Z });
		Out[3] = CleanlinessAuthority::TileIdAt(Vec3d{ Stroke.From.X - S.X, Stroke.From.Y - S.Y, Stroke.From.Z - S.Z });
		Out[4] = CleanlinessAuthority::TileIdAt(Vec3d{ Stroke.To.X + S.X, Stroke.To.Y + S.Y, Stroke.To.Z + S.Z });
		Out[5] = CleanlinessAuthority::TileIdAt(Vec3d{ Stroke.To.X - S.X, Stroke.To.Y - S.Y, Stroke.To.Z - S.Z });
	}

	Vec3d Offset(const Vec3d& Where, double EastM, double NorthM)
	{
		Vec3d East, North, Up;
		Pan::Contracts::LocalFrameAt(Where, East, North, Up);
		return Vec3d{
			Where.X + East.X * EastM + North.X * NorthM,
			Where.Y + East.Y * EastM + North.Y * NorthM,
			Where.Z + East.Z * EastM + North.Z * NorthM };
	}

	void TilesAround(const Vec3d& Where, double RadiusM, double StepM, std::vector<MaskTileId>& Out)
	{
		Out.clear();
		if (!(StepM > 0.0) || !(RadiusM >= 0.0)) return;
		Vec3d East, North, Up;
		Pan::Contracts::LocalFrameAt(Where, East, North, Up);
		const int N = int(std::ceil(RadiusM / StepM));
		for (int J = -N; J <= N; ++J)
		{
			for (int I = -N; I <= N; ++I)
			{
				const double E = double(I) * StepM;
				const double No = double(J) * StepM;
				if (E * E + No * No > RadiusM * RadiusM) continue;
				Out.push_back(CleanlinessAuthority::TileIdAt(Vec3d{
					Where.X + East.X * E + North.X * No,
					Where.Y + East.Y * E + North.Y * No,
					Where.Z + East.Z * E + North.Z * No }));
			}
		}
		std::sort(Out.begin(), Out.end());
		Out.erase(std::unique(Out.begin(), Out.end()), Out.end());
	}

	double DistanceM(const Vec3d& A, const Vec3d& B)
	{
		const double X = A.X - B.X, Y = A.Y - B.Y, Z = A.Z - B.Z;
		return std::sqrt(X * X + Y * Y + Z * Z);
	}
}

PAN_FP_STRICT_END
