// Pansélinos - Propreté (lot E0-1)
// Autorité de propreté : validation des passages, tracé dans les tuiles,
// cumul par cellule, résidence des tuiles, instantanés et sauvegarde.
#include "Cleanliness/PanCleanliness.h"

#include "PanCleanlinessDetail.h"

#include "GroundPatch/PanCubeSphere.h"
#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

#include <algorithm>
#include <set>
#include <utility>

PAN_FP_STRICT_BEGIN

namespace Pan::Cleanliness
{
	using namespace Pan::Cleanliness::Detail;
	using Pan::Contracts::CleanFlag_AlreadyClean;
	using Pan::Contracts::CleanFlag_ClippedByReserve;
	using Pan::Contracts::CleanFlag_ClippedByZone;
	using Pan::Contracts::CleanRefusal;
	using Pan::Contracts::GameEvent;
	using Pan::Contracts::GameEventType;
	using Pan::Contracts::HashU64;
	using Pan::Contracts::kFnvOffset;
	using Pan::Contracts::kMaxTouchedCells;
	using Pan::Contracts::kNoCell;
	using Pan::Contracts::ToolId;

	namespace
	{
		constexpr double kRescanDistanceM = 8.0;   // le balayage de résidence ne se refait qu'au-delà
		constexpr double kScanStepM = 5.0;         // < demi-largeur de la plus petite cellule de niveau 17
		constexpr int kMaxMilestonePow10 = 14;     // paliers de surface jusqu'à 10¹⁴ m² (la Lune : 3,8 × 10¹³)
		constexpr uint32_t kMeltedShareOne = 65536; // part de propre d'une tuile fondue : 1/65 536 des sous-échantillons
		constexpr char kSaveMagic[4] = { 'P', 'C', 'L', 'S' };

		struct Tile
		{
			TileGeom Geom;
			TileContent Content;
			uint32_t Revision = 0;
			uint64_t LastTouch = 0;
			uint64_t StrokeStamp = 0;  // dernier passage qui l'a modifiée
			std::vector<TileZone> Zones;
			TileChangeLog Changes;
			int32_t ChX0 = 0, ChY0 = 0, ChX1 = -1, ChY1 = -1;  // texels écrits par le passage en cours
		};

		struct DormantTile
		{
			std::vector<uint8_t> Blob;  // EncodeTile, révision 0
			uint64_t LastTouch = 0;
		};

		struct PlayerState
		{
			uint32_t LastSeq = 0;
			int64_t DustRemainder = 0;  // quarts de cm² × g/m² en attente (< 40 000), voir EncodeRemainder
			AreaCm2 CleanedCm2 = 0;
			int64_t AreaRemainder = 0;  // quarts de cm² en attente (0..3), voir EncodeCleaned
		};

		struct CellState
		{
			AreaCm2 CleanedCm2 = 0;
			AreaCm2 TotalCm2 = 0;
		};

		struct TileHit
		{
			Tile* T = nullptr;
			int64_t OwnedHit = 0;     // sous-échantillons propriétaires sous l'empreinte
			int64_t OwnedZoned = 0;   // dont dans une zone interdite
			int64_t NewOwned = 0;     // dont nouvellement nettoyés
			int64_t NewQuarters = 0;  // quarts de couche retirés des sous-échantillons propriétaires
		};

		struct PendingPartial
		{
			Tile* T = nullptr;
			uint32_t Index = 0;
			uint16_t Value = 0;      // nouvelle valeur de la couche entamée (0 : l'entrée disparaît)
		};

		/** Reste de poussière (en quarts de cm² × g/m²) tel qu'il entre dans
		 *  l'empreinte et la sauvegarde : divisé par 4 quand il tombe juste, ce
		 *  qui est toujours le cas sans couche entamée (mêmes octets qu'en
		 *  version 1) ; sinon codé en négatif, valeur impossible en version 1. */
		int64_t EncodeRemainder(int64_t Quarters)
		{
			return Quarters % 4 == 0 ? Quarters / 4 : -Quarters - 1;
		}

		int64_t DecodeRemainder(int64_t Stored)
		{
			return Stored >= 0 ? Stored * 4 : -(Stored + 1);
		}

		/** Aire d'un joueur telle qu'elle entre dans l'empreinte et la sauvegarde :
		 *  en cm² quand il n'y a pas de quart de cm² en attente (toujours le cas
		 *  sans couche entamée : mêmes octets qu'en version 1) ; sinon en quarts
		 *  de cm², codée en négatif. */
		int64_t EncodeCleaned(AreaCm2 Cm2, int64_t QuarterRemainder)
		{
			return QuarterRemainder == 0 ? Cm2 : -(Cm2 * 4 + QuarterRemainder) - 1;
		}

		void DecodeCleaned(int64_t Stored, AreaCm2& Cm2, int64_t& QuarterRemainder)
		{
			if (Stored >= 0) { Cm2 = Stored; QuarterRemainder = 0; return; }
			const int64_t Quarters = -(Stored + 1);
			Cm2 = Quarters / 4;
			QuarterRemainder = Quarters % 4;
		}

		struct PendingWrite
		{
			Tile* T = nullptr;
			uint32_t Index = 0;
			uint8_t Bits = 0;
		};

		bool IsCleanlinessCell(CellId Cell)
		{
			int Face = 0, Level = 0;
			uint32_t I = 0, J = 0;
			PanGround::CubeSphere::DecodeCellId(Cell, Face, Level, I, J);
			const uint32_t Count = uint32_t(1) << Pan::Contracts::kCleanlinessCellLevel;
			return Level == Pan::Contracts::kCleanlinessCellLevel && Face >= 0 && Face < 6 && I < Count && J < Count
				&& PanGround::CubeSphere::MakeCellId(Face, Level, I, J) == Cell;
		}

		AreaCm2 CellTotalCm2(CellId Cell)
		{
			const double M2 = PanGround::CubeSphere::CellAreaM2(Cell, Pan::Contracts::kMoonRadiusM);
			const double Cm2 = M2 * double(Pan::Contracts::kCm2PerM2);
			if (!(Cm2 > 0.0) || Cm2 > 1.0e17) return 0;
			return static_cast<AreaCm2>(Cm2);
		}

		uint8_t OctetOf(const CellState& C)
		{
			if (C.TotalCm2 <= 0 || C.CleanedCm2 <= 0) return 0;
			const AreaCm2 V = C.CleanedCm2 * 255 / C.TotalCm2;
			return V >= 255 ? uint8_t(255) : static_cast<uint8_t>(V);
		}

		int64_t Pow10(int N)
		{
			int64_t V = 1;
			for (int I = 0; I < N; ++I) V *= 10;
			return V;
		}
	}

