// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Catalogue des outils (voir PanToolCatalog.h). Entiers seulement.
#include "CleaningTools/PanToolCatalog.h"

namespace Pan::CleaningTools
{
	ToolCatalog::ToolCatalog(const ToolBalance& InBalance)
		: BalanceData(InBalance)
	{
		for (int I = 0; I < kNumEra0Tools; ++I) Unlocked[I] = BalanceData.UnlockedAtStart[I];
	}

	bool ToolCatalog::Sync(const IEconomyAuthority* Economy)
	{
		bool bNewUnlock = false;
		for (int I = 0; I < kNumEra0Tools; ++I)
		{
			const ToolId Tool = kEra0Tools[I];
			const bool bNow = BalanceData.UnlockedAtStart[I] || (Economy && Economy->IsToolUnlocked(Tool));
			if (bNow && !Unlocked[I]) bNewUnlock = true;
			Unlocked[I] = bNow;
			Mods[I] = Economy ? Economy->GetToolModifiers(Tool) : ToolModifiers{};
		}
		return bNewUnlock;
	}

	void ToolCatalog::SetModifiers(ToolId Tool, const ToolModifiers& InMods)
	{
		const int I = ToolIndex(Tool);
		if (I >= 0) Mods[I] = InMods;
	}

	void ToolCatalog::SetUnlocked(ToolId Tool, bool bUnlocked)
	{
		const int I = ToolIndex(Tool);
		if (I >= 0) Unlocked[I] = bUnlocked;
	}

	bool ToolCatalog::IsUnlocked(ToolId Tool) const
	{
		const int I = ToolIndex(Tool);
		return I >= 0 && Unlocked[I] && BalanceData.IsKnown(Tool);
	}

	ToolModifiers ToolCatalog::Modifiers(ToolId Tool) const
	{
		const int I = ToolIndex(Tool);
		return I >= 0 ? Mods[I] : ToolModifiers{};
	}

	ToolSpec ToolCatalog::Effective(ToolId Tool) const
	{
		const int I = ToolIndex(Tool);
		if (I < 0 || !BalanceData.IsKnown(Tool)) return ToolSpec{};
		return ApplyModifiers(BalanceData.BaseSpecs[I], Mods[I]);
	}

	ToolId ToolCatalog::BestUnlocked() const
	{
		ToolId Best = ToolId::None;
		int64_t BestRate = -1;
		for (int I = 0; I < kNumEra0Tools; ++I)
		{
			const ToolId Tool = kEra0Tools[I];
			if (!IsUnlocked(Tool)) continue;
			const int64_t Rate = Effective(Tool).ThroughputMm2PerS();
			if (Rate >= BestRate)
			{
				BestRate = Rate;
				Best = Tool;
			}
		}
		return Best;
	}

	uint64_t ToolCatalog::Hash(uint64_t H) const
	{
		for (int I = 0; I < kNumEra0Tools; ++I)
		{
			const ToolSpec S = Effective(kEra0Tools[I]);
			H = HashU64(H, uint64_t(S.WidthMm));
			H = HashU64(H, uint64_t(S.HeadSpeedMmPerS));
			H = HashU64(H, uint64_t(S.ReserveCapacityG));
			H = HashU64(H, Unlocked[I] ? 1u : 0u);
		}
		return H;
	}
}
