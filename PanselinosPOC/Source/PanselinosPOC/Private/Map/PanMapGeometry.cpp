// Pansélinos - Carte et globe (lot E0-19) : géométrie stricte des vignettes.
// Compilé en flottant strict (comme la géométrie d'E0-1) : les bits
// « possédés » sont les mêmes sur chaque PC, quel que soit le mode /fp.
#include "Map/PanMapCoverage.h"

#include "Cleanliness/PanCleanliness.h"
#include "../GroundPatch/PanFloatModel.h"

PAN_FP_STRICT_BEGIN

namespace Pan::Map
{
	bool ThumbTileFrame(MaskTileId Tile, MaskTileFrame& Out)
	{
		return Pan::Cleanliness::CleanlinessAuthority::ComputeTileFrame(Tile, Out);
	}

	Vec3d ThumbPixelCenter(const MaskTileFrame& Frame, double X, double Y)
	{
		const double Block = double(Frame.TexelsPerSide) / double(kThumbSide);
		const double U = (X + 0.5) * Block * Frame.TexelSizeM;
		const double V = (Y + 0.5) * Block * Frame.TexelSizeM;
		Vec3d P;
		P.X = Frame.Origin.X + U * Frame.East.X + V * Frame.North.X;
		P.Y = Frame.Origin.Y + U * Frame.East.Y + V * Frame.North.Y;
		P.Z = Frame.Origin.Z + U * Frame.East.Z + V * Frame.North.Z;
		return P;
	}

	void ComputeOwnedBits(const MaskTileFrame& Frame, uint8_t Out[kThumbOwnedBytes])
	{
		for (int I = 0; I < kThumbOwnedBytes; ++I) Out[I] = 0;
		for (int Y = 0; Y < kThumbSide; ++Y)
		{
			for (int X = 0; X < kThumbSide; ++X)
			{
				const Vec3d C = ThumbPixelCenter(Frame, double(X), double(Y));
				if (Pan::Cleanliness::CleanlinessAuthority::TileIdAt(C) == Frame.Tile)
				{
					const int I = Y * kThumbSide + X;
					Out[I >> 3] = uint8_t(Out[I >> 3] | (1u << (I & 7)));
				}
			}
		}
	}
}

PAN_FP_STRICT_END