	struct CleanlinessAuthority::Impl
	{
		CleanlinessConfig Config;
		std::map<MaskTileId, Tile> Tiles;
		std::map<MaskTileId, DormantTile> Dormant;
		size_t DormantBytes = 0;
		/** Tuiles fondues dans leur cellule (budget de repos dépassé) : part de
		 *  propre de leur dessin perdu, en 1/65 536 des sous-échantillons (1 à
		 *  65 536). Une tuile absente d'ici et de Dormant n'a jamais rien eu de
		 *  propre (hôte) ou n'est pas connue (client) : elle se charge sale. */
		std::map<MaskTileId, uint32_t> Melted;
		std::map<PlayerId, PlayerState> Players;
		mutable std::map<CellId, CellState> Cells;
		std::map<CellId, AreaCm2> PendingDeltas;
		std::vector<ForbiddenZone> Zones;
		AreaCm2 TeamCleaned = 0;
		int NextMilestone = 0;
		uint64_t TouchCounter = 0;
		uint64_t StrokeCounter = 0;
		uint32_t RevisionCounter = 0;
		IGameEventSink* Sink = nullptr;
		std::vector<Vec3d> LastScan;

		// Mémoires de travail (aucune allocation par passage en régime établi).
		std::vector<uint8_t> RowBits = std::vector<uint8_t>(kTexelsPerSide, uint8_t(0));
		std::vector<IRange> ZoneScratch;
		std::vector<Vec3d> ScanScratch;
		std::vector<TileHit> Hits;
		std::vector<PendingWrite> Writes;
		std::vector<PendingPartial> Partials;
		std::vector<Tile*> WrittenTiles;
		std::vector<uint16_t> RowPartialMask = std::vector<uint16_t>(kTexelsPerSide, uint16_t(0));
		std::vector<uint16_t> RowPartialValue = std::vector<uint16_t>(kTexelsPerSide, uint16_t(0));
		int CurQuarters = kQuartersPerLayer;  // quarts retirés par le passage en cours
		mutable std::vector<uint8_t> CopyScratch;

		explicit Impl(const CleanlinessConfig& InConfig) : Config(InConfig) {}

		CellState& CellFor(CellId Cell) const
		{
			auto It = Cells.find(Cell);
			if (It == Cells.end())
			{
				CellState NewCell;
				NewCell.TotalCm2 = CellTotalCm2(Cell);
				It = Cells.emplace(Cell, NewCell).first;
			}
			return It->second;
		}

		uint8_t CellOctet(CellId Cell) const
		{
			const auto It = Cells.find(Cell);
			return It == Cells.end() ? uint8_t(0) : OctetOf(It->second);
		}

		void Emit(GameEventType Type, PlayerId Player, GameTimeMs TimeMs, int64_t Value, uint64_t Ref, const Vec3d* Where)
		{
			if (!Sink) return;
			GameEvent E;
			E.Type = Type;
			E.Player = Player;
			E.TimeMs = TimeMs;
			E.Value = Value;
			E.Ref = Ref;
			if (Where)
			{
				E.bHasWhere = true;
				E.Where = *Where;
			}
			Sink->OnGameEvent(E);
		}

		/** Tuile nouvelle sans instantané. Une tuile jamais nettoyée (ou dont
		 *  rien n'est connu) est sale : le cumul de sa cellule de propreté vient
		 *  d'autres tuiles et ne dit pas où se trouve le propre. Seule une tuile
		 *  fondue (dessin perdu, voir Melted) est matérialisée, à sa propre part
		 *  de propre, en positions déterministes (GDD §3.4.3).
		 *
		 *  Avant le 15 décembre 2026, la part venait de l'octet de la cellule :
		 *  dès ~5 900 m² nettoyés dans une cellule (octet 1), chaque tuile neuve
		 *  de la cellule sortait avec ~1/256 de sous-échantillons propres au
		 *  hasard (constat du lot E0-19, carte).
		 *
		 *  Proposition : le nettoyage agrégé hors bulle (flux des machines, ère
		 *  1+) n'existe pas encore. Quand il arrivera, son aire non localisée
		 *  devra être matérialisée ici, sans repartir de l'octet de la cellule
		 *  entière, qui compte aussi les tuiles dessinées. */
		void Materialize(Tile& T)
		{
			T.Content = TileContent();
			const auto M = Melted.find(T.Geom.Frame.Tile);
			if (M == Melted.end()) return;  // sale (Uniform = 0)
			const uint32_t Share = M->second;
			Melted.erase(M);  // le dessin rematérialisé porte désormais l'information
			if (Share >= kMeltedShareOne)
			{
				T.Content.Uniform = uint8_t(0xFF);
				return;
			}
			T.Content.Samples.assign(kTileBytes, uint8_t(0));
			for (size_t I = 0; I < kTileBytes; ++I)
			{
				uint8_t Bits = 0;
				for (int K = 0; K < kSamplesPerTexel; ++K)
				{
					const uint64_t H = PanGround::PanMix64(T.Geom.Frame.Tile ^ (uint64_t(I) * kSamplesPerTexel + uint64_t(K)));
					if ((H & (kMeltedShareOne - 1u)) < Share) Bits = static_cast<uint8_t>(Bits | (1u << K));
				}
				T.Content.Samples[I] = Bits;
			}
			Compact(T.Content);
		}

		/** Part de propre (en 1/65 536 des sous-échantillons) d'un instantané de tuile. */
		static uint32_t CleanShareOfBlob(const std::vector<uint8_t>& Blob)
		{
			ByteReader In(Blob.data(), Blob.size());
			MaskTileId Id = 0;
			uint32_t Rev = 0;
			TileContent Content;
			if (!DecodeTile(In, Id, Rev, Content)) return 0;
			uint64_t Clean = 0;
			if (Content.IsUniform())
			{
				Clean = uint64_t(PopCount8(Content.Uniform)) * kTileBytes;
			}
			else
			{
				std::vector<uint8_t> Raw;
				Unpack(Content, Raw);
				for (const uint8_t B : Raw) Clean += uint64_t(PopCount8(B));
			}
			if (Clean == 0) return 0;
			const uint64_t Total = uint64_t(kTileBytes) * kSamplesPerTexel;
			const uint64_t Share = (Clean * kMeltedShareOne + Total / 2) / Total;
			return Share < 1u ? 1u : static_cast<uint32_t>(Share);
		}

		void RebuildZones(Tile& T) const
		{
			T.Zones.clear();
			for (const ForbiddenZone& Z : Zones)
			{
				TileZone TZ;
				if (MakeTileZone(T.Geom, Z, TZ)) T.Zones.push_back(TZ);
			}
		}

		Tile* LoadWithGeom(const TileGeom& Geom)
		{
			Tile T;
			T.Geom = Geom;
			const auto D = Dormant.find(Geom.Frame.Tile);
			bool bRestored = false;
			if (D != Dormant.end())
			{
				ByteReader In(D->second.Blob.data(), D->second.Blob.size());
				MaskTileId Id = 0;
				uint32_t Rev = 0;
				if (DecodeTile(In, Id, Rev, T.Content) && Id == Geom.Frame.Tile) bRestored = true;
				T.LastTouch = D->second.LastTouch;
				DormantBytes -= D->second.Blob.size();
				Dormant.erase(D);
			}
			if (!bRestored) Materialize(T);
			RebuildZones(T);
			T.Revision = ++RevisionCounter;
			T.Changes.Reset(T.Revision);
			return &Tiles.emplace(Geom.Frame.Tile, std::move(T)).first->second;
		}

