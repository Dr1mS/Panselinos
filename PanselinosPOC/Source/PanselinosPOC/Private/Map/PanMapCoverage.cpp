// Pansélinos - Carte et globe (lot E0-19) : couverture de la carte.
// Entiers seulement (la géométrie en double est dans PanMapGeometry.cpp).
#include "Map/PanMapCoverage.h"

#include "Cleanliness/PanCleanliness.h"

#include <algorithm>
#include <cstring>
#include <set>

namespace Pan::Map
{
	namespace
	{
		using Pan::Cleanliness::CleanlinessAuthority;

		static_assert(Pan::Cleanliness::kTexelsPerSide % kThumbSide == 0, "vignette = blocs entiers de texels");
		static_assert(AreaCm2(Pan::Cleanliness::kTexelsPerSide / kThumbSide) * Pan::Cleanliness::kTexelSizeMm
			* AreaCm2(Pan::Cleanliness::kTexelsPerSide / kThumbSide) * Pan::Cleanliness::kTexelSizeMm / 100 == kThumbPixelAreaCm2,
			"aire d'un pixel de vignette");

		constexpr uint8_t kFormatDelta = 0;
		constexpr uint8_t kFormatFull = 1;
		constexpr size_t kMaxImportTiles = size_t(1) << 22;

		// Écriture et lecture d'octets (petit-boutiste, entiers variables LEB128).
		void PutU8(std::vector<uint8_t>& Out, uint8_t V) { Out.push_back(V); }
		void PutU64(std::vector<uint8_t>& Out, uint64_t V)
		{
			for (int I = 0; I < 8; ++I) Out.push_back(uint8_t((V >> (8 * I)) & 0xFFu));
		}
		void PutVar(std::vector<uint8_t>& Out, uint64_t V)
		{
			while (V >= 0x80u)
			{
				Out.push_back(uint8_t((V & 0x7Fu) | 0x80u));
				V >>= 7;
			}
			Out.push_back(uint8_t(V));
		}

		struct Reader
		{
			const uint8_t* Data;
			size_t Size;
			size_t Pos = 0;
			bool bOk = true;

			uint8_t U8()
			{
				if (Pos >= Size) { bOk = false; return 0; }
				return Data[Pos++];
			}
			uint64_t U64()
			{
				uint64_t V = 0;
				for (int I = 0; I < 8; ++I) V |= uint64_t(U8()) << (8 * I);
				return V;
			}
			uint64_t Var()
			{
				uint64_t V = 0;
				for (int Shift = 0; Shift < 64; Shift += 7)
				{
					const uint8_t B = U8();
					V |= uint64_t(B & 0x7Fu) << Shift;
					if ((B & 0x80u) == 0) return V;
				}
				bOk = false;
				return 0;
			}
		};

		/** Pixels d'une vignette en plages (longueur, valeur) : les bandes
		 *  nettoyées font de longues plages de 0 et de 255. */
		void PutRle(std::vector<uint8_t>& Out, const uint8_t* Px)
		{
			int I = 0;
			while (I < kThumbPixels)
			{
				int J = I + 1;
				while (J < kThumbPixels && Px[J] == Px[I]) ++J;
				PutVar(Out, uint64_t(J - I));
				PutU8(Out, Px[I]);
				I = J;
			}
		}

		bool GetRle(Reader& R, uint8_t* Px)
		{
			int I = 0;
			while (I < kThumbPixels && R.bOk)
			{
				const uint64_t Run = R.Var();
				const uint8_t V = R.U8();
				if (Run == 0 || Run > uint64_t(kThumbPixels - I)) return false;
				std::memset(Px + I, V, size_t(Run));
				I += int(Run);
			}
			return R.bOk && I == kThumbPixels;
		}

		bool AllZero(const uint8_t* Px)
		{
			for (int I = 0; I < kThumbPixels; ++I)
			{
				if (Px[I] != 0) return false;
			}
			return true;
		}
	}

