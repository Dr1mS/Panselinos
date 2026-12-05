// Pansélinos - PROVISOIRE (fil POC) : voir PanProvisionalCleaning.h.
#include "Cleaning/PanProvisionalCleaning.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace Pan::Provisional
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr double kDeg = 180.0 / kPi;
		// Aire d'une cellule de propreté de niveau 11 (~1,5 km², GDD §2.4), en cm² : provisoire,
		// l'aire exacte de chaque cellule viendra de la cube-sphère (E0-1).
		constexpr AreaCm2 kCellAreaCm2 = AreaCm2(1500000) * kCm2PerM2;

		double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		Vec3d Sub(const Vec3d& A, const Vec3d& B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
		Vec3d Add(const Vec3d& A, const Vec3d& B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		Vec3d Mul(const Vec3d& A, double K) { return { A.X * K, A.Y * K, A.Z * K }; }
		bool Finite(const Vec3d& A) { return std::isfinite(A.X) && std::isfinite(A.Y) && std::isfinite(A.Z); }

		double LatStepDeg() { return kTileSizeM / kMoonRadiusM * kDeg; }
		double LonStepDeg(int32_t Row)
		{
			const double LatCenter = (Row + 0.5) * LatStepDeg();
			return kTileSizeM / (kMoonRadiusM * std::max(0.01, std::cos(LatCenter / kDeg))) * kDeg;
		}
		MaskTileId MakeTile(int32_t Row, int32_t Col) { return (uint64_t(uint32_t(Row)) << 32) | uint64_t(uint32_t(Col)); }
		void SplitTile(MaskTileId Tile, int32_t& Row, int32_t& Col) { Row = int32_t(uint32_t(Tile >> 32)); Col = int32_t(uint32_t(Tile)); }
	}

	MaskTileId FCleaning::TileAt(const Vec3d& Where)
	{
		double Lat, Lon, H;
		ToLatLonHeight(Where, Lat, Lon, H);
		const int32_t Row = int32_t(std::floor(Lat / LatStepDeg()));
		const int32_t Col = int32_t(std::floor(Lon / LonStepDeg(Row)));
		return MakeTile(Row, Col);
	}

	MaskTileFrame FCleaning::FrameOf(MaskTileId Tile)
	{
		int32_t Row, Col;
		SplitTile(Tile, Row, Col);
		const double LatC = (Row + 0.5) * LatStepDeg();
		const double LonC = (Col + 0.5) * LonStepDeg(Row);
		MaskTileFrame F;
		F.Tile = Tile;
		const Vec3d Center = FromLatLonHeight(LatC, LonC, 0.0);
		LocalFrameAt(Center, F.East, F.North, F.Up);
		F.Origin = Sub(Center, Add(Mul(F.East, kTileSizeM * 0.5), Mul(F.North, kTileSizeM * 0.5)));
		F.TexelSizeM = kTexelSizeM;
		F.TexelsPerSide = kTexelsPerSide;
		return F;
	}

	FCleaning::FTile& FCleaning::GetOrCreate(MaskTileId Tile)
	{
		std::unique_ptr<FTile>& Slot = Tiles[Tile];
		if (!Slot)
		{
			Slot = std::make_unique<FTile>();
			Slot->Frame = FrameOf(Tile);
			Slot->Texels.assign(size_t(kTexelsPerSide) * kTexelsPerSide, 0);
		}
		return *Slot;
	}

	CleanResult FCleaning::ApplyStroke(const CleanStroke& Stroke, const StrokeLimits& Limits)
	{
		CleanResult R;
		R.Stroke = Stroke.Id;
		uint32_t& Last = LastSeqByPlayer[Stroke.Id.Player];
		if (!Stroke.Id.IsValid() || Stroke.Id.Seq <= Last)
		{
			R.Refusal = CleanRefusal::Duplicate;
			return R;
		}
		const double LengthM = DistanceM(Stroke.From, Stroke.To);
		if (!Finite(Stroke.From) || !Finite(Stroke.To) || Stroke.DurationMs == 0 || Stroke.WidthMm <= 0 || LengthM > 5.0)
		{
			R.Refusal = CleanRefusal::Malformed;
			return R;
		}
		if (Stroke.Tool == ToolId::None)
		{
			R.Refusal = CleanRefusal::UnknownTool;
			return R;
		}
		if (Stroke.WidthMm > Limits.MaxWidthMm)
		{
			R.Refusal = CleanRefusal::TooWide;
			return R;
		}
		// Tolérance de 10 % sur la vitesse de tête (gigue de l'échantillonnage du geste).
		if (LengthM * 1000.0 * 1000.0 / Stroke.DurationMs > Limits.MaxHeadSpeedMmPerS * 1.1)
		{
			R.Refusal = CleanRefusal::TooFast;
			return R;
		}
		if (Limits.MaxDustG <= 0)
		{
			R.Refusal = CleanRefusal::ReserveFull;
			return R;
		}
		Last = Stroke.Id.Seq;

		// Tuiles touchées : celles des extrémités et des coins du rectangle du passage.
		const double HalfW = Stroke.WidthMm / 2000.0;
		std::vector<MaskTileId> Touched;
		{
			Vec3d E, N, U;
			LocalFrameAt(Stroke.From, E, N, U);
			for (const Vec3d& P : { Stroke.From, Stroke.To })
			{
				for (int Dx = -1; Dx <= 1; Dx += 2)
				{
					for (int Dy = -1; Dy <= 1; Dy += 2)
					{
						const MaskTileId T = TileAt(Add(P, Add(Mul(E, Dx * HalfW), Mul(N, Dy * HalfW))));
						if (std::find(Touched.begin(), Touched.end(), T) == Touched.end())
						{
							Touched.push_back(T);
						}
					}
				}
			}
			std::sort(Touched.begin(), Touched.end()); // ordre déterministe
		}

		int64_t NewTexels = 0;
		const int64_t MaxTexels = Limits.MaxDustG * kCm2PerM2 / kProvisionalDustGPerM2 / 16; // 16 cm² par texel
		for (MaskTileId T : Touched)
		{
			FTile& Tile = GetOrCreate(T);
			const MaskTileFrame& F = Tile.Frame;
			const double Ax = Dot(Sub(Stroke.From, F.Origin), F.East) / kTexelSizeM;
			const double Ay = Dot(Sub(Stroke.From, F.Origin), F.North) / kTexelSizeM;
			const double Bx = Dot(Sub(Stroke.To, F.Origin), F.East) / kTexelSizeM;
			const double By = Dot(Sub(Stroke.To, F.Origin), F.North) / kTexelSizeM;
			const double Rad = HalfW / kTexelSizeM;
			const int32_t X0 = std::max(0, int32_t(std::floor(std::min(Ax, Bx) - Rad)));
			const int32_t X1 = std::min(int32_t(kTexelsPerSide) - 1, int32_t(std::ceil(std::max(Ax, Bx) + Rad)));
			const int32_t Y0 = std::max(0, int32_t(std::floor(std::min(Ay, By) - Rad)));
			const int32_t Y1 = std::min(int32_t(kTexelsPerSide) - 1, int32_t(std::ceil(std::max(Ay, By) + Rad)));
			const double Dx = Bx - Ax, Dy = By - Ay;
			const double Len2 = Dx * Dx + Dy * Dy;
			bool bChanged = false;
			for (int32_t Y = Y0; Y <= Y1 && NewTexels < MaxTexels; ++Y)
			{
				for (int32_t X = X0; X <= X1; ++X)
				{
					const double Px = X + 0.5 - Ax, Py = Y + 0.5 - Ay;
					const double K = Len2 > 0.0 ? std::clamp((Px * Dx + Py * Dy) / Len2, 0.0, 1.0) : 0.0;
					const double Qx = Px - K * Dx, Qy = Py - K * Dy;
					if (Qx * Qx + Qy * Qy > Rad * Rad)
					{
						continue;
					}
					uint8_t& V = Tile.Texels[size_t(Y) * kTexelsPerSide + size_t(X)];
					if (V == 0)
					{
						V = 255;
						bChanged = true;
						if (++NewTexels >= MaxTexels)
						{
							R.Flags |= CleanFlag_ClippedByReserve;
							break;
						}
					}
				}
			}
			if (bChanged)
			{
				++Tile.Revision;
			}
		}

		R.CleanedCm2 = NewTexels * 16;
		R.DustG = std::min<MassG>(Limits.MaxDustG, R.CleanedCm2 * kProvisionalDustGPerM2 / kCm2PerM2);
		if (NewTexels == 0)
		{
			R.Flags |= CleanFlag_AlreadyClean;
		}
		const CellId Cell = CellIdAt(Stroke.To);
		R.NumTouchedCells = 1;
		R.TouchedCells[0] = Cell;
		CleanedByCell[Cell] += R.CleanedCm2;
		return R;
	}

	uint8_t FCleaning::CellCleanliness(CellId Cell) const
	{
		const auto It = CleanedByCell.find(Cell);
		return It == CleanedByCell.end() ? 0 : uint8_t(std::min<AreaCm2>(255, It->second * 255 / kCellAreaCm2));
	}

	bool FCleaning::GetCellView(CellId Cell, CellView& Out) const
	{
		Out.Cell = Cell;
		const auto It = CleanedByCell.find(Cell);
		Out.CleanedCm2 = It == CleanedByCell.end() ? 0 : It->second;
		Out.TotalCm2 = kCellAreaCm2;
		Out.Cleanliness = CellCleanliness(Cell);
		return true;
	}

	uint64_t FCleaning::StateHash() const
	{
		uint64_t H = kFnvOffset;
		for (const auto& [Id, Tile] : Tiles) // std::map : ordre des identifiants
		{
			H = HashU64(H, Id);
			H = HashBytes(Tile->Texels.data(), Tile->Texels.size(), H);
		}
		return H;
	}

	void FCleaning::TilesNear(const Vec3d& Where, double RadiusM, std::vector<MaskTileId>& Out) const
	{
		Out.clear();
		// Distance horizontale : le point est ramené sur la sphère de référence, comme les tuiles.
		const double Len = std::sqrt(Dot(Where, Where));
		const Vec3d OnSphere = Len > 0.0 ? Mul(Where, kMoonRadiusM / Len) : Where;
		for (const auto& [Id, Tile] : Tiles)
		{
			const Vec3d C = Add(Tile->Frame.Origin, Add(Mul(Tile->Frame.East, kTileSizeM * 0.5), Mul(Tile->Frame.North, kTileSizeM * 0.5)));
			if (DistanceM(C, OnSphere) <= RadiusM + kTileSizeM)
			{
				Out.push_back(Id);
			}
		}
	}

	bool FCleaning::GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const
	{
		const auto It = Tiles.find(Tile);
		if (It == Tiles.end())
		{
			return false;
		}
		Out = It->second->Frame;
		return true;
	}

	uint32_t FCleaning::TileRevision(MaskTileId Tile) const
	{
		const auto It = Tiles.find(Tile);
		return It == Tiles.end() ? 0 : It->second->Revision;
	}

	bool FCleaning::CopyTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint8_t* Out) const
	{
		const auto It = Tiles.find(Tile);
		if (It == Tiles.end() || X0 + W > kTexelsPerSide || Y0 + H > kTexelsPerSide)
		{
			return false;
		}
		for (uint32_t Y = 0; Y < H; ++Y)
		{
			std::memcpy(Out + size_t(Y) * W, It->second->Texels.data() + size_t(Y0 + Y) * kTexelsPerSide + X0, W);
		}
		return true;
	}

	bool FCleaning::ExportTile(MaskTileId Tile, std::vector<uint8_t>& Out) const
	{
		const auto It = Tiles.find(Tile);
		if (It == Tiles.end())
		{
			return false;
		}
		Out.resize(8 + It->second->Texels.size());
		std::memcpy(Out.data(), &Tile, 8);
		std::memcpy(Out.data() + 8, It->second->Texels.data(), It->second->Texels.size());
		return true;
	}

	bool FCleaning::ImportTile(const std::vector<uint8_t>& Data)
	{
		if (Data.size() != 8 + size_t(kTexelsPerSide) * kTexelsPerSide)
		{
			return false;
		}
		MaskTileId Tile;
		std::memcpy(&Tile, Data.data(), 8);
		FTile& T = GetOrCreate(Tile);
		std::memcpy(T.Texels.data(), Data.data() + 8, T.Texels.size());
		++T.Revision;
		return true;
	}

	uint8_t FCleaning::MaskAt(const Vec3d& Where) const
	{
		const auto It = Tiles.find(TileAt(Where));
		if (It == Tiles.end())
		{
			return 0;
		}
		const MaskTileFrame& F = It->second->Frame;
		const int64_t X = int64_t(std::floor(Dot(Sub(Where, F.Origin), F.East) / kTexelSizeM));
		const int64_t Y = int64_t(std::floor(Dot(Sub(Where, F.Origin), F.North) / kTexelSizeM));
		if (X < 0 || Y < 0 || X >= kTexelsPerSide || Y >= kTexelsPerSide)
		{
			return 0;
		}
		return It->second->Texels[size_t(Y) * kTexelsPerSide + size_t(X)];
	}
}
