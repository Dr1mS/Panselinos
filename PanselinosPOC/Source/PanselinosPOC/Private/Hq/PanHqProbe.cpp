// Pansélinos - QG évolutif (lot E0-18)
// Part propre d'une empreinte, mesurée sur le masque fin d'E0-1.
#include "Hq/PanHqProbe.h"

#include <cmath>

namespace Pan::Hq
{
	namespace
	{
		double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	}

	MaskFootprintProbe::MaskFootprintProbe(const IMaskTiles& InTiles, uint8_t InCleanTexel, double InStepM)
		: Tiles(InTiles), CleanTexel(InCleanTexel), StepM(InStepM > 0.01 ? InStepM : 0.01)
	{
	}

	Permil MaskFootprintProbe::CleanPermil(const Vec3d& Center, double RadiusM) const
	{
		if (!(RadiusM > 0.0)) return 0;
		std::vector<MaskTileId> Ids;
		Tiles.TilesNear(Center, RadiusM, Ids);
		std::vector<MaskTileFrame> Frames;
		Frames.reserve(Ids.size());
		for (MaskTileId Id : Ids)
		{
			MaskTileFrame F;
			if (Tiles.GetTileFrame(Id, F) && F.TexelSizeM > 0.0 && F.TexelsPerSide > 0) Frames.push_back(F);
		}

		Vec3d East, North, Up;
		LocalFrameAt(Center, East, North, Up);
		const int K = static_cast<int>(std::floor(RadiusM / StepM));
		const double R2 = RadiusM * RadiusM;
		int64_t Inside = 0;
		int64_t Clean = 0;
		for (int J = -K; J <= K; ++J)
		{
			for (int I = -K; I <= K; ++I)
			{
				const double E = I * StepM;
				const double N = J * StepM;
				if (E * E + N * N > R2) continue;
				++Inside;
				const Vec3d P{ Center.X + E * East.X + N * North.X, Center.Y + E * East.Y + N * North.Y, Center.Z + E * East.Z + N * North.Z };
				for (const MaskTileFrame& F : Frames)
				{
					const Vec3d D{ P.X - F.Origin.X, P.Y - F.Origin.Y, P.Z - F.Origin.Z };
					const double U = Dot(D, F.East) / F.TexelSizeM;
					const double V = Dot(D, F.North) / F.TexelSizeM;
					const double Side = static_cast<double>(F.TexelsPerSide);
					if (!(U >= 0.0 && V >= 0.0 && U < Side && V < Side)) continue;
					uint8_t Texel = 0;
					if (Tiles.CopyTexels(F.Tile, static_cast<uint32_t>(U), static_cast<uint32_t>(V), 1, 1, &Texel) && Texel >= CleanTexel) ++Clean;
					break;  // la première tuile qui couvre le point fait foi
				}
			}
		}
		if (Inside == 0) return 0;
		return static_cast<Permil>((Clean * 1000) / Inside);
	}
}