	AreaCm2 TileThumb::OwnedCleanCm2() const
	{
		int64_t Sum = 0;
		for (int I = 0; I < kThumbPixels; ++I)
		{
			if ((Owned[I >> 3] >> (I & 7)) & 1u) Sum += Px[I];
		}
		return Sum * kThumbPixelAreaCm2 / 255;
	}

	struct MapCoverage::Impl
	{
		std::map<MaskTileId, std::unique_ptr<TileThumb>> Tiles;  // ordonnées : export et empreinte stables
		std::map<MaskTileId, uint32_t> SeenRevision;              // hôte : révision du masque déjà lue
		std::map<MaskTileId, AreaCm2> FoldedTiles;                // tuile repliée -> aire versée à sa cellule
		std::set<MaskTileId> Dirty;                               // changées depuis le dernier TakeDelta
		std::vector<uint8_t> Scratch;
		uint32_t NextStamp = 1;
		size_t Refreshed = 0;
		size_t ReadTexels = 0;
		size_t Pending = 0;
	};

	MapCoverage::MapCoverage(const CoverageConfig& InConfig)
		: P(new Impl), Config(InConfig)
	{
		if (Config.MaxTiles < 1) Config.MaxTiles = 1;
	}

	MapCoverage::~MapCoverage() = default;

	// ------------------------------------------------------------------------
	// Écriture d'une vignette (commune à l'hôte, à l'import et aux tests).
	// ------------------------------------------------------------------------

	namespace
	{
		/** Crée la vignette au besoin. Nul si l'identifiant n'est pas une tuile. */
		TileThumb* Ensure(MapCoverage::Impl& I, std::map<CellId, AreaCm2>& Folded, MaskTileId Tile)
		{
			auto It = I.Tiles.find(Tile);
			if (It != I.Tiles.end()) return It->second.get();
			std::unique_ptr<TileThumb> T(new TileThumb);
			T->Tile = Tile;
			if (!ThumbTileFrame(Tile, T->Frame)) return nullptr;
			ComputeOwnedBits(T->Frame, T->Owned);
			// Une tuile repliée qui revient : son aire quitte la cellule.
			auto F = I.FoldedTiles.find(Tile);
			if (F != I.FoldedTiles.end())
			{
				const CellId Cell = CleanlinessAuthority::CellOfTile(Tile);
				auto C = Folded.find(Cell);
				if (C != Folded.end())
				{
					C->second -= F->second;
					if (C->second <= 0) Folded.erase(C);
				}
				I.FoldedTiles.erase(F);
			}
			TileThumb* Raw = T.get();
			I.Tiles.emplace(Tile, std::move(T));
			return Raw;
		}

		void FoldOldest(MapCoverage::Impl& I, std::map<CellId, AreaCm2>& Folded, size_t MaxTiles)
		{
			while (I.Tiles.size() > MaxTiles)
			{
				auto Oldest = I.Tiles.begin();
				for (auto It = I.Tiles.begin(); It != I.Tiles.end(); ++It)
				{
					if (It->second->Stamp < Oldest->second->Stamp) Oldest = It;
				}
				const AreaCm2 Area = Oldest->second->OwnedCleanCm2();
				const MaskTileId Tile = Oldest->first;
				if (Area > 0)
				{
					Folded[CleanlinessAuthority::CellOfTile(Tile)] += Area;
					I.FoldedTiles[Tile] = Area;
				}
				I.Dirty.erase(Tile);
				I.Tiles.erase(Oldest);
			}
		}
	}

	void MapCoverage::SetTile(MaskTileId Tile, const uint8_t* Px)
	{
		TileThumb* T = Ensure(*P, Folded, Tile);
		if (!T) return;
		std::memcpy(T->Px, Px, kThumbPixels);
		T->Stamp = P->NextStamp++;
		P->Dirty.insert(Tile);
		++Rev;
		FoldOldest(*P, Folded, Config.MaxTiles);
	}

