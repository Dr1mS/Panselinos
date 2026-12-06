// Pansélinos - Coop à 8 joueurs sur 2 hôtes : carte des zones. Voir Public/Zones/PanZoneMap.h.
#include "Zones/PanZoneMap.h"

#include "Cleanliness/PanCleanliness.h"
#include "Coop/PanCoopProtocol.h"
#include "GroundPatch/PanCubeSphere.h"

namespace Pan::Zones
{
	using Pan::Coop::ByteReader;
	using Pan::Coop::ByteWriter;

	namespace
	{
		constexpr uint8_t kMagic[4] = { 'P', 'Z', 'M', '1' };
	}

	void ZoneMap::Assign(CellId Cell, HostId Host)
	{
		Lease& L = Overrides[Cell];
		L.Host = Host;
		++L.Epoch;
		++Version;
	}

	HostId ZoneMap::OwnerOfCell(CellId Cell) const
	{
		const auto It = Overrides.find(Cell);
		if (It != Overrides.end()) return It->second.Host;
		if (Rule.bEnabled)
		{
			int Face = 0, Level = 0;
			uint32_t I = 0, J = 0;
			PanGround::CubeSphere::DecodeCellId(Cell, Face, Level, I, J);
			if (Level == Pan::Contracts::kCleanlinessCellLevel && Face == Rule.Face)
			{
				const uint32_t K = Rule.bAlongI ? I : J;
				return K < Rule.Threshold ? Rule.HostLow : Rule.HostHigh;
			}
		}
		return DefaultHost;
	}

	uint32_t ZoneMap::LeaseOf(CellId Cell) const
	{
		const auto It = Overrides.find(Cell);
		return It == Overrides.end() ? 0 : It->second.Epoch;
	}

	HostId ZoneMap::OwnerOfTile(MaskTileId Tile) const
	{
		return OwnerOfCell(Pan::Cleanliness::CleanlinessAuthority::CellOfTile(Tile));
	}

	HostId ZoneMap::OwnerAt(const Vec3d& Where) const
	{
		return OwnerOfCell(Pan::Contracts::CellIdAt(Where, Pan::Contracts::kCleanlinessCellLevel));
	}

	FaceSplit ZoneMap::SplitThrough(const Vec3d& Where, bool bAlongI, HostId HostLow, HostId HostHigh)
	{
		const CellId Cell = Pan::Contracts::CellIdAt(Where, Pan::Contracts::kCleanlinessCellLevel);
		int Face = 0, Level = 0;
		uint32_t I = 0, J = 0;
		PanGround::CubeSphere::DecodeCellId(Cell, Face, Level, I, J);
		FaceSplit S;
		S.bEnabled = true;
		S.Face = Face;
		S.bAlongI = bAlongI;
		S.Threshold = bAlongI ? I : J;
		S.HostLow = HostLow;
		S.HostHigh = HostHigh;
		return S;
	}

	void ZoneMap::Save(std::vector<uint8_t>& Out) const
	{
		Out.clear();
		ByteWriter W(Out);
		W.Raw(kMagic, sizeof(kMagic));
		W.VarU(DefaultHost);
		W.U8(Rule.bEnabled ? 1 : 0);
		W.VarU(uint64_t(Rule.Face));
		W.U8(Rule.bAlongI ? 1 : 0);
		W.VarU(Rule.Threshold);
		W.VarU(Rule.HostLow);
		W.VarU(Rule.HostHigh);
		W.VarU(Overrides.size());
		for (const auto& Entry : Overrides)
		{
			W.U64(Entry.first);
			W.VarU(Entry.second.Host);
			W.VarU(Entry.second.Epoch);
		}
		W.VarU(Version);
	}

	bool ZoneMap::Load(const std::vector<uint8_t>& Data)
	{
		ByteReader R(Data.data(), Data.size());
		for (const uint8_t M : kMagic)
		{
			if (R.U8() != M) return false;
		}
		ZoneMap N;
		N.DefaultHost = static_cast<HostId>(R.VarUMax(UINT32_MAX));
		N.Rule.bEnabled = R.U8() != 0;
		N.Rule.Face = static_cast<int>(R.VarUMax(5));
		N.Rule.bAlongI = R.U8() != 0;
		N.Rule.Threshold = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
		N.Rule.HostLow = static_cast<HostId>(R.VarUMax(UINT32_MAX));
		N.Rule.HostHigh = static_cast<HostId>(R.VarUMax(UINT32_MAX));
		const uint64_t Count = R.VarUMax(Pan::Coop::kMaxListEntries);
		for (uint64_t K = 0; K < Count && R.Ok(); ++K)
		{
			const CellId Cell = R.U64();
			Lease L;
			L.Host = static_cast<HostId>(R.VarUMax(UINT32_MAX));
			L.Epoch = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
			N.Overrides[Cell] = L;
		}
		N.Version = R.VarU();
		if (!R.Ok() || !R.AtEnd()) return false;
		*this = N;
		return true;
	}

	uint64_t ZoneMap::Hash() const
	{
		using namespace Pan::Contracts;
		uint64_t H = HashU64(kFnvOffset, DefaultHost);
		H = HashU64(H, Rule.bEnabled ? 1u : 0u);
		H = HashU64(H, uint64_t(Rule.Face));
		H = HashU64(H, Rule.bAlongI ? 1u : 0u);
		H = HashU64(H, Rule.Threshold);
		H = HashU64(H, Rule.HostLow);
		H = HashU64(H, Rule.HostHigh);
		for (const auto& Entry : Overrides)
		{
			H = HashU64(H, Entry.first);
			H = HashU64(H, Entry.second.Host);
			H = HashU64(H, Entry.second.Epoch);
		}
		return H;
	}
}