		Tile* Load(MaskTileId Id)
		{
			const auto It = Tiles.find(Id);
			if (It != Tiles.end()) return &It->second;
			TileGeom Geom;
			if (!BuildTileGeom(Id, Geom)) return nullptr;
			return LoadWithGeom(Geom);
		}

		void EnforceDormantBudget()
		{
			// Les tuiles au repos les plus anciennes se fondent dans leur cellule
			// (GDD §2.4) : leur aire reste comptée, leur dessin est perdu.
			while (DormantBytes > Config.DormantBudgetBytes && !Dormant.empty())
			{
				auto Oldest = Dormant.begin();
				for (auto It = Dormant.begin(); It != Dormant.end(); ++It)
				{
					if (It->second.LastTouch < Oldest->second.LastTouch) Oldest = It;
				}
				const uint32_t Share = CleanShareOfBlob(Oldest->second.Blob);
				if (Share != 0) Melted[Oldest->first] = Share;
				DormantBytes -= Oldest->second.Blob.size();
				Dormant.erase(Oldest);
			}
		}

		void Unload(std::map<MaskTileId, Tile>::iterator It)
		{
			if (Config.bAuthority && HasCleanSample(It->second.Content))
			{
				DormantTile D;
				Pack(It->second.Content);
				EncodeTile(It->first, 0, It->second.Content, D.Blob);
				D.LastTouch = It->second.LastTouch;
				DormantBytes += D.Blob.size();
				Dormant[It->first] = std::move(D);
			}
			Tiles.erase(It);
			EnforceDormantBudget();
		}

		void Scan(const Vec3d& Focus)
		{
			ResidencyScanPoints(Focus, Config.LoadRadiusM + kTileHalfDiagM, kScanStepM, ScanScratch);
			std::set<MaskTileId> Visited;
			for (const Vec3d& Pt : ScanScratch)
			{
				const MaskTileId Id = TileIdAt(Pt);
				if (Tiles.count(Id) || !Visited.insert(Id).second) continue;
				TileGeom Geom;
				if (!BuildTileGeom(Id, Geom)) continue;
				if (PointInLoadRange(Focus, Geom.CenterM, Config.LoadRadiusM)) LoadWithGeom(Geom);
			}
		}

		void AddCellArea(CellId Cell, AreaCm2 Cm2)
		{
			CellState& C = CellFor(Cell);
			AreaCm2 NewValue = C.CleanedCm2 + Cm2;
			if (C.TotalCm2 > 0 && NewValue > C.TotalCm2) NewValue = C.TotalCm2;
			PendingDeltas[Cell] += NewValue - C.CleanedCm2;
			C.CleanedCm2 = NewValue;
		}

		CleanResult Apply(const CleanStroke& Stroke, const StrokeLimits& Limits);
		void RasterTile(Tile& T, const Footprint& F, TileHit& Hit);
	};

	void CleanlinessAuthority::Impl::RasterTile(Tile& T, const Footprint& F, TileHit& Hit)
	{
		const int64_t Pad = F.HalfWidth + 1;
		const int64_t XMin = std::min(F.P0.X, F.P1.X) - Pad;
		const int64_t XMax = std::max(F.P0.X, F.P1.X) + Pad;
		const int64_t YMin = std::min(F.P0.Y, F.P1.Y) - Pad;
		const int64_t YMax = std::max(F.P0.Y, F.P1.Y) + Pad;
		if (XMax < 0 || YMax < 0 || XMin >= kTileUnits || YMin >= kTileUnits) return;

		const int64_t Last = int64_t(kTexelsPerSide) - 1;
		const int64_t TyLo = std::max<int64_t>(0, FloorDiv(YMin, kSubUnitsPerTexel));
		const int64_t TyHi = std::min<int64_t>(Last, FloorDiv(YMax, kSubUnitsPerTexel));
		const bool bRaw = !T.Content.Samples.empty();
		const uint8_t* Data = bRaw ? T.Content.Samples.data() : nullptr;
		const uint8_t Uniform = T.Content.Uniform;
		// Chemin de la version 1 : la couche part d'un coup et rien n'est entamé.
		const bool bWholeLayer = CurQuarters >= kQuartersPerLayer && T.Content.Partial.empty();

		for (int64_t Ty = TyLo; Ty <= TyHi; ++Ty)
		{
			int64_t RowMin = Last + 1;
			int64_t RowMax = -1;
			for (int K = 0; K < kSamplesPerTexel; ++K)
			{
				const int64_t Y = Ty * kSubUnitsPerTexel + SampleOffsetY(K);
				const IRange Fr = FootprintRowRange(F, Y);
				if (Fr.IsEmpty()) continue;
				const int64_t SX = SampleOffsetX(K);
				const int64_t TxLo = std::max<int64_t>(0, CeilDiv(Fr.Lo - SX, kSubUnitsPerTexel));
				const int64_t TxHi = std::min<int64_t>(Last, FloorDiv(Fr.Hi - SX, kSubUnitsPerTexel));
				if (TxLo > TxHi) continue;

				const IRange Own = QuadRowRange(T.Geom.Quad, Y);
				ZoneScratch.clear();
				for (const TileZone& Z : T.Zones) ZoneRowRanges(Z, Y, ZoneScratch);
				const uint8_t Bit = static_cast<uint8_t>(1u << K);
				const size_t RowBase = size_t(Ty) * kTexelsPerSide;

				for (int64_t Tx = TxLo; Tx <= TxHi; ++Tx)
				{
					const int64_t X = Tx * kSubUnitsPerTexel + SX;
					const bool bOwned = Own.Contains(X);
					bool bZoned = false;
					for (const IRange& R : ZoneScratch)
					{
						if (R.Contains(X))
						{
							bZoned = true;
							break;
						}
					}
					if (bOwned)
					{
						++Hit.OwnedHit;
						if (bZoned) ++Hit.OwnedZoned;
					}
					if (bZoned) continue;
					const uint8_t Old = bRaw ? Data[RowBase + size_t(Tx)] : Uniform;
					if ((Old & Bit) != 0) continue;
					int Done = 0;
					if (!bWholeLayer && !T.Content.Partial.empty())
					{
						const auto PIt = T.Content.Partial.find(static_cast<uint32_t>(RowBase + size_t(Tx)));
						if (PIt != T.Content.Partial.end()) Done = PartialQuarters(PIt->second, K);
					}
					const int Removed = std::min(CurQuarters, kQuartersPerLayer - Done);
					const uint16_t Mask2 = static_cast<uint16_t>(3u << (2 * K));
					if (Done + Removed >= kQuartersPerLayer)
					{
						RowBits[size_t(Tx)] = static_cast<uint8_t>(RowBits[size_t(Tx)] | Bit);
						if (Done > 0) RowPartialMask[size_t(Tx)] = static_cast<uint16_t>(RowPartialMask[size_t(Tx)] | Mask2);
						if (bOwned) ++Hit.NewOwned;
					}
					else
					{
						RowPartialMask[size_t(Tx)] = static_cast<uint16_t>(RowPartialMask[size_t(Tx)] | Mask2);
						RowPartialValue[size_t(Tx)] = static_cast<uint16_t>(RowPartialValue[size_t(Tx)] | (unsigned(Done + Removed) << (2 * K)));
					}
					if (bOwned) Hit.NewQuarters += Removed;
					RowMin = std::min(RowMin, Tx);
					RowMax = std::max(RowMax, Tx);
				}
			}
			for (int64_t Tx = RowMin; Tx <= RowMax; ++Tx)
			{
				const uint32_t Index = static_cast<uint32_t>(size_t(Ty) * kTexelsPerSide + size_t(Tx));
				const uint16_t PMask = RowPartialMask[size_t(Tx)];
				if (PMask != 0)
				{
					uint16_t OldPartial = 0;
					const auto PIt = T.Content.Partial.find(Index);
					if (PIt != T.Content.Partial.end()) OldPartial = PIt->second;
					PendingPartial PW;
					PW.T = &T;
					PW.Index = Index;
					PW.Value = static_cast<uint16_t>((OldPartial & ~PMask) | RowPartialValue[size_t(Tx)]);
					Partials.push_back(PW);
					RowPartialMask[size_t(Tx)] = 0;
					RowPartialValue[size_t(Tx)] = 0;
				}
				const uint8_t Bits = RowBits[size_t(Tx)];
				if (Bits == 0) continue;
				PendingWrite W;
				W.T = &T;
				W.Index = Index;
				W.Bits = Bits;
				Writes.push_back(W);
				RowBits[size_t(Tx)] = 0;
			}
		}
	}