	// ------------------------------------------------------------------------
	// Hôte : relecture du masque.
	// ------------------------------------------------------------------------

	bool MapCoverage::RefreshTile(const IMaskTiles& Mask, MaskTileId Tile, bool bFullRead, const CleanlinessAuthority* RectSource)
	{
		MaskTileFrame Frame;
		if (!Mask.GetTileFrame(Tile, Frame)) return false;
		if (Frame.TexelsPerSide == 0 || Frame.TexelsPerSide % uint32_t(kThumbSide) != 0) return false;
		const uint32_t Block = Frame.TexelsPerSide / uint32_t(kThumbSide);

		auto Existing = P->Tiles.find(Tile);
		const auto Seen = P->SeenRevision.find(Tile);
		int32_t BX0 = 0, BY0 = 0, BX1 = kThumbSide - 1, BY1 = kThumbSide - 1;
		if (!bFullRead && RectSource && Existing != P->Tiles.end() && Seen != P->SeenRevision.end())
		{
			int32_t X0, Y0, X1, Y1;
			if (RectSource->TileChangedSince(Tile, Seen->second, X0, Y0, X1, Y1))
			{
				if (X1 < X0 || Y1 < Y0) return false;  // rien de changé
				const int32_t B = int32_t(Block);
				BX0 = std::max(0, X0 / B);
				BY0 = std::max(0, Y0 / B);
				BX1 = std::min(kThumbSide - 1, X1 / B);
				BY1 = std::min(kThumbSide - 1, Y1 / B);
			}
		}

		const uint32_t W = uint32_t(BX1 - BX0 + 1) * Block;
		const uint32_t H = uint32_t(BY1 - BY0 + 1) * Block;
		P->Scratch.resize(size_t(W) * H);
		if (!Mask.CopyTexels(Tile, uint32_t(BX0) * Block, uint32_t(BY0) * Block, W, H, P->Scratch.data())) return false;
		P->ReadTexels += size_t(W) * H;

		uint8_t Px[kThumbPixels];
		if (Existing != P->Tiles.end()) std::memcpy(Px, Existing->second->Px, kThumbPixels);
		else std::memset(Px, 0, kThumbPixels);

		const uint32_t BlockArea = Block * Block;
		for (int32_t BY = BY0; BY <= BY1; ++BY)
		{
			for (int32_t BX = BX0; BX <= BX1; ++BX)
			{
				uint32_t Sum = 0;
				const size_t RowBase = size_t(uint32_t(BY - BY0) * Block) * W + size_t(uint32_t(BX - BX0) * Block);
				for (uint32_t Y = 0; Y < Block; ++Y)
				{
					const uint8_t* Row = P->Scratch.data() + RowBase + size_t(Y) * W;
					for (uint32_t X = 0; X < Block; ++X) Sum += Row[X] >= kMinTexelCoverage ? Row[X] : 0u;
				}
				// Au plus proche, mais jamais 0 dès qu'un vrai trait passe : le moindre passage se voit.
				const uint32_t V = (Sum + BlockArea / 2) / BlockArea;
				Px[BY * kThumbSide + BX] = uint8_t(Sum < kMinBlockSum ? 0u : (V == 0 ? 1u : V));
			}
		}
		++P->Refreshed;

		if (Existing == P->Tiles.end())
		{
			if (AllZero(Px)) return false;  // tuile chargée mais jamais nettoyée : rien sur la carte
		}
		else if (std::memcmp(Existing->second->Px, Px, kThumbPixels) == 0)
		{
			return false;
		}
		SetTile(Tile, Px);
		return true;
	}

