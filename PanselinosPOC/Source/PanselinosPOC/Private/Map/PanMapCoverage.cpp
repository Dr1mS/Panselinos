// Pansélinos - Carte et globe (lot E0-19) : couverture de la carte.
// Entiers seulement (la géométrie en double est dans PanMapGeometry.cpp).
#include "Map/PanMapCoverage.h"

#include "Cleanliness/PanCleanliness.h"

#include <algorithm>
#include <array>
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

		using DirtyBits = std::array<uint8_t, kThumbOwnedBytes>;

		bool BitOf(const uint8_t* Bits, int I) { return (Bits[I >> 3] >> (I & 7)) & 1u; }
		void SetBit(uint8_t* Bits, int I) { Bits[I >> 3] = uint8_t(Bits[I >> 3] | (1u << (I & 7))); }

		/** Niveau (0..15) d'une moyenne de texels (0..255), au plus proche mais
		 *  jamais 0 pour une moyenne non nulle. */
		uint8_t LevelOf(uint32_t Avg255)
		{
			const uint32_t L = (Avg255 * uint32_t(kCoverageLevels) + 127u) / 255u;
			return uint8_t(Avg255 == 0 ? 0u : (L == 0 ? 1u : std::min<uint32_t>(L, kCoverageLevels)));
		}
		uint8_t Quantize(uint8_t V) { return uint8_t(LevelOf(V) * kLevelStep); }

		/** Plages d'une vignette : pixels retenus par Keep (dans l'ordre), en
		 *  segments [écart][(longueur - 1) × 16 + niveau]. Un segment ne porte
		 *  qu'un niveau : une bande nettoyée fait une longue plage de 15. */
		template <class KeepFn>
		void PutSegments(std::vector<uint8_t>& Out, const uint8_t* Px, KeepFn&& Keep)
		{
			std::vector<uint8_t> Body;
			uint64_t Count = 0;
			int Cursor = 0;
			int I = 0;
			while (I < kThumbPixels)
			{
				if (!Keep(I)) { ++I; continue; }
				const uint8_t Level = uint8_t(Px[I] / kLevelStep);
				int J = I + 1;
				while (J < kThumbPixels && Keep(J) && Px[J] / kLevelStep == Level) ++J;
				PutVar(Body, uint64_t(I - Cursor));
				PutVar(Body, (uint64_t(J - I - 1) << 4) | Level);
				++Count;
				Cursor = J;
				I = J;
			}
			PutVar(Out, Count);
			Out.insert(Out.end(), Body.begin(), Body.end());
		}

		struct Segment
		{
			uint16_t Pos = 0;
			uint16_t Len = 0;
			uint8_t Level = 0;
		};

		bool GetSegments(Reader& R, std::vector<Segment>& Out)
		{
			const uint64_t Count = R.Var();
			if (!R.bOk || Count > uint64_t(kThumbPixels)) return false;
			uint64_t Cursor = 0;
			for (uint64_t K = 0; K < Count; ++K)
			{
				const uint64_t Skip = R.Var();
				const uint64_t Code = R.Var();
				if (!R.bOk) return false;
				const uint64_t Len = (Code >> 4) + 1;
				const uint64_t Level = Code & 15u;
				if (Level > uint64_t(kCoverageLevels) || Skip > uint64_t(kThumbPixels) || Len > uint64_t(kThumbPixels)) return false;
				const uint64_t Pos = Cursor + Skip;
				if (Pos + Len > uint64_t(kThumbPixels)) return false;
				Out.push_back(Segment{ uint16_t(Pos), uint16_t(Len), uint8_t(Level) });
				Cursor = Pos + Len;
			}
			return true;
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
		std::vector<std::map<MaskTileId, DirtyBits>> Outlets;     // par sortie : pixels à envoyer
		/** Aperçu local (joueur) : la carte de l'équipe y est rangée à part, Px affiche le maximum. */
		struct Preview
		{
			uint8_t Team[kThumbPixels];
			uint8_t Local[kThumbPixels];
		};
		std::map<MaskTileId, std::unique_ptr<Preview>> Previews;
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
		P->Outlets.resize(1);  // kPlayersOutlet
	}

	MapCoverage::~MapCoverage() = default;

	// ------------------------------------------------------------------------
	// Écriture d'une vignette (commune à l'hôte, à l'import et aux tests).
	// ------------------------------------------------------------------------

	namespace
	{
		/** Pixels de l'équipe d'une vignette (Px s'il n'y a pas d'aperçu). */
		uint8_t* TeamOf(MapCoverage::Impl& I, TileThumb& T)
		{
			auto It = I.Previews.find(T.Tile);
			return It == I.Previews.end() ? T.Px : It->second->Team;
		}

		AreaCm2 OwnedClean(const TileThumb& T, const uint8_t* Px)
		{
			int64_t Sum = 0;
			for (int K = 0; K < kThumbPixels; ++K)
			{
				if (BitOf(T.Owned, K)) Sum += Px[K];
			}
			return Sum * kThumbPixelAreaCm2 / 255;
		}

		/** Px = maximum de l'équipe et de l'aperçu. Vrai si l'affichage a changé. */
		bool Compose(TileThumb& T, const MapCoverage::Impl::Preview& V)
		{
			bool bChanged = false;
			for (int K = 0; K < kThumbPixels; ++K)
			{
				const uint8_t D = std::max(V.Team[K], V.Local[K]);
				bChanged = bChanged || D != T.Px[K];
				T.Px[K] = D;
			}
			return bChanged;
		}
	}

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
				const AreaCm2 Area = OwnedClean(*Oldest->second, TeamOf(I, *Oldest->second));
				const MaskTileId Tile = Oldest->first;
				I.Previews.erase(Tile);
				if (Area > 0)
				{
					Folded[CleanlinessAuthority::CellOfTile(Tile)] += Area;
					I.FoldedTiles[Tile] = Area;
				}
				for (auto& Outlet : I.Outlets) Outlet.erase(Tile);
				I.Tiles.erase(Oldest);
			}
		}
	}

	namespace
	{
		/** Écrit les pixels (déjà en niveaux) : au maximum de l'existant si bMax.
		 *  Les pixels changés partent sur toutes les sorties sauf Except
		 *  (kNoOutlet : toutes ; SIZE_MAX - 1 : aucune). Vrai si un pixel a changé. */
		constexpr size_t kNoRelay = size_t(-2);

		bool WritePixels(MapCoverage::Impl& I, std::map<CellId, AreaCm2>& Folded, MaskTileId Tile,
			const uint8_t* Px, bool bMax, size_t Except);
	}

	void MapCoverage::SetTile(MaskTileId Tile, const uint8_t* Px)
	{
		uint8_t Q[kThumbPixels];
		for (int I = 0; I < kThumbPixels; ++I) Q[I] = Quantize(Px[I]);
		if (WritePixels(*P, Folded, Tile, Q, false, kNoOutlet)) ++Rev;
		FoldOldest(*P, Folded, Config.MaxTiles);
	}

	namespace
	{
		bool WritePixels(MapCoverage::Impl& I, std::map<CellId, AreaCm2>& Folded, MaskTileId Tile,
			const uint8_t* Px, bool bMax, size_t Except)
		{
			TileThumb* T = nullptr;
			auto It = I.Tiles.find(Tile);
			if (It != I.Tiles.end()) T = It->second.get();
			else if (!AllZero(Px)) T = Ensure(I, Folded, Tile);
			if (!T) return false;
			uint8_t* Team = TeamOf(I, *T);
			DirtyBits Changed{};
			bool bAny = false;
			for (int K = 0; K < kThumbPixels; ++K)
			{
				const uint8_t V = bMax ? std::max(Team[K], Px[K]) : Px[K];
				if (V == Team[K]) continue;
				Team[K] = V;
				SetBit(Changed.data(), K);
				bAny = true;
			}
			if (!bAny) return false;
			auto PV = I.Previews.find(Tile);
			if (PV != I.Previews.end()) Compose(*T, *PV->second);
			T->Stamp = I.NextStamp++;
			if (Except == kNoRelay) return true;
			for (size_t O = 0; O < I.Outlets.size(); ++O)
			{
				if (O == Except) continue;
				DirtyBits& D = I.Outlets[O][Tile];
				for (int B = 0; B < kThumbOwnedBytes; ++B) D[size_t(B)] = uint8_t(D[size_t(B)] | Changed[size_t(B)]);
			}
			return true;
		}
	}

	// ------------------------------------------------------------------------
	// Hôte : relecture du masque.
	// ------------------------------------------------------------------------

	namespace
	{
		/** Pixels relus du masque dans Out (16 niveaux). Base : ce qu'Out contient
		 *  déjà ; seuls les blocs du rectangle changé sont recalculés (tout si
		 *  bFullRead ou sans journal). bMax : jamais en dessous de la base. */
		bool ReadBlocks(MapCoverage::Impl& I, const IMaskTiles& Mask, MaskTileId Tile, bool bFullRead,
			const CleanlinessAuthority* RectSource, uint8_t* Out, bool bMax)
		{
			MaskTileFrame Frame;
			if (!Mask.GetTileFrame(Tile, Frame)) return false;
			if (Frame.TexelsPerSide == 0 || Frame.TexelsPerSide % uint32_t(kThumbSide) != 0) return false;
			const uint32_t Block = Frame.TexelsPerSide / uint32_t(kThumbSide);

			const auto Seen = I.SeenRevision.find(Tile);
			int32_t BX0 = 0, BY0 = 0, BX1 = kThumbSide - 1, BY1 = kThumbSide - 1;
			if (!bFullRead && RectSource && Seen != I.SeenRevision.end())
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
			I.Scratch.resize(size_t(W) * H);
			if (!Mask.CopyTexels(Tile, uint32_t(BX0) * Block, uint32_t(BY0) * Block, W, H, I.Scratch.data())) return false;
			I.ReadTexels += size_t(W) * H;

			const uint32_t BlockArea = Block * Block;
			for (int32_t BY = BY0; BY <= BY1; ++BY)
			{
				for (int32_t BX = BX0; BX <= BX1; ++BX)
				{
					uint32_t Sum = 0;
					const size_t RowBase = size_t(uint32_t(BY - BY0) * Block) * W + size_t(uint32_t(BX - BX0) * Block);
					for (uint32_t Y = 0; Y < Block; ++Y)
					{
						const uint8_t* Row = I.Scratch.data() + RowBase + size_t(Y) * W;
						for (uint32_t X = 0; X < Block; ++X) Sum += Row[X] >= kMinTexelCoverage ? Row[X] : 0u;
					}
					// Au plus proche des 16 niveaux, mais jamais 0 dès qu'un vrai trait passe : le moindre
					// passage se voit. Équipe : jamais en dessous de ce que la carte montre déjà (le sol ne
					// se resalit pas ; une tuile rechargée « matérialisée » ne fait rien perdre).
					const uint32_t V = (Sum + BlockArea / 2) / BlockArea;
					const uint8_t L = uint8_t(Sum < kMinBlockSum ? 0u : LevelOf(V == 0 ? 1u : std::min<uint32_t>(V, 255u)));
					uint8_t& Px = Out[BY * kThumbSide + BX];
					Px = bMax ? std::max<uint8_t>(Px, uint8_t(L * kLevelStep)) : uint8_t(L * kLevelStep);
				}
			}
			++I.Refreshed;
			return true;
		}

		/** Oublie l'aperçu d'une tuile ; la vignette disparaît si l'équipe n'y a rien. Vrai si l'affichage a changé. */
		bool DropPreview(MapCoverage::Impl& I, MaskTileId Tile)
		{
			auto PV = I.Previews.find(Tile);
			if (PV == I.Previews.end()) return false;
			auto T = I.Tiles.find(Tile);
			bool bChanged = false;
			if (T != I.Tiles.end())
			{
				bChanged = std::memcmp(T->second->Px, PV->second->Team, kThumbPixels) != 0;
				std::memcpy(T->second->Px, PV->second->Team, kThumbPixels);
				if (AllZero(PV->second->Team))
				{
					for (auto& Outlet : I.Outlets) Outlet.erase(Tile);
					I.Tiles.erase(T);
				}
			}
			I.Previews.erase(PV);
			return bChanged;
		}
	}

	bool MapCoverage::RefreshTile(const IMaskTiles& Mask, MaskTileId Tile, bool bFullRead, const CleanlinessAuthority* RectSource, MaskRead Mode)
	{
		auto Existing = P->Tiles.find(Tile);
		if (Mode == MaskRead::Team)
		{
			uint8_t Px[kThumbPixels];
			if (Existing != P->Tiles.end()) std::memcpy(Px, TeamOf(*P, *Existing->second), kThumbPixels);
			else std::memset(Px, 0, kThumbPixels);
			const bool bPartialOk = Existing != P->Tiles.end();
			if (!ReadBlocks(*P, Mask, Tile, bFullRead || !bPartialOk, RectSource, Px, true)) return false;
			// Tuile chargée mais jamais nettoyée : rien sur la carte (WritePixels ne crée rien de vide).
			if (!WritePixels(*P, Folded, Tile, Px, true, kNoOutlet)) return false;
			++Rev;
			FoldOldest(*P, Folded, Config.MaxTiles);
			return true;
		}

		// Aperçu : remplacé par ce que montre le masque maintenant (pas de maximum).
		auto PV = P->Previews.find(Tile);
		uint8_t Local[kThumbPixels];
		if (PV != P->Previews.end()) std::memcpy(Local, PV->second->Local, kThumbPixels);
		else std::memset(Local, 0, kThumbPixels);
		if (!ReadBlocks(*P, Mask, Tile, bFullRead || PV == P->Previews.end(), RectSource, Local, false)) return false;
		if (AllZero(Local))
		{
			if (!DropPreview(*P, Tile)) return false;
			++Rev;
			return true;
		}
		if (PV == P->Previews.end())
		{
			TileThumb* T = Ensure(*P, Folded, Tile);
			if (!T) return false;
			std::unique_ptr<Impl::Preview> V(new Impl::Preview);
			std::memcpy(V->Team, T->Px, kThumbPixels);
			PV = P->Previews.emplace(Tile, std::move(V)).first;
		}
		std::memcpy(PV->second->Local, Local, kThumbPixels);
		if (!Compose(*P->Tiles[Tile], *PV->second)) return false;
		++Rev;
		return true;
	}

	size_t MapCoverage::PreviewTiles() const { return P->Previews.size(); }

	size_t MapCoverage::PreviewAheadPixels() const
	{
		size_t N = 0;
		for (const auto& Entry : P->Previews)
		{
			for (int K = 0; K < kThumbPixels; ++K) N += Entry.second->Local[K] > Entry.second->Team[K] ? 1u : 0u;
		}
		return N;
	}

	size_t MapCoverage::UpdateFromMask(const IMaskTiles& Mask, const std::vector<Vec3d>& Focus, double RadiusM, const CleanlinessAuthority* RectSource, MaskRead Mode)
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
			if (RefreshTile(Mask, Tile, bFull, RectSource, Mode)) ++Changed;
			P->SeenRevision[Tile] = Revision;
		}
		if (Mode == MaskRead::Team)
		{
			// Sortie du rayon (téléportation, dernier joueur parti) : une dernière lecture
			// tant que la tuile est encore chargée, sinon les derniers passages, faits
			// depuis la relecture précédente, manqueraient pour toujours à la carte de l'équipe.
			for (auto It = P->SeenRevision.begin(); It != P->SeenRevision.end();)
			{
				const MaskTileId Tile = It->first;
				if (Candidates.count(Tile)) { ++It; continue; }
				MaskTileFrame Frame;
				if (!Mask.GetTileFrame(Tile, Frame))
				{
					It = P->SeenRevision.erase(It);  // déchargée : relue en entier si elle revient
					continue;
				}
				const uint32_t Revision = Mask.TileRevision(Tile);
				if (It->second != Revision)
				{
					if (RefreshTile(Mask, Tile, false, RectSource, Mode)) ++Changed;
					It->second = Revision;
				}
				++It;
			}
		}
		else
		{
			// Hors du rayon (tuile déchargée chez le joueur) : l'aperçu est oublié, la carte de l'équipe reste.
			for (auto It = P->Previews.begin(); It != P->Previews.end();)
			{
				const MaskTileId Tile = It->first;
				++It;
				if (Candidates.count(Tile)) continue;
				P->SeenRevision.erase(Tile);
				if (DropPreview(*P, Tile)) { ++Changed; ++Rev; }
			}
		}
		return Changed;
	}

	size_t MapCoverage::PendingReads() const { return P->Pending; }

	// ------------------------------------------------------------------------
	// Transport : delta, état complet, import.
	// ------------------------------------------------------------------------

	size_t MapCoverage::AddOutlet()
	{
		P->Outlets.emplace_back();
		return P->Outlets.size() - 1;
	}

	size_t MapCoverage::NumOutlets() const { return P->Outlets.size(); }

	size_t MapCoverage::PendingDeltaTiles(size_t Outlet) const
	{
		return Outlet < P->Outlets.size() ? P->Outlets[Outlet].size() : 0;
	}

	// Format (petit-boutiste, entiers variables) :
	//   [version][genre : 0 delta, 1 état complet][nombre de tuiles]
	//   par tuile, identifiants croissants : [écart à la précédente][segments]
	//   segments : [nombre] puis [écart au segment précédent][(longueur - 1) × 16 + niveau]
	//   état complet seulement : [nombre de cellules repliées] puis [écart][aire cm²]

	void MapCoverage::TakeDelta(std::vector<uint8_t>& Out, size_t Outlet, size_t MaxBytes)
	{
		Out.clear();
		if (Outlet >= P->Outlets.size()) return;
		std::map<MaskTileId, DirtyBits>& Dirty = P->Outlets[Outlet];
		std::vector<uint8_t> Body;
		uint64_t Count = 0;
		MaskTileId Prev = 0;
		auto It = Dirty.begin();
		while (It != Dirty.end())
		{
			auto T = P->Tiles.find(It->first);
			if (T == P->Tiles.end()) { It = Dirty.erase(It); continue; }
			const size_t Mark = Body.size();
			PutVar(Body, It->first - Prev);
			const DirtyBits& Bits = It->second;
			PutSegments(Body, TeamOf(*P, *T->second), [&Bits](int I) { return BitOf(Bits.data(), I); });
			if (MaxBytes > 0 && Count > 0 && Body.size() + 16 > MaxBytes)
			{
				Body.resize(Mark);  // la suite au prochain appel
				break;
			}
			Prev = It->first;
			++Count;
			It = Dirty.erase(It);
		}
		if (Count == 0) return;
		PutU8(Out, uint8_t(kMapVersion));
		PutU8(Out, kFormatDelta);
		PutVar(Out, Count);
		Out.insert(Out.end(), Body.begin(), Body.end());
	}

	void MapCoverage::ExportAll(std::vector<uint8_t>& Out) const
	{
		Out.clear();
		PutU8(Out, uint8_t(kMapVersion));
		PutU8(Out, kFormatFull);
		// Carte de l'équipe seulement (jamais l'aperçu local).
		std::vector<std::pair<MaskTileId, const uint8_t*>> Team;
		for (const auto& Entry : P->Tiles)
		{
			const uint8_t* Px = TeamOf(*P, *Entry.second);
			if (!AllZero(Px)) Team.emplace_back(Entry.first, Px);
		}
		PutVar(Out, Team.size());
		MaskTileId Prev = 0;
		for (const auto& Entry : Team)
		{
			PutVar(Out, Entry.first - Prev);
			Prev = Entry.first;
			const uint8_t* Px = Entry.second;
			PutSegments(Out, Px, [Px](int I) { return Px[I] != 0; });
		}
		PutVar(Out, Folded.size());
		CellId PrevCell = 0;
		for (const auto& Entry : Folded)
		{
			PutVar(Out, Entry.first - PrevCell);
			PrevCell = Entry.first;
			PutVar(Out, uint64_t(Entry.second));
		}
	}

	bool MapCoverage::Import(const std::vector<uint8_t>& Data)
	{
		return ImportAndRelay(Data, kNoRelay);
	}

	bool MapCoverage::ImportAndRelay(const std::vector<uint8_t>& Data, size_t FromOutlet)
	{
		Reader R{ Data.data(), Data.size() };
		if (R.U8() != uint8_t(kMapVersion)) return false;
		const uint8_t Kind = R.U8();
		if (!R.bOk || (Kind != kFormatDelta && Kind != kFormatFull)) return false;
		const uint64_t Count = R.Var();
		if (!R.bOk || Count > kMaxImportTiles || Count > Data.size()) return false;

		// Tout décoder avant de toucher à l'état.
		struct Entry { MaskTileId Tile; size_t First; size_t Num; };
		std::vector<Entry> Entries;
		std::vector<Segment> Segs;
		Entries.reserve(static_cast<size_t>(Count));
		MaskTileId Tile = 0;
		for (uint64_t K = 0; K < Count; ++K)
		{
			const uint64_t Step = R.Var();
			if (!R.bOk || (K > 0 && Step == 0) || Step > UINT64_MAX - Tile) return false;
			Tile += Step;
			MaskTileFrame Unused;
			if (!ThumbTileFrame(Tile, Unused)) return false;
			const size_t First = Segs.size();
			if (!GetSegments(R, Segs)) return false;
			Entries.push_back(Entry{ Tile, First, Segs.size() - First });
		}
		std::map<CellId, AreaCm2> NewFolded;
		if (Kind == kFormatFull)
		{
			const uint64_t NumFolded = R.Var();
			if (!R.bOk || NumFolded > kMaxImportTiles || NumFolded > Data.size()) return false;
			CellId Cell = 0;
			for (uint64_t K = 0; K < NumFolded; ++K)
			{
				const uint64_t Step = R.Var();
				const uint64_t Area = R.Var();
				if (!R.bOk || (K > 0 && Step == 0) || Step > UINT64_MAX - Cell || Area > uint64_t(INT64_MAX)) return false;
				Cell += Step;
				NewFolded[Cell] = AreaCm2(Area);
			}
		}
		if (!R.bOk || R.Pos != R.Size) return false;

		bool bChanged = false;
		for (const auto& Entry : NewFolded)
		{
			AreaCm2& Mine = Folded[Entry.first];
			if (Entry.second > Mine) { Mine = Entry.second; bChanged = true; }
		}
		for (const Entry& E : Entries)
		{
			// Pixels reçus (les autres : 0, sans effet au maximum).
			uint8_t Px[kThumbPixels] = {};
			for (size_t S = E.First; S < E.First + E.Num; ++S)
			{
				std::memset(Px + Segs[S].Pos, Segs[S].Level * kLevelStep, Segs[S].Len);
			}
			if (WritePixels(*P, Folded, E.Tile, Px, true, FromOutlet)) bChanged = true;
		}
		FoldOldest(*P, Folded, Config.MaxTiles);
		if (bChanged) ++Rev;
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
		for (const auto& Entry : P->Tiles) Sum += OwnedClean(*Entry.second, TeamOf(*P, *Entry.second));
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
		// Carte de l'équipe seulement : un aperçu local ne fait pas différer deux machines.
		size_t Count = 0;
		for (const auto& Entry : P->Tiles) Count += AllZero(TeamOf(*P, *Entry.second)) ? 0u : 1u;
		H = HashU64(H, Count);
		for (const auto& Entry : P->Tiles)
		{
			const uint8_t* Team = TeamOf(*P, *Entry.second);
			if (AllZero(Team)) continue;
			H = HashU64(H, Entry.first);
			H = HashBytes(Team, kThumbPixels, H);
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