	CleanResult CleanlinessAuthority::Impl::Apply(const CleanStroke& Stroke, const StrokeLimits& Limits)
	{
		CleanResult R;
		R.Stroke = Stroke.Id;
		const bool bAuthority = Config.bAuthority;
		auto Refuse = [&](CleanRefusal Why) {
			R.Refusal = Why;
			if (bAuthority && Why != CleanRefusal::Duplicate)
			{
				Emit(GameEventType::StrokeRefused, Stroke.Id.Player, Stroke.TimeMs, int64_t(Why), uint64_t(Stroke.Tool), &Stroke.To);
			}
			return R;
		};

		// 1. Doublon, puis forme du passage.
		if (!Stroke.Id.IsValid()) return Refuse(CleanRefusal::Malformed);
		const auto PIt = Players.find(Stroke.Id.Player);
		if (PIt != Players.end() && Stroke.Id.Seq <= PIt->second.LastSeq) return Refuse(CleanRefusal::Duplicate);
		if (Stroke.DurationMs == 0 || Stroke.WidthMm <= 0 || Stroke.WidthMm > kMaxStrokeWidthMm) return Refuse(CleanRefusal::Malformed);
		double LengthM = 0.0;
		const int Geo = ClassifyStrokeGeometry(Stroke, Limits.MaxHeadSpeedMmPerS, Limits.MaxWidthMm, LengthM);
		if (Geo == 1) return Refuse(CleanRefusal::Malformed);

		// 2. Outil, largeur, vitesse, réserve.
		const uint16_t ToolValue = static_cast<uint16_t>(Stroke.Tool);
		if (ToolValue < uint16_t(ToolId::Toothbrush) || ToolValue > uint16_t(ToolId::BackpackVacuum)) return Refuse(CleanRefusal::UnknownTool);
		if (Stroke.WidthMm > Limits.MaxWidthMm) return Refuse(CleanRefusal::TooWide);
		if (Geo == 2) return Refuse(CleanRefusal::TooFast);
		if (Limits.MaxDustG <= 0) return Refuse(CleanRefusal::ReserveFull);

		// 3. Tuiles : l'hôte charge celles des extrémités et des coins de l'empreinte.
		const double HalfWidthM = double(Stroke.WidthMm) / 2000.0;
		if (bAuthority)
		{
			// Tuiles propriétaires des extrémités et des coins. Si l'empreinte
			// chevauche plusieurs cellules, on charge aussi leurs voisines : une
			// cellule peut n'être touchée qu'en son coin, sans contenir aucun
			// coin de l'empreinte.
			MaskTileId Owners[6] = { TileIdAt(Stroke.From), TileIdAt(Stroke.To), 0, 0, 0, 0 };
			Vec3d Corners[4];
			StrokeCorners(Stroke.From, Stroke.To, HalfWidthM, Corners);
			for (int I = 0; I < 4; ++I) Owners[2 + I] = TileIdAt(Corners[I]);
			std::sort(Owners, Owners + 6);
			const int NumOwners = int(std::unique(Owners, Owners + 6) - Owners);
			for (int I = 0; I < NumOwners; ++I)
			{
				Load(Owners[I]);
				if (NumOwners > 1)
				{
					MaskTileId Around[8];
					NeighborTiles(Owners[I], Around);
					for (const MaskTileId Id : Around) Load(Id);
				}
			}
		}

		// 4. Tracé dans chaque tuile chargée sous l'empreinte, sans rien écrire.
		const int64_t HalfWidthUnits = int64_t(Stroke.WidthMm) * kSubUnitsPerTexel / (2 * int64_t(kTexelSizeMm));
		const Vec3d Mid{ 0.5 * (Stroke.From.X + Stroke.To.X), 0.5 * (Stroke.From.Y + Stroke.To.Y), 0.5 * (Stroke.From.Z + Stroke.To.Z) };
		const double Reach = 0.5 * LengthM + HalfWidthM + kTileHalfDiagM + 1.0;
		const uint64_t Stamp = ++StrokeCounter;
		Hits.clear();
		Writes.clear();
		Partials.clear();
		CurQuarters = std::clamp<int>(Config.QuartersPerPass[ToolValue], 1, kQuartersPerLayer);
		bool bEndpointInTile = false;
		for (auto& Entry : Tiles)
		{
			Tile& T = Entry.second;
			if (!PointInLoadRange(Mid, T.Geom.CenterM, Reach)) continue;
			IPoint P0, P1;
			if (!ProjectToTile(T.Geom, Stroke.From, P0) || !ProjectToTile(T.Geom, Stroke.To, P1)) continue;
			auto Inside = [](const IPoint& Pt) { return Pt.X >= 0 && Pt.Y >= 0 && Pt.X < kTileUnits && Pt.Y < kTileUnits; };
			if (Inside(P0) || Inside(P1)) bEndpointInTile = true;
			int64_t Ux = 0, Uy = 0;
			Footprint F;
			if (!StrokeDirection(T.Geom, Stroke.From, Stroke.To, Ux, Uy) || !MakeFootprint(P0, P1, Ux, Uy, HalfWidthUnits, F)) continue;
			if (T.Content.IsPacked()) MakeRaw(T.Content);
			TileHit Hit;
			Hit.T = &T;
			RasterTile(T, F, Hit);
			if (Hit.OwnedHit > 0 || Hit.NewOwned > 0) Hits.push_back(Hit);
		}
		if (!bEndpointInTile)
		{
			Writes.clear();
			Partials.clear();
			return Refuse(CleanRefusal::NotLoaded);
		}

		int64_t OwnedHit = 0;
		int64_t OwnedZoned = 0;
		int64_t NewQuarters = 0;
		for (const TileHit& H : Hits)
		{
			OwnedHit += H.OwnedHit;
			OwnedZoned += H.OwnedZoned;
			NewQuarters += H.NewQuarters;
		}
		if (OwnedHit > 0 && OwnedZoned == OwnedHit)
		{
			Writes.clear();
			Partials.clear();
			return Refuse(CleanRefusal::ForbiddenZone);
		}

		// 5. Accepté : on écrit.
		WrittenTiles.clear();
		auto Mark = [&](Tile& T, uint32_t Index)
		{
			if (T.StrokeStamp != Stamp)
			{
				T.StrokeStamp = Stamp;
				T.Revision = ++RevisionCounter;
				T.ChX0 = T.ChY0 = int32_t(kTexelsPerSide); T.ChX1 = T.ChY1 = -1;
				WrittenTiles.push_back(&T);
			}
			const int32_t X = int32_t(Index % kTexelsPerSide), Y = int32_t(Index / kTexelsPerSide);
			T.ChX0 = std::min(T.ChX0, X); T.ChX1 = std::max(T.ChX1, X);
			T.ChY0 = std::min(T.ChY0, Y); T.ChY1 = std::max(T.ChY1, Y);
		};
		for (const PendingWrite& W : Writes)
		{
			Tile& T = *W.T;
			if (!T.Content.IsRaw()) MakeRaw(T.Content);
			T.Content.Samples[W.Index] = static_cast<uint8_t>(T.Content.Samples[W.Index] | W.Bits);
			Mark(T, W.Index);
		}
		Writes.clear();
		for (const PendingPartial& W : Partials)
		{
			Tile& T = *W.T;
			if (W.Value == 0) T.Content.Partial.erase(W.Index);
			else T.Content.Partial[W.Index] = W.Value;
			Mark(T, W.Index);
		}
		Partials.clear();
		for (Tile* T : WrittenTiles) T->Changes.Add(T->Revision, T->ChX0, T->ChY0, T->ChX1, T->ChY1);

		// Aire (décision d'Adrien du 6 décembre : chaque quart rapporte sa part) :
		// quarts de couche retirés × aire d'un sous-échantillon, en quarts de cm²,
		// reste reporté d'un passage à l'autre comme la poussière. Les cellules
		// reçoivent la même aire, tuile par tuile, dans l'ordre des tuiles touchées.
		// Sans couche entamée, NewQuarters = 4 × NewOwned : même aire qu'en version 1.
		PlayerState& PS = Players[Stroke.Id.Player];
		int64_t AreaQuarters = PS.AreaRemainder;
		AreaCm2 Credited = 0;
		CellId Touched[kMaxTouchedCells * 4];
		int NumTouched = 0;
		for (const TileHit& H : Hits)
		{
			H.T->LastTouch = ++TouchCounter;
			AreaQuarters += H.NewQuarters * kSampleAreaCm2;
			const AreaCm2 Upto = AreaQuarters / kQuartersPerLayer;
			if (Upto > Credited) AddCellArea(H.T->Geom.Cell, Upto - Credited);
			Credited = Upto;
			if (H.OwnedHit > 0 && NumTouched < kMaxTouchedCells * 4) Touched[NumTouched++] = H.T->Geom.Cell;
		}
		PS.AreaRemainder = AreaQuarters % kQuartersPerLayer;
		std::sort(Touched, Touched + NumTouched);
		NumTouched = int(std::unique(Touched, Touched + NumTouched) - Touched);
		for (int I = 0; I < NumTouched && I < kMaxTouchedCells; ++I) R.TouchedCells[I] = Touched[I];
		R.NumTouchedCells = static_cast<uint8_t>(std::min(NumTouched, kMaxTouchedCells));

		R.CleanedCm2 = Credited;
		if (OwnedZoned > 0) R.Flags = static_cast<uint8_t>(R.Flags | CleanFlag_ClippedByZone);
		if (R.CleanedCm2 == 0 && NewQuarters == 0) R.Flags = static_cast<uint8_t>(R.Flags | CleanFlag_AlreadyClean);

		// 6. Poussière : quarts de couche retirés × aire d'un sous-échantillon ×
		// densité, en quarts de cm² ; reste reporté d'un passage à l'autre. Sans
		// couche entamée, NewQuarters = 4 × NewOwned : même poussière qu'en version 1.
		PS.LastSeq = Stroke.Id.Seq;
		PS.CleanedCm2 += R.CleanedCm2;
		const int64_t QuarterDivisor = Pan::Contracts::kCm2PerM2 * kQuartersPerLayer;
		const int64_t Acc = PS.DustRemainder + NewQuarters * kSampleAreaCm2 * Config.DustDensityGPerM2;
		const MassG Dust = Acc / QuarterDivisor;
		PS.DustRemainder = Acc % QuarterDivisor;
		if (Dust > Limits.MaxDustG)
		{
			// Proposition : le passage nettoie quand même ; le surplus de poussière est perdu.
			R.DustG = Limits.MaxDustG;
			R.Flags = static_cast<uint8_t>(R.Flags | CleanFlag_ClippedByReserve);
		}
		else
		{
			R.DustG = Dust;
		}

		// 7. Paliers d'équipe (hôte).
		TeamCleaned += R.CleanedCm2;
		while (NextMilestone <= kMaxMilestonePow10 && TeamCleaned >= Pow10(NextMilestone) * Pan::Contracts::kCm2PerM2)
		{
			if (bAuthority)
			{
				if (NextMilestone == 0)
				{
					Emit(GameEventType::FirstSquareMeter, Pan::Contracts::kNoPlayer, Stroke.TimeMs, TeamCleaned, 0, &Stroke.To);
				}
				else
				{
					Emit(GameEventType::CleanedAreaMilestone, Pan::Contracts::kNoPlayer, Stroke.TimeMs, TeamCleaned, uint64_t(Pow10(NextMilestone)), &Stroke.To);
				}
			}
			++NextMilestone;
		}
		return R;
	}