	size_t MapCoverage::UpdateFromMask(const IMaskTiles& Mask, const std::vector<Vec3d>& Focus, double RadiusM, const CleanlinessAuthority* RectSource)
	{
		// Tuiles candidates, la plus proche d'un joueur d'abord : celles qu'on
		// nettoie passent avant celles qui viennent juste d'être chargées.
		std::map<MaskTileId, double> Candidates;
		std::vector<MaskTileId> Near;
		for (const Vec3d& F : Focus)
		{
			Mask.TilesNear(F, RadiusM, Near);
			for (MaskTileId Tile : Near)
			{
				MaskTileFrame Frame;
				if (!Mask.GetTileFrame(Tile, Frame)) continue;
				const Vec3d C = ThumbPixelCenter(Frame, 15.5, 15.5);
				const double DX = C.X - F.X, DY = C.Y - F.Y, DZ = C.Z - F.Z;
				const double D2 = DX * DX + DY * DY + DZ * DZ;
				auto It = Candidates.find(Tile);
				if (It == Candidates.end() || D2 < It->second) Candidates[Tile] = D2;
			}
		}
		std::vector<std::pair<double, MaskTileId>> Order;
		Order.reserve(Candidates.size());
		for (const auto& Entry : Candidates) Order.emplace_back(Entry.second, Entry.first);
		std::sort(Order.begin(), Order.end());

		size_t Changed = 0;
		size_t FullReads = 0;
		P->Pending = 0;
		for (const auto& Entry : Order)
		{
			const MaskTileId Tile = Entry.second;
			const uint32_t Revision = Mask.TileRevision(Tile);
			auto Seen = P->SeenRevision.find(Tile);
			if (Seen != P->SeenRevision.end() && Seen->second == Revision) continue;
			// Première lecture (ou tuile rechargée : nouvelle révision sans journal) : tout relire.
			const bool bFull = Seen == P->SeenRevision.end() || !RectSource;
			if (bFull && FullReads >= Config.MaxFullReadsPerUpdate)
			{
				++P->Pending;  // à l'appel suivant
				continue;
			}
			if (bFull) ++FullReads;
			if (RefreshTile(Mask, Tile, bFull, RectSource)) ++Changed;
			P->SeenRevision[Tile] = Revision;
		}
		return Changed;
	}

	size_t MapCoverage::PendingReads() const { return P->Pending; }

	// ------------------------------------------------------------------------
	// Transport : delta, état complet, import.
	// ------------------------------------------------------------------------

	void MapCoverage::TakeDelta(std::vector<uint8_t>& Out)
	{
		Out.clear();
		std::vector<const TileThumb*> List;
		for (MaskTileId Tile : P->Dirty)
		{
			auto It = P->Tiles.find(Tile);
			if (It != P->Tiles.end()) List.push_back(It->second.get());
		}
		P->Dirty.clear();
		if (List.empty()) return;
		PutU8(Out, uint8_t(kMapVersion));
		PutU8(Out, kFormatDelta);
		PutVar(Out, List.size());
		for (const TileThumb* T : List)
		{
			PutU64(Out, T->Tile);
			PutRle(Out, T->Px);
		}
	}

	void MapCoverage::ExportAll(std::vector<uint8_t>& Out) const
	{
		Out.clear();
		PutU8(Out, uint8_t(kMapVersion));
		PutU8(Out, kFormatFull);
		PutVar(Out, P->Tiles.size());
		for (const auto& Entry : P->Tiles)
		{
			PutU64(Out, Entry.first);
			PutRle(Out, Entry.second->Px);
		}
		PutVar(Out, Folded.size());
		for (const auto& Entry : Folded)
		{
			PutU64(Out, Entry.first);
			PutVar(Out, uint64_t(Entry.second));
		}
	}

