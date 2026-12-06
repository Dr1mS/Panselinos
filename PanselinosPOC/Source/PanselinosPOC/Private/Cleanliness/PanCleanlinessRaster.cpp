// Pansélinos - Propreté (lot E0-1)
// Tracé entier des passages, intervalles par ligne de sous-échantillons, et
// codage des instantanés de tuile. Aucun flottant dans ce fichier.
#include "PanCleanlinessDetail.h"

#include <algorithm>

namespace Pan::Cleanliness::Detail
{
	namespace
	{
		struct BitTables
		{
			uint8_t Count[256];
			uint8_t Coverage[256];
			constexpr BitTables() : Count(), Coverage()
			{
				for (int B = 0; B < 256; ++B)
				{
					int C = 0;
					for (int K = 0; K < 8; ++K) C += (B >> K) & 1;
					Count[B] = static_cast<uint8_t>(C);
					Coverage[B] = static_cast<uint8_t>((C * 255 + kSamplesPerTexel / 2) / kSamplesPerTexel);
				}
			}
		};
		constexpr BitTables kBitTables;

		constexpr char kTileMagic[4] = { 'P', 'C', 'M', 'T' };
	}

	uint8_t CoverageOfBits(uint8_t Bits) { return kBitTables.Coverage[Bits]; }
	int PopCount8(uint8_t Bits) { return kBitTables.Count[Bits]; }

	uint64_t ISqrt(uint64_t V)
	{
		uint64_t R = 0;
		uint64_t Bit = uint64_t(1) << 62;
		while (Bit > V) Bit >>= 2;
		while (Bit != 0)
		{
			if (V >= R + Bit)
			{
				V -= R + Bit;
				R = (R >> 1) + Bit;
			}
			else
			{
				R >>= 1;
			}
			Bit >>= 2;
		}
		return R;
	}

	void Constrain(IRange& Range, int64_t A, int64_t C, bool bStrict)
	{
		if (Range.IsEmpty()) return;
		if (A == 0)
		{
			const bool bOk = bStrict ? (C > 0) : (C >= 0);
			if (!bOk)
			{
				Range.Lo = 1;
				Range.Hi = 0;
			}
			return;
		}
		if (A > 0)
		{
			// x >= -C / A (strict : x > -C / A).
			const int64_t Bound = bStrict ? FloorDiv(-C, A) + 1 : CeilDiv(-C, A);
			if (Bound > Range.Lo) Range.Lo = Bound;
		}
		else
		{
			// x <= C / -A (strict : x < C / -A).
			const int64_t NA = -A;
			const int64_t Bound = bStrict ? CeilDiv(C, NA) - 1 : FloorDiv(C, NA);
			if (Bound < Range.Hi) Range.Hi = Bound;
		}
	}

	IRange QuadRowRange(const IPoint (&Quad)[4], int64_t Y)
	{
		// Bords t0 et s0 compris, s1 et t1 exclus : deux cellules voisines d'une
		// même face ne comptent pas deux fois le même point de leur bord commun.
		static constexpr bool kStrictEdge[4] = { false, true, true, false };
		IRange R{ -kUnbounded, kUnbounded };
		for (int I = 0; I < 4; ++I)
		{
			const IPoint& A = Quad[I];
			const IPoint& B = Quad[(I + 1) & 3];
			const int64_t Ex = B.X - A.X;
			const int64_t Ey = B.Y - A.Y;
			// (B - A) × (Q - A) >= 0 : Q à gauche de l'arête (sens direct).
			Constrain(R, -Ey, Ex * (Y - A.Y) + Ey * A.X, kStrictEdge[I]);
		}
		return R;
	}

