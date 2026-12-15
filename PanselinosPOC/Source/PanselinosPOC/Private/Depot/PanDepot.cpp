// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Dépôt (voir PanDepot.h). Entiers seulement ; la distance passe par
// DistanceM des contrats (flottant strict).
#include "Depot/PanDepot.h"

#include <algorithm>

namespace Pan::Depot
{
	MassG LotSizeG(Amount PricePerKg)
	{
		if (PricePerKg <= 0) return 1;  // poussière sans valeur : tout part, pour 0 Crédit
		Amount A = PricePerKg, B = 1000;
		while (B != 0)
		{
			const Amount T = A % B;
			A = B;
			B = T;
		}
		return 1000 / A;
	}

	Depot::Depot(const DepotConfig& InConfig)
		: Cfg(InConfig)
		, Lot(LotSizeG(InConfig.PricePerKg))
	{
	}

	bool Depot::IsInReach(const Vec3d& PlayerFeet) const
	{
		return IsInReach(PlayerFeet, kPermilOne);
	}

	bool Depot::IsInReach(const Vec3d& PlayerFeet, Permil ReachFactor) const
	{
		const double Factor = ReachFactor > kPermilOne ? double(ReachFactor) / double(kPermilOne) : 1.0;
		return DistanceM(PlayerFeet, Cfg.Position) <= Cfg.InteractRadiusM * Factor;
	}

	Depot::PlayerLog& Depot::LogOf(PlayerId Player)
	{
		auto It = std::lower_bound(Logs.begin(), Logs.end(), Player,
			[](const PlayerLog& L, PlayerId P) { return L.Player < P; });
		if (It == Logs.end() || It->Player != Player)
		{
			PlayerLog L;
			L.Player = Player;
			It = Logs.insert(It, L);
		}
		return *It;
	}

	UnloadResult Depot::Unload(const UnloadRequest& Request, const Vec3d& PlayerFeet, CleaningTools::Reserve& PlayerReserve,
		IEconomyAuthority& Economy, IGameEventSink* Events)
	{
		UnloadResult R;
		R.Request = Request;
		R.StockAfterG = Stock;
		if (!Request.Id.IsValid()) { R.Status = UnloadStatus::Malformed; return R; }

		PlayerLog& Log = LogOf(Request.Id.Player);
		for (const UnloadResult& Old : Log.Recent)
		{
			if (Old.Request.Id == Request.Id)
			{
				UnloadResult Replay = Old;
				Replay.bReplayed = true;
				return Replay;
			}
		}
		if (Log.HighestSeq >= kReplayWindow && Request.Id.Seq <= Log.HighestSeq - kReplayWindow)
		{
			R.Status = UnloadStatus::Stale;
			return R;
		}
		if (Request.Depot != Cfg.Depot) { R.Status = UnloadStatus::WrongDepot; return R; }
		if (!IsInReach(PlayerFeet, Economy.GetPlayerModifiers().DepotReach)) { R.Status = UnloadStatus::TooFar; return R; }

		// Vider toute la réserve dans le stock.
		R.DepositedG = PlayerReserve.TakeAll();
		Stock += R.DepositedG;
		TotalDeposited += R.DepositedG;

		// Conditionner en lots entiers et vendre (mode silo : rien, la fusée vend).
		const MassG ToSell = Cfg.bSellOnUnload ? (Stock / Lot) * Lot : 0;
		if (ToSell > 0)
		{
			TxRequest Sale;
			Sale.Id = Request.Id;
			Sale.Kind = TxKind::Sale;
			Sale.Target = static_cast<uint32_t>(Cfg.Product);
			Sale.Quantity = ToSell;
			Sale.TimeMs = Request.TimeMs;
			R.bHasSale = true;
			R.Sale = Economy.Submit(Sale);
			if (R.Sale.IsAccepted())
			{
				R.SoldG = ToSell;
				R.ExpectedCredits = (ToSell / 1000) * Cfg.PricePerKg + ((ToSell % 1000) * Cfg.PricePerKg) / 1000;
				Stock -= ToSell;
				TotalSold += ToSell;
				TotalCreditsExpected += R.ExpectedCredits;
			}
		}
		R.StockAfterG = Stock;

		if (R.DepositedG > 0 && Events)
		{
			GameEvent E;
			E.Type = GameEventType::DepotUnloaded;
			E.Player = Request.Id.Player;
			E.TimeMs = Request.TimeMs;
			E.Value = R.DepositedG;
			E.bHasWhere = true;
			E.Where = Cfg.Position;
			Events->OnGameEvent(E);
		}

		if (Request.Id.Seq > Log.HighestSeq) Log.HighestSeq = Request.Id.Seq;
		Log.Recent.push_back(R);
		if (Log.Recent.size() > kReplayWindow) Log.Recent.erase(Log.Recent.begin());
		return R;
	}

	MassG Depot::TakeStock(MassG MaxG)
	{
		if (MaxG <= 0) return 0;
		const MassG Taken = MaxG < Stock ? MaxG : Stock;
		Stock -= Taken;
		TotalTaken += Taken;
		return Taken;
	}

	void Depot::ReturnStock(MassG G)
	{
		if (G <= 0) return;
		Stock += G;
		TotalTaken -= G;
	}

	uint64_t Depot::StateHash() const
	{
		uint64_t H = HashU64(kFnvOffset, Cfg.Depot);
		H = HashU64(H, uint64_t(Lot));
		H = HashU64(H, uint64_t(Stock));
		H = HashU64(H, uint64_t(TotalDeposited));
		H = HashU64(H, uint64_t(TotalSold));
		H = HashU64(H, uint64_t(TotalCreditsExpected));
		if (!Cfg.bSellOnUnload || TotalTaken != 0)
		{
			// Mode silo seulement : le mode vente garde son empreinte d'origine.
			H = HashU64(H, Cfg.bSellOnUnload ? 1u : 2u);
			H = HashU64(H, uint64_t(TotalTaken));
		}
		for (const PlayerLog& L : Logs)
		{
			H = HashU64(H, L.Player);
			H = HashU64(H, L.HighestSeq);
		}
		return H;
	}
}