	bool MapCoverage::Import(const std::vector<uint8_t>& Data)
	{
		Reader R{ Data.data(), Data.size() };
		if (R.U8() != uint8_t(kMapVersion)) return false;
		const uint8_t Kind = R.U8();
		if (!R.bOk || (Kind != kFormatDelta && Kind != kFormatFull)) return false;
		const uint64_t Count = R.Var();
		if (!R.bOk || Count > kMaxImportTiles) return false;

		// Tout décoder avant de toucher à l'état.
		struct Entry { MaskTileId Tile; uint8_t Px[kThumbPixels]; };
		std::vector<Entry> Entries;
		Entries.resize(static_cast<size_t>(Count));
		for (Entry& E : Entries)
		{
			E.Tile = R.U64();
			if (!GetRle(R, E.Px)) return false;
			MaskTileFrame Unused;
			if (!ThumbTileFrame(E.Tile, Unused)) return false;
		}
		std::map<CellId, AreaCm2> NewFolded;
		if (Kind == kFormatFull)
		{
			const uint64_t NumFolded = R.Var();
			if (!R.bOk || NumFolded > kMaxImportTiles) return false;
			for (uint64_t K = 0; K < NumFolded; ++K)
			{
				const CellId Cell = R.U64();
				const uint64_t Area = R.Var();
				if (!R.bOk || Area > uint64_t(INT64_MAX)) return false;
				NewFolded[Cell] = AreaCm2(Area);
			}
		}
		if (!R.bOk || R.Pos != R.Size) return false;

		if (Kind == kFormatFull)
		{
			P->Tiles.clear();
			P->FoldedTiles.clear();
			P->Dirty.clear();
			Folded = NewFolded;
		}
		for (const Entry& E : Entries)
		{
			TileThumb* T = Ensure(*P, Folded, E.Tile);
			if (!T) continue;
			std::memcpy(T->Px, E.Px, kThumbPixels);
			T->Stamp = P->NextStamp++;
		}
		P->Dirty.clear();  // un joueur ne réexpédie pas ce qu'il reçoit
		FoldOldest(*P, Folded, Config.MaxTiles);
		++Rev;
		return true;
	}

	// ------------------------------------------------------------------------
	// Lecture.
	// ------------------------------------------------------------------------

	const TileThumb* MapCoverage::Find(MaskTileId Tile) const
	{
		auto It = P->Tiles.find(Tile);
		return It == P->Tiles.end() ? nullptr : It->second.get();
	}

	void MapCoverage::AllTiles(std::vector<const TileThumb*>& Out) const
	{
		Out.clear();
		Out.reserve(P->Tiles.size());
		for (const auto& Entry : P->Tiles) Out.push_back(Entry.second.get());
	}

	AreaCm2 MapCoverage::EstimatedCleanCm2() const
	{
		AreaCm2 Sum = 0;
		for (const auto& Entry : P->Tiles) Sum += Entry.second->OwnedCleanCm2();
		for (const auto& Entry : Folded) Sum += Entry.second;
		return Sum;
	}

	CoverageStats MapCoverage::Stats() const
	{
		CoverageStats S;
		S.Tiles = P->Tiles.size();
		S.FoldedCells = Folded.size();
		S.Bytes = S.Tiles * (sizeof(TileThumb) + 48) + P->SeenRevision.size() * 48 + Folded.size() * 48;
		S.RefreshedTiles = P->Refreshed;
		S.ReadTexels = P->ReadTexels;
		return S;
	}

	uint64_t MapCoverage::StateHash() const
	{
		using Pan::Contracts::HashBytes;
		using Pan::Contracts::HashU64;
		uint64_t H = Pan::Contracts::kFnvOffset;
		H = HashU64(H, P->Tiles.size());
		for (const auto& Entry : P->Tiles)
		{
			H = HashU64(H, Entry.first);
			H = HashBytes(Entry.second->Px, kThumbPixels, H);
			H = HashBytes(Entry.second->Owned, kThumbOwnedBytes, H);
		}
		H = HashU64(H, Folded.size());
		for (const auto& Entry : Folded)
		{
			H = HashU64(H, Entry.first);
			H = HashU64(H, uint64_t(Entry.second));
		}
		return H;
	}
}