	void ZoneRowRanges(const TileZone& Zone, int64_t Y, std::vector<IRange>& Out)
	{
		if (Y < Zone.MinY || Y > Zone.MaxY) return;
		if (Zone.Shape == ZoneShape::Circle)
		{
			const int64_t Dy = Y - Zone.Center.Y;
			const uint64_t Dy2 = uint64_t(Dy) * uint64_t(Dy);
			if (Dy2 > Zone.Radius2) return;
			const int64_t W = static_cast<int64_t>(ISqrt(Zone.Radius2 - Dy2));
			Out.push_back(IRange{ Zone.Center.X - W, Zone.Center.X + W });
			return;
		}
		// Polygone, règle pair-impair (comme ZoneContains des contrats) : le point
		// est dedans si un nombre impair d'arêtes coupent sa ligne à sa droite.
		int64_t T[Pan::Contracts::kMaxZoneVertices];
		int N = 0;
		for (int I = 0, J = Zone.NumVertices - 1; I < Zone.NumVertices; J = I++)
		{
			const IPoint& A = Zone.Vertices[I];
			const IPoint& B = Zone.Vertices[J];
			if ((A.Y > Y) != (B.Y > Y))
			{
				// x < A.X + (Y - A.Y)(B.X - A.X) / (B.Y - A.Y)  <=>  x < seuil entier.
				T[N++] = A.X + CeilDiv((Y - A.Y) * (B.X - A.X), B.Y - A.Y);
			}
		}
		std::sort(T, T + N);
		for (int M = 0; M + 1 < N; M += 2)
		{
			if (T[M] <= T[M + 1] - 1) Out.push_back(IRange{ T[M], T[M + 1] - 1 });
		}
	}

	bool MakeFootprint(const IPoint& P0, const IPoint& P1, int64_t Ux, int64_t Uy, int64_t HalfWidthUnits, Footprint& Out)
	{
		const int64_t Dx = P1.X - P0.X;
		const int64_t Dy = P1.Y - P0.Y;
		// Bornes du calcul entier (passages déjà limités à 4 m × 10 m).
		constexpr int64_t kMaxSpan = int64_t(1) << 16;
		if (Dx > kMaxSpan || Dx < -kMaxSpan || Dy > kMaxSpan || Dy < -kMaxSpan) return false;
		if (HalfWidthUnits <= 0 || HalfWidthUnits > kMaxSpan) return false;
		if (Ux > kDirScale || Ux < -kDirScale || Uy > kDirScale || Uy < -kDirScale || (Ux == 0 && Uy == 0)) return false;
		const int64_t AlongEnd = Dx * Ux + Dy * Uy;
		if (AlongEnd <= 0) return false;
		Out.P0 = P0;
		Out.P1 = P1;
		Out.Ux = Ux;
		Out.Uy = Uy;
		Out.AlongEnd = AlongEnd;
		Out.HalfWidth = HalfWidthUnits;
		Out.PerpMax = HalfWidthUnits * kDirScale;
		return true;
	}

	IRange FootprintRowRange(const Footprint& F, int64_t Y)
	{
		const int64_t Yr = Y - F.P0.Y;
		IRange R{ -kUnbounded, kUnbounded };
		// 0 <= (Q - P0)·u
		Constrain(R, F.Ux, -F.Ux * F.P0.X + F.Uy * Yr, false);
		// (Q - P0)·u < (P1 - P0)·u
		Constrain(R, -F.Ux, F.AlongEnd + F.Ux * F.P0.X - F.Uy * Yr, true);
		// -PerpMax <= (Q - P0) × u = (x - P0.X)·Uy - Yr·Ux <= PerpMax
		Constrain(R, F.Uy, -F.Uy * F.P0.X - Yr * F.Ux + F.PerpMax, false);
		Constrain(R, -F.Uy, F.Uy * F.P0.X + Yr * F.Ux + F.PerpMax, false);
		return R;
	}

	// ------------------------------------------------------------------------
	// Contenus et instantanés.
	// ------------------------------------------------------------------------

	namespace
	{
		bool AllEqual(const std::vector<uint8_t>& Bytes)
		{
			for (const uint8_t V : Bytes)
			{
				if (V != Bytes[0]) return false;
			}
			return true;
		}

		/** Plages (longueur, octet) : un sol propre par bandes se compresse très bien. */
		void WriteRuns(const uint8_t* Bytes, size_t N, ByteWriter& W)
		{
			size_t I = 0;
			while (I < N)
			{
				const uint8_t V = Bytes[I];
				size_t J = I + 1;
				while (J < N && Bytes[J] == V) ++J;
				W.VarU(J - I);
				W.U8(V);
				I = J;
			}
		}

