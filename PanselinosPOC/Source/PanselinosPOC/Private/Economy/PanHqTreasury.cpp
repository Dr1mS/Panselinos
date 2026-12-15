// Pansélinos - Trésorerie du hub (lot E0-22). Voir Public/Economy/PanHqTreasury.h.
#include "Economy/PanHqTreasury.h"

namespace Pan::Economy
{
	BuildId BuildIdOf(Pan::Hq::BuildKind Kind)
	{
		const char* Key = Pan::Hq::BuildKindKey(Kind);
		return Kind == Pan::Hq::BuildKind::None || !Key ? 0u : KeyToId(Key);
	}

	TxStatus HqTreasury::Charge(const CommandId& Id, Pan::Hq::BuildKind Kind, const CurrencyAmounts& Cost, GameTimeMs TimeMs)
	{
		TxRequest Request;
		Request.Id = Id;
		Request.Kind = TxKind::Build;
		Request.Target = BuildIdOf(Kind);
		Request.Quantity = 1;
		Request.TimeMs = TimeMs;
		Last = Economy.Submit(Request);

		if (const BuildDef* B = Economy.GetCatalog().FindBuild(Request.Target))
		{
			bool bSame = true;
			for (int C = 0; C < kNumCurrencies; ++C) bSame = bSame && B->Cost.Values[C] == Cost.Values[C];
			if (!bSame) ++Mismatches;
		}
		return Last.Status;
	}
}