	// ------------------------------------------------------------------------

	CleanlinessAuthority::CleanlinessAuthority(const CleanlinessConfig& InConfig)
		: P(new Impl(InConfig))
	{
	}

	CleanlinessAuthority::~CleanlinessAuthority() = default;

	CleanResult CleanlinessAuthority::ApplyStroke(const CleanStroke& Stroke, const StrokeLimits& Limits)
	{
		return P->Apply(Stroke, Limits);
	}

	uint8_t CleanlinessAuthority::CellCleanliness(CellId Cell) const
	{
		return P->CellOctet(Cell);
	}

	bool CleanlinessAuthority::GetCellView(CellId Cell, CellView& Out) const
	{
		if (!IsCleanlinessCell(Cell)) return false;
		const CellState& C = P->CellFor(Cell);
		Out = CellView{};
		Out.Cell = Cell;
		Out.Cleanliness = OctetOf(C);
		Out.CleanedCm2 = C.CleanedCm2;
		Out.TotalCm2 = C.TotalCm2;
		return true;
	}

	void CleanlinessAuthority::SetForbiddenZones(const std::vector<ForbiddenZone>& Zones)
	{
		P->Zones = Zones;
		for (auto& Entry : P->Tiles) P->RebuildZones(Entry.second);
	}

	uint64_t CleanlinessAuthority::StateHash() const
	{
		uint64_t H = HashU64(kFnvOffset, kCleanlinessVersion);
		H = HashU64(H, uint64_t(P->TeamCleaned));
		H = HashU64(H, uint64_t(P->NextMilestone));
		for (const auto& Entry : P->Players)
		{
			H = HashU64(H, Entry.first);
			H = HashU64(H, Entry.second.LastSeq);
			H = HashU64(H, uint64_t(EncodeRemainder(Entry.second.DustRemainder)));
			H = HashU64(H, uint64_t(EncodeCleaned(Entry.second.CleanedCm2, Entry.second.AreaRemainder)));
		}
		for (const auto& Entry : P->Cells)
		{
			if (Entry.second.CleanedCm2 == 0) continue;
			H = HashU64(H, Entry.first);
			H = HashU64(H, uint64_t(Entry.second.CleanedCm2));
		}
		H = HashU64(H, MaskHash());
		for (const auto& Entry : P->Dormant)
		{
			H = HashU64(H, Entry.first);
			H = Pan::Contracts::HashBytes(Entry.second.Blob.data(), Entry.second.Blob.size(), H);
		}
		// Tuiles fondues : rien tant qu'il n'y en a pas (empreintes d'avant inchangées).
		for (const auto& Entry : P->Melted)
		{
			H = HashU64(H, Entry.first);
			H = HashU64(H, Entry.second);
		}
		return H;
	}