		/** Parcourt les plages de Packed : Fn(longueur, octet). Faux si mal formé. */
		template <typename FnType>
		bool ForEachRun(const std::vector<uint8_t>& Packed, FnType&& Fn)
		{
			ByteReader In(Packed.data(), Packed.size());
			size_t Filled = 0;
			while (Filled < kTileBytes)
			{
				const uint64_t Run = In.VarU();
				const uint8_t V = In.U8();
				if (!In.Ok() || Run == 0 || Run > kTileBytes - Filled) return false;
				Fn(static_cast<size_t>(Run), V);
				Filled += static_cast<size_t>(Run);
			}
			return In.AtEnd();
		}

		uint64_t HashRepeated(uint64_t Hash, uint8_t V, size_t Count)
		{
			for (size_t I = 0; I < Count; ++I)
			{
				Hash ^= uint64_t(V);
				Hash *= Pan::Contracts::kFnvPrime;
			}
			return Hash;
		}
	}

	static uint64_t SamplesHash(const TileContent& Content)
	{
		using Pan::Contracts::HashU64;
		using Pan::Contracts::kFnvOffset;
		const uint64_t RawSeed = HashU64(kFnvOffset, 2);
		if (Content.IsRaw())
		{
			if (AllEqual(Content.Samples)) return HashU64(HashU64(kFnvOffset, 1), Content.Samples[0]);
			return Pan::Contracts::HashBytes(Content.Samples.data(), Content.Samples.size(), RawSeed);
		}
		if (Content.IsPacked())
		{
			// Une forme compressée n'est jamais uniforme (Pack la rend uniforme).
			uint64_t H = RawSeed;
			ForEachRun(Content.Packed, [&H](size_t Run, uint8_t V) { H = HashRepeated(H, V, Run); });
			return H;
		}
		return HashU64(HashU64(kFnvOffset, 1), Content.Uniform);
	}

	uint64_t ContentHash(const TileContent& Content)
	{
		uint64_t H = SamplesHash(Content);
		if (Content.Partial.empty()) return H;  // version 1 : même empreinte qu'avant la couche entamée
		H = Pan::Contracts::HashU64(H, 0x5041525449414Cull);  // « PARTIAL »
		for (const auto& Entry : Content.Partial)
		{
			H = Pan::Contracts::HashU64(H, Entry.first);
			H = Pan::Contracts::HashU64(H, Entry.second);
		}
		return H;
	}

	void Compact(TileContent& Content)
	{
		if (Content.IsRaw() && AllEqual(Content.Samples))
		{
			Content.Uniform = Content.Samples[0];
			std::vector<uint8_t>().swap(Content.Samples);
		}
	}

	void Pack(TileContent& Content)
	{
		if (!Content.IsRaw()) return;
		Compact(Content);
		if (!Content.IsRaw()) return;
		std::vector<uint8_t> Runs;
		ByteWriter W(Runs);
		WriteRuns(Content.Samples.data(), Content.Samples.size(), W);
		Runs.shrink_to_fit();
		Content.Packed = std::move(Runs);
		std::vector<uint8_t>().swap(Content.Samples);
	}

	void Unpack(const TileContent& Content, std::vector<uint8_t>& Out)
	{
		if (Content.IsRaw())
		{
			Out = Content.Samples;
			return;
		}
		if (Content.IsPacked())
		{
			Out.clear();
			Out.reserve(kTileBytes);
			ForEachRun(Content.Packed, [&Out](size_t Run, uint8_t V) { Out.insert(Out.end(), Run, V); });
			Out.resize(kTileBytes, uint8_t(0));
			return;
		}
		Out.assign(kTileBytes, Content.Uniform);
	}

	void MakeRaw(TileContent& Content)
	{
		if (Content.IsRaw()) return;
		std::vector<uint8_t> Raw;
		Unpack(Content, Raw);
		Content.Samples = std::move(Raw);
		std::vector<uint8_t>().swap(Content.Packed);
	}

	bool HasCleanSample(const TileContent& Content)
	{
		if (!Content.Partial.empty()) return true;
		if (Content.IsPacked()) return true;  // non uniforme : au moins un octet non nul
		if (Content.IsUniform()) return Content.Uniform != 0;
		for (const uint8_t V : Content.Samples)
		{
			if (V != 0) return true;
		}
		return false;
	}

	size_t ContentBytes(const TileContent& Content)
	{
		// Nœud d'arbre : ~48 octets par texel entamé (ordre de grandeur, pour les budgets).
		return Content.Samples.capacity() + Content.Packed.capacity() + Content.Partial.size() * 48;
	}

	void EncodeTile(MaskTileId Tile, uint32_t Revision, const TileContent& Content, std::vector<uint8_t>& Out)
	{
		const size_t Start = Out.size();
		ByteWriter W(Out);
		for (const char C : kTileMagic) W.U8(static_cast<uint8_t>(C));
		W.U8(Content.Partial.empty() ? static_cast<uint8_t>(kCleanlinessVersion) : kTileVersionPartial);
		W.U8(static_cast<uint8_t>(kSamplesPerTexel));
		W.U16(static_cast<uint16_t>(kTexelsPerSide));
		W.U64(Tile);
		W.U32(Revision);
		if (Content.IsRaw())
		{
			WriteRuns(Content.Samples.data(), Content.Samples.size(), W);
		}
		else if (Content.IsPacked())
		{
			W.Bytes(Content.Packed.data(), Content.Packed.size());
		}
		else
		{
			W.VarU(kTileBytes);
			W.U8(Content.Uniform);
		}
		if (!Content.Partial.empty())
		{
			// Couche entamée : nombre d'entrées, puis (écart d'indice, 2 bits par sous-échantillon).
			W.VarU(Content.Partial.size());
			uint32_t Prev = 0;
			for (const auto& Entry : Content.Partial)
			{
				W.VarU(Entry.first - Prev);
				W.U16(Entry.second);
				Prev = Entry.first;
			}
		}
		// Empreinte des octets bruts, chaînée sur tout l'instantané (en-tête compris).
		W.U64(Pan::Contracts::HashBytes(Out.data() + Start, Out.size() - Start, ContentHash(Content)));
	}

	bool DecodeTile(ByteReader& In, MaskTileId& OutTile, uint32_t& OutRevision, TileContent& OutContent)
	{
		const size_t Start = In.Pos();
		for (const char C : kTileMagic)
		{
			if (In.U8() != static_cast<uint8_t>(C)) return false;
		}
		const uint8_t Version = In.U8();
		if (Version != kCleanlinessVersion && Version != kTileVersionPartial) return false;
		if (In.U8() != kSamplesPerTexel) return false;
		if (In.U16() != kTexelsPerSide) return false;
		const MaskTileId Tile = In.U64();
		const uint32_t Revision = In.U32();
		if (!In.Ok()) return false;

		// Plages : on les vérifie en les lisant, puis on les garde telles quelles.
		const size_t RunsStart = In.Pos();
		size_t Filled = 0;
		size_t NumRuns = 0;
		uint8_t First = 0;
		while (Filled < kTileBytes)
		{
			const uint64_t Run = In.VarU();
			const uint8_t V = In.U8();
			if (!In.Ok() || Run == 0 || Run > kTileBytes - Filled) return false;
			if (NumRuns == 0) First = V;
			++NumRuns;
			Filled += static_cast<size_t>(Run);
		}
		const size_t RunsEnd = In.Pos();
		TileContent Content;
		if (Version == kTileVersionPartial)
		{
			const uint64_t Count = In.VarU();
			if (!In.Ok() || Count == 0 || Count > kTileBytes) return false;
			uint64_t Index = 0;
			for (uint64_t I = 0; I < Count; ++I)
			{
				const uint64_t Delta = In.VarU();
				const uint16_t V = In.U16();
				if (!In.Ok() || (I > 0 && Delta == 0) || V == 0) return false;
				Index += Delta;
				if (Index >= kTileBytes) return false;
				Content.Partial.emplace_hint(Content.Partial.end(), static_cast<uint32_t>(Index), V);
			}
		}
		const size_t BodyEnd = In.Pos();
		const uint64_t Hash = In.U64();
		if (!In.Ok()) return false;

		if (NumRuns == 1)
		{
			Content.Uniform = First;
		}
		else
		{
			Content.Packed.assign(In.Base() + RunsStart, In.Base() + RunsEnd);
		}
		if (Hash != Pan::Contracts::HashBytes(In.Base() + Start, BodyEnd - Start, ContentHash(Content))) return false;
		OutTile = Tile;
		OutRevision = Revision;
		OutContent = std::move(Content);
		return true;
	}
}