	void CleanlinessAuthority::TilesNear(const Vec3d& Where, double RadiusM, std::vector<MaskTileId>& Out) const
	{
		Out.clear();
		for (const auto& Entry : P->Tiles)
		{
			if (PointInLoadRange(Where, Entry.second.Geom.CenterM, RadiusM + kTileHalfDiagM)) Out.push_back(Entry.first);
		}
	}

	bool CleanlinessAuthority::GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end()) return false;
		Out = It->second.Geom.Frame;
		return true;
	}

	bool CleanlinessAuthority::TileChangedSince(MaskTileId Tile, uint32_t Since, int32_t& X0, int32_t& Y0, int32_t& X1, int32_t& Y1) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end()) return false;
		return It->second.Changes.Since(Since, X0, Y0, X1, Y1);
	}

	uint32_t CleanlinessAuthority::TileRevision(MaskTileId Tile) const
	{
		const auto It = P->Tiles.find(Tile);
		return It == P->Tiles.end() ? 0u : It->second.Revision;
	}

	bool CleanlinessAuthority::CopyTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint8_t* Out) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end() || !Out) return false;
		if (uint64_t(X0) + W > kTexelsPerSide || uint64_t(Y0) + H > kTexelsPerSide) return false;
		const TileContent& C = It->second.Content;
		const uint8_t* Base = C.Samples.data();
		if (C.IsPacked())
		{
			Unpack(C, P->CopyScratch);
			Base = P->CopyScratch.data();
		}
		for (uint32_t Y = 0; Y < H; ++Y)
		{
			uint8_t* Dst = Out + size_t(Y) * W;
			if (C.IsUniform())
			{
				std::fill(Dst, Dst + W, CoverageOfBits(C.Uniform));
				continue;
			}
			const uint8_t* Src = Base + size_t(Y0 + Y) * kTexelsPerSide + X0;
			for (uint32_t X = 0; X < W; ++X) Dst[X] = CoverageOfBits(Src[X]);
		}
		return true;
	}

	bool CleanlinessAuthority::ExportTile(MaskTileId Tile, std::vector<uint8_t>& Out) const
	{
		Out.clear();
		const auto It = P->Tiles.find(Tile);
		if (It != P->Tiles.end())
		{
			EncodeTile(Tile, It->second.Revision, It->second.Content, Out);
			return true;
		}
		const auto D = P->Dormant.find(Tile);
		if (D != P->Dormant.end())
		{
			Out = D->second.Blob;
			return true;
		}
		return false;
	}

	bool CleanlinessAuthority::ImportTile(const std::vector<uint8_t>& Data)
	{
		ByteReader In(Data.data(), Data.size());
		MaskTileId Id = 0;
		uint32_t Rev = 0;
		TileContent Content;
		if (!DecodeTile(In, Id, Rev, Content) || !In.AtEnd()) return false;
		auto It = P->Tiles.find(Id);
		if (It == P->Tiles.end())
		{
			TileGeom Geom;
			if (!BuildTileGeom(Id, Geom)) return false;
			const auto D = P->Dormant.find(Id);
			if (D != P->Dormant.end())
			{
				P->DormantBytes -= D->second.Blob.size();
				P->Dormant.erase(D);
			}
			P->Melted.erase(Id);
			Tile T;
			T.Geom = Geom;
			P->RebuildZones(T);
			It = P->Tiles.emplace(Id, std::move(T)).first;
		}
		It->second.Content = std::move(Content);
		It->second.Revision = ++P->RevisionCounter;
		It->second.Changes.Reset(It->second.Revision);
		return true;
	}

	void CleanlinessAuthority::UpdateResidency(const std::vector<Vec3d>& Focus)
	{
		// Chaque point garde la position de son dernier balayage : un joueur qui
		// marche est rebalayé tous les 8 m (et non jamais, si on comparait à la
		// trame précédente). Correctif du fil coop à 8 (PR 20), 6 décembre 2026.
		const size_t Known = P->LastScan.size();
		P->LastScan.resize(Focus.size());
		for (size_t I = 0; I < Focus.size(); ++I)
		{
			if (!IsFiniteVec(Focus[I])) continue;
			const bool bMoved = I >= Known || !IsFiniteVec(P->LastScan[I])
				|| Distance(OnReferenceSphere(Focus[I]), OnReferenceSphere(P->LastScan[I])) > kRescanDistanceM;
			if (!bMoved) continue;
			P->Scan(Focus[I]);
			P->LastScan[I] = Focus[I];
		}

		for (auto It = P->Tiles.begin(); It != P->Tiles.end();)
		{
			bool bKeep = false;
			for (const Vec3d& F : Focus)
			{
				if (IsFiniteVec(F) && PointInLoadRange(F, It->second.Geom.CenterM, P->Config.UnloadRadiusM))
				{
					bKeep = true;
					break;
				}
			}
			auto Next = std::next(It);
			if (!bKeep) P->Unload(It);
			It = Next;
		}

		// Les tuiles brutes loin de tout joueur se compressent en mémoire : le
		// rendu les a déjà, et un passage qui y revient les décompresse.
		for (auto& Entry : P->Tiles)
		{
			if (!Entry.second.Content.IsRaw()) continue;
			bool bHot = false;
			for (const Vec3d& F : Focus)
			{
				if (IsFiniteVec(F) && PointInLoadRange(F, Entry.second.Geom.CenterM, P->Config.HotRadiusM + kTileHalfDiagM))
				{
					bHot = true;
					break;
				}
			}
			if (!bHot) Pack(Entry.second.Content);
		}
	}

	bool CleanlinessAuthority::LoadTile(MaskTileId Tile)
	{
		return P->Load(Tile) != nullptr;
	}

	bool CleanlinessAuthority::IsTileLoaded(MaskTileId Tile) const
	{
		return P->Tiles.count(Tile) != 0;
	}

	MaskTileId CleanlinessAuthority::TileIdAt(const Vec3d& Where)
	{
		return Pan::Contracts::CellIdAt(Where, kTileLevel);
	}

	CellId CleanlinessAuthority::CellOfTile(MaskTileId Tile)
	{
		int Face = 0, Level = 0;
		uint32_t I = 0, J = 0;
		PanGround::CubeSphere::DecodeCellId(Tile, Face, Level, I, J);
		if (Level != kTileLevel) return kNoCell;
		const int Shift = kTileLevel - Pan::Contracts::kCleanlinessCellLevel;
		return PanGround::CubeSphere::MakeCellId(Face, Pan::Contracts::kCleanlinessCellLevel, I >> Shift, J >> Shift);
	}

	bool CleanlinessAuthority::ComputeTileFrame(MaskTileId Tile, MaskTileFrame& Out)
	{
		TileGeom Geom;
		if (!BuildTileGeom(Tile, Geom)) return false;
		Out = Geom.Frame;
		return true;
	}

	bool CleanlinessAuthority::WorldToTexel(const MaskTileFrame& Frame, const Vec3d& Where, double& OutX, double& OutY)
	{
		return WorldToTexelImpl(Frame, Where, OutX, OutY);
	}

	void CleanlinessAuthority::TakeCellDeltas(std::vector<CellDelta>& Out)
	{
		Out.clear();
		for (const auto& Entry : P->PendingDeltas)
		{
			if (Entry.second == 0) continue;
			CellDelta D;
			D.Cell = Entry.first;
			D.DeltaCm2 = Entry.second;
			D.CleanedCm2 = P->CellFor(Entry.first).CleanedCm2;
			Out.push_back(D);
		}
		P->PendingDeltas.clear();
	}

	void CleanlinessAuthority::SetCellCleaned(CellId Cell, AreaCm2 CleanedCm2)
	{
		if (!IsCleanlinessCell(Cell)) return;
		CellState& C = P->CellFor(Cell);
		AreaCm2 V = CleanedCm2 < 0 ? 0 : CleanedCm2;
		if (C.TotalCm2 > 0 && V > C.TotalCm2) V = C.TotalCm2;
		C.CleanedCm2 = V;
	}

	AreaCm2 CleanlinessAuthority::TeamCleanedCm2() const
	{
		return P->TeamCleaned;
	}

	AreaCm2 CleanlinessAuthority::PlayerCleanedCm2(PlayerId Player) const
	{
		const auto It = P->Players.find(Player);
		return It == P->Players.end() ? 0 : It->second.CleanedCm2;
	}

	void CleanlinessAuthority::SetEventSink(IGameEventSink* Sink)
	{
		P->Sink = Sink;
	}

	void CleanlinessAuthority::SetDustDensity(MassG GPerM2)
	{
		P->Config.DustDensityGPerM2 = GPerM2 < 0 ? 0 : GPerM2;
	}

	void CleanlinessAuthority::SetQuartersPerPass(ToolId Tool, int Quarters)
	{
		const int V = int(Tool);
		if (V < 1 || V > kMaxToolValue) return;
		P->Config.QuartersPerPass[V] = static_cast<uint8_t>(std::clamp(Quarters, 1, kQuartersPerLayer));
	}

	size_t CleanlinessAuthority::PartialTexelCount() const
	{
		size_t N = 0;
		for (const auto& Entry : P->Tiles) N += Entry.second.Content.Partial.size();
		return N;
	}

	bool CleanlinessAuthority::CopyRemovalTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint8_t* Out) const
	{
		const auto It = P->Tiles.find(Tile);
		if (It == P->Tiles.end() || !Out) return false;
		if (uint64_t(X0) + W > kTexelsPerSide || uint64_t(Y0) + H > kTexelsPerSide) return false;
		const TileContent& C = It->second.Content;
		const uint8_t* Base = C.Samples.data();
		if (C.IsPacked())
		{
			Unpack(C, P->CopyScratch);
			Base = P->CopyScratch.data();
		}
		const std::map<uint32_t, uint16_t>& Partial = C.Partial;
		for (uint32_t Y = 0; Y < H; ++Y)
		{
			uint8_t* Dst = Out + size_t(Y) * W * 2;
			const size_t Row = size_t(Y0 + Y) * kTexelsPerSide;
			auto PIt = Partial.empty() ? Partial.end() : Partial.lower_bound(static_cast<uint32_t>(Row + X0));
			for (uint32_t X = 0; X < W; ++X)
			{
				const uint32_t Index = static_cast<uint32_t>(Row + X0 + X);
				const uint8_t Full = C.IsUniform() ? C.Uniform : Base[Index];
				uint16_t Part = 0;
				while (PIt != Partial.end() && PIt->first < Index) ++PIt;
				if (PIt != Partial.end() && PIt->first == Index) Part = PIt->second;
				int Touched = 0;
				int Quarters = 0;
				for (int K = 0; K < kSamplesPerTexel; ++K)
				{
					if ((Full >> K) & 1u)
					{
						++Touched;
						Quarters += kQuartersPerLayer;
					}
					else if (const int Q = PartialQuarters(Part, K))
					{
						++Touched;
						Quarters += Q;
					}
				}
				Dst[2 * X] = static_cast<uint8_t>((Touched * 255 + kSamplesPerTexel / 2) / kSamplesPerTexel);  // comme CoverageOfBits
				Dst[2 * X + 1] = Touched == 0 ? uint8_t(0) : static_cast<uint8_t>((Quarters * 255 + Touched * 2) / (Touched * kQuartersPerLayer));
			}
		}
		return true;
	}

	MaskMemoryStats CleanlinessAuthority::GetMemoryStats() const
	{
		MaskMemoryStats S;
		S.LoadedTiles = P->Tiles.size();
		for (const auto& Entry : P->Tiles)
		{
			const TileContent& C = Entry.second.Content;
			if (C.IsRaw())
			{
				++S.RawTiles;
				S.RawBytes += ContentBytes(C);
			}
			else if (C.IsPacked())
			{
				++S.PackedTiles;
				S.PackedBytes += ContentBytes(C);
			}
		}
		S.DormantTiles = P->Dormant.size();
		S.DormantBytes = P->DormantBytes;
		S.MeltedTiles = P->Melted.size();
		return S;
	}

	uint64_t CleanlinessAuthority::MaskHash() const
	{
		// Une tuile chargée mais toute sale vaut une tuile absente : charger ne
		// change pas l'empreinte (un passage refusé ne change rien).
		uint64_t H = kFnvOffset;
		for (const auto& Entry : P->Tiles)
		{
			if (!HasCleanSample(Entry.second.Content)) continue;
			H = HashU64(H, Entry.first);
			H = HashU64(H, ContentHash(Entry.second.Content));
		}
		return H;
	}

	uint64_t CleanlinessAuthority::TileHash(MaskTileId Tile) const
	{
		const auto It = P->Tiles.find(Tile);
		return It == P->Tiles.end() ? 0 : ContentHash(It->second.Content);
	}

	void CleanlinessAuthority::SaveState(std::vector<uint8_t>& Out) const
	{
		Out.clear();
		ByteWriter W(Out);
		for (const char C : kSaveMagic) W.U8(static_cast<uint8_t>(C));
		W.U32(kCleanlinessVersion);
		W.I64(P->TeamCleaned);
		W.U32(static_cast<uint32_t>(P->NextMilestone));
		W.U64(P->TouchCounter);

		W.VarU(P->Players.size());
		for (const auto& Entry : P->Players)
		{
			W.U32(Entry.first);
			W.U32(Entry.second.LastSeq);
			W.I64(EncodeRemainder(Entry.second.DustRemainder));
			W.I64(EncodeCleaned(Entry.second.CleanedCm2, Entry.second.AreaRemainder));
		}

		size_t NumCells = 0;
		for (const auto& Entry : P->Cells)
		{
			if (Entry.second.CleanedCm2 != 0) ++NumCells;
		}
		W.VarU(NumCells);
		for (const auto& Entry : P->Cells)
		{
			if (Entry.second.CleanedCm2 == 0) continue;
			W.U64(Entry.first);
			W.I64(Entry.second.CleanedCm2);
		}

		// Tuiles chargées et au repos, par identifiant croissant.
		std::map<MaskTileId, std::pair<uint64_t, std::vector<uint8_t>>> All;
		for (const auto& Entry : P->Dormant) All[Entry.first] = { Entry.second.LastTouch, Entry.second.Blob };
		for (const auto& Entry : P->Tiles)
		{
			if (!HasCleanSample(Entry.second.Content)) continue;
			std::vector<uint8_t> Blob;
			EncodeTile(Entry.first, 0, Entry.second.Content, Blob);
			All[Entry.first] = { Entry.second.LastTouch, std::move(Blob) };
		}
		W.VarU(All.size());
		for (const auto& Entry : All)
		{
			W.U64(Entry.second.first);
			W.VarU(Entry.second.second.size());
			W.Bytes(Entry.second.second.data(), Entry.second.second.size());
		}
		// Tuiles fondues, en option (15 décembre 2026) : section absente quand il
		// n'y en a pas, pour garder les octets des sauvegardes d'avant ; une
		// sauvegarde d'avant (sans section) se relit telle quelle.
		if (!P->Melted.empty())
		{
			W.VarU(P->Melted.size());
			for (const auto& Entry : P->Melted)
			{
				W.U64(Entry.first);
				W.U32(Entry.second);
			}
		}
		W.U64(Pan::Contracts::HashBytes(Out.data(), Out.size()));
	}

	bool CleanlinessAuthority::LoadState(const std::vector<uint8_t>& Data)
	{
		if (Data.size() < 8) return false;
		const size_t BodySize = Data.size() - 8;
		{
			ByteReader Tail(Data.data() + BodySize, 8);
			if (Tail.U64() != Pan::Contracts::HashBytes(Data.data(), BodySize)) return false;
		}
		ByteReader In(Data.data(), BodySize);
		for (const char C : kSaveMagic)
		{
			if (In.U8() != static_cast<uint8_t>(C)) return false;
		}
		if (In.U32() != kCleanlinessVersion) return false;
		const AreaCm2 Team = In.I64();
		const uint32_t Milestone = In.U32();
		const uint64_t Touch = In.U64();

		std::map<PlayerId, PlayerState> Players;
		const uint64_t NumPlayers = In.VarU();
		for (uint64_t I = 0; I < NumPlayers && In.Ok(); ++I)
		{
			const PlayerId Id = In.U32();
			PlayerState S;
			S.LastSeq = In.U32();
			S.DustRemainder = DecodeRemainder(In.I64());
			DecodeCleaned(In.I64(), S.CleanedCm2, S.AreaRemainder);
			Players[Id] = S;
		}
		std::map<CellId, CellState> Cells;
		const uint64_t NumCells = In.VarU();
		for (uint64_t I = 0; I < NumCells && In.Ok(); ++I)
		{
			const CellId Id = In.U64();
			if (!IsCleanlinessCell(Id)) return false;
			CellState S;
			S.CleanedCm2 = In.I64();
			S.TotalCm2 = CellTotalCm2(Id);
			Cells[Id] = S;
		}
		std::map<MaskTileId, DormantTile> Dormant;
		size_t DormantBytes = 0;
		const uint64_t NumTiles = In.VarU();
		for (uint64_t I = 0; I < NumTiles && In.Ok(); ++I)
		{
			DormantTile D;
			D.LastTouch = In.U64();
			const uint64_t Size = In.VarU();
			const uint8_t* Bytes = In.Bytes(static_cast<size_t>(Size));
			if (!Bytes) return false;
			D.Blob.assign(Bytes, Bytes + Size);
			ByteReader Check(D.Blob.data(), D.Blob.size());
			MaskTileId Id = 0;
			uint32_t Rev = 0;
			TileContent Content;
			if (!DecodeTile(Check, Id, Rev, Content) || !Check.AtEnd()) return false;
			DormantBytes += D.Blob.size();
			Dormant[Id] = std::move(D);
		}
		std::map<MaskTileId, uint32_t> Melted;
		if (In.Ok() && !In.AtEnd())
		{
			const uint64_t NumMelted = In.VarU();
			if (NumMelted == 0) return false;  // section écrite seulement si non vide
			for (uint64_t I = 0; I < NumMelted && In.Ok(); ++I)
			{
				const MaskTileId Id = In.U64();
				const uint32_t Share = In.U32();
				TileGeom Geom;
				if (!In.Ok() || Share == 0 || Share > kMeltedShareOne || !BuildTileGeom(Id, Geom) || Dormant.count(Id) != 0) return false;
				if (!Melted.emplace(Id, Share).second) return false;
			}
		}
		if (!In.Ok() || !In.AtEnd() || Milestone > uint32_t(kMaxMilestonePow10 + 1)) return false;

		P->Tiles.clear();
		P->Dormant = std::move(Dormant);
		P->DormantBytes = DormantBytes;
		P->Melted = std::move(Melted);
		P->Players = std::move(Players);
		P->Cells = std::move(Cells);
		P->PendingDeltas.clear();
		P->TeamCleaned = Team;
		P->NextMilestone = int(Milestone);
		P->TouchCounter = Touch;
		P->LastScan.clear();
		return true;
	}

	// ------------------------------------------------------------------------

	void CellEntryTracker::Update(PlayerId Player, const Vec3d& Where, GameTimeMs TimeMs, const ICleanAuthority& Authority, IGameEventSink* Sink)
	{
		if (!IsFiniteVec(Where)) return;
		const CellId Cell = Pan::Contracts::CellIdAt(Where);
		auto It = LastCell.find(Player);
		if (It != LastCell.end() && It->second == Cell) return;
		LastCell[Player] = Cell;
		if (!Sink) return;
		GameEvent E;
		E.Type = GameEventType::CellEntered;
		E.Player = Player;
		E.TimeMs = TimeMs;
		E.Value = Authority.CellCleanliness(Cell);
		E.Ref = Cell;
		E.bHasWhere = true;
		E.Where = Where;
		Sink->OnGameEvent(E);
	}

	void CellEntryTracker::Forget(PlayerId Player)
	{
		LastCell.erase(Player);
	}
}

PAN_FP_STRICT_END
