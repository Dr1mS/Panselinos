// Pansélinos - Fusée et silo du hub de l'ère 0 (lot E0-16)
// Pas de tir (voir PanLaunchPad.h). Entiers seulement.
#include "Launch/PanLaunchPad.h"

namespace Pan::Launch
{
	LaunchPad::LaunchPad(const PadConfig& InConfig, const LaunchBalance& InBalance)
		: Cfg(InConfig)
		, Balance(InBalance)
	{
	}

	uint32_t LaunchPad::SelectRocket(const IEconomyAuthority& Economy, MassG SiloG) const
	{
		// La plus grosse fusée débloquée que le silo remplit déjà ; sinon la plus
		// petite débloquée (lot E0-17, Proposition : acheter une grosse fusée ne
		// ralentit jamais les paiements d'une équipe qui nettoie peu).
		uint32_t Smallest = 0, Best = 0;
		for (const RocketDef& R : Balance.Rockets)  // de la plus petite à la plus grosse
		{
			if (R.Machine != MachineId::None && !Economy.IsMachineUnlocked(R.Machine)) continue;
			if (Smallest == 0) Smallest = R.Id;
			if (R.PayloadG <= SiloG) Best = R.Id;
		}
		return Best != 0 ? Best : Smallest;
	}

	void LaunchPad::Emit(IGameEventSink* Events, GameEventType Type, GameTimeMs TimeMs, int64_t Value, uint64_t Ref) const
	{
		if (!Events) return;
		GameEvent E;
		E.Type = Type;
		E.Player = kNoPlayer;  // événement d'équipe
		E.TimeMs = TimeMs;
		E.Value = Value;
		E.Ref = Ref;
		E.bHasWhere = true;
		E.Where = Cfg.Position;
		Events->OnGameEvent(E);
	}

	void LaunchPad::StartPreparing(GameTimeMs T, const IEconomyAuthority& Economy, MassG SiloG)
	{
		S.Phase = PadPhase::Preparing;
		S.PhaseStartMs = T;
		S.LoadedG = 0;
		S.FillCarry = 0;
		S.Rocket = SelectRocket(Economy, SiloG);
	}

	void LaunchPad::StartLoading(GameTimeMs T)
	{
		S.Phase = PadPhase::Loading;
		S.PhaseStartMs = T;
		S.LastMs = T;  // horloge du remplissage
		S.FillCarry = 0;
	}

	void LaunchPad::Tick(GameTimeMs Now, Depot::Depot& Silo, IEconomyAuthority& Economy, IGameEventSink* Events)
	{
		if (Balance.Rockets.empty()) return;
		if (!S.bStarted)
		{
			S.bStarted = true;
			S.Rocket = SelectRocket(Economy, Silo.StockG());
			S.LoadedG = 0;
			StartLoading(Now);
		}
		if (Now < S.LastMs) Now = S.LastMs;  // l'heure de l'hôte ne recule pas

		for (int Guard = 0; Guard < 1000000; ++Guard)
		{
			const RocketDef* Rocket = Balance.Find(S.Rocket);
			if (!Rocket) return;  // réglages incohérents : Restore l'empêche
			if (S.Phase == PadPhase::Preparing)
			{
				const GameTimeMs End = S.PhaseStartMs + Balance.PrepareMs;
				if (End > Now) break;
				StartLoading(End);
				continue;
			}
			if (S.Phase == PadPhase::Loading)
			{
				const MassG Payload = Rocket->PayloadG;
				const MassG Remaining = Payload - S.LoadedG;
				const GameTimeMs Dt = Now - S.LastMs;
				MassG Allowance = Remaining;
				int64_t CarryAfter = 0;
				if (Balance.FillMinMs > 0)
				{
					// La jauge monte au plus à Payload / FillMinMs g/ms ; le reste de la
					// division passe au pas suivant pour ne rien perdre à l'arrondi.
					const int64_t Num = Payload * Dt + S.FillCarry;
					Allowance = Num / Balance.FillMinMs;
					CarryAfter = Num % Balance.FillMinMs;
				}
				const MassG Want = Allowance < Remaining ? Allowance : Remaining;
				const MassG Got = Silo.TakeStock(Want);
				S.LoadedG += Got;
				S.LastMs = Now;
				if (S.LoadedG >= Payload)
				{
					// Pleine à cet instant (l'hôte avance le pas de tir à chaque image).
					S.Phase = PadPhase::Countdown;
					S.PhaseStartMs = Now;
					S.FillCarry = 0;
					Emit(Events, GameEventType::RocketFull, Now, S.LoadedG, S.Rocket);
					continue;
				}
				// Un débit que le silo n'a pas pu fournir ne se garde pas pour plus tard.
				S.FillCarry = Got < Want ? 0 : CarryAfter;
				break;
			}
			// Compte à rebours.
			const GameTimeMs End = S.PhaseStartMs + Balance.CountdownMs;
			if (End > Now) break;
			Flight F;
			F.Number = ++S.FlightsLaunched;
			F.Rocket = S.Rocket;
			F.PayloadG = S.LoadedG;
			F.LaunchMs = End;
			F.ArrivalMs = End + Balance.FlightMs;
			S.InFlight.push_back(F);
			Emit(Events, GameEventType::RocketLaunched, End, F.PayloadG, F.Rocket);
			StartPreparing(End, Economy, Silo.StockG());
		}
		S.LastMs = Now;

		Deliver(Now, Silo, Economy, Events);
		CheckBacklog(Now, Silo, Economy, Events);
	}

	void LaunchPad::Deliver(GameTimeMs Now, Depot::Depot& Silo, IEconomyAuthority& Economy, IGameEventSink* Events)
	{
		// Le vol dure toujours FlightMs : l'ordre des départs est celui des arrivées.
		size_t Done = 0;
		for (; Done < S.InFlight.size(); ++Done)
		{
			const Flight& F = S.InFlight[Done];
			if (F.ArrivalMs > Now) break;
			TxRequest Sale;
			Sale.Id.Player = MachineChannel(Cfg.Channel);
			Sale.Id.Seq = F.Number;
			Sale.Kind = TxKind::Sale;
			Sale.Target = static_cast<uint32_t>(Balance.Product);
			Sale.Quantity = F.PayloadG;
			Sale.TimeMs = F.ArrivalMs;
			Delivery D;
			D.Of = F;
			D.Sale = Economy.Submit(Sale);
			if (D.Sale.Status == TxStatus::NotAuthority) break;  // cette machine ne tient pas l'économie : on réessaiera
			if (D.Sale.IsAccepted())
			{
				D.bPaid = true;
				D.Credits = D.Sale.Delta[Currency::Credits];
				++S.FlightsPaid;
				S.DeliveredG += F.PayloadG;
				S.CreditsEarned += D.Credits;
				Emit(Events, GameEventType::RocketDelivered, F.ArrivalMs, D.Credits, uint64_t(F.PayloadG));
			}
			else
			{
				// Refus de la Vérité (cas anormal) : rien n'est perdu.
				++S.FlightsRefused;
				S.ReturnedG += F.PayloadG;
				Silo.ReturnStock(F.PayloadG);
			}
			Recent.push_back(D);
			if (Recent.size() > kRecentDeliveries) Recent.erase(Recent.begin());
		}
		if (Done > 0) S.InFlight.erase(S.InFlight.begin(), S.InFlight.begin() + static_cast<std::ptrdiff_t>(Done));
	}

	void LaunchPad::CheckBacklog(GameTimeMs Now, const Depot::Depot& Silo, const IEconomyAuthority& Economy, IGameEventSink* Events)
	{
		// Engorgé par rapport à la plus grosse fusée débloquée (lot E0-17) : le
		// pas de tir peut charger un Colis pendant que le silo monte vers une
		// Navette-cargo, sans que ce soit un engorgement.
		const RocketDef* Rocket = nullptr;
		for (const RocketDef& R : Balance.Rockets)
		{
			if (R.Machine == MachineId::None || Economy.IsMachineUnlocked(R.Machine)) Rocket = &R;
		}
		if (!Rocket || Balance.BacklogRockets <= 0) return;
		const MassG Stock = Silo.StockG();
		if (!S.bBacklog && Stock >= Rocket->PayloadG * Balance.BacklogRockets)
		{
			S.bBacklog = true;
			Emit(Events, GameEventType::SiloBacklog, Now, Stock, Rocket->Id);
		}
		else if (S.bBacklog && Stock < Rocket->PayloadG)
		{
			S.bBacklog = false;  // réarmé : le pas de tir a rattrapé le silo
		}
	}

	PadView LaunchPad::View(GameTimeMs Now, const Depot::Depot& Silo) const
	{
		PadView V;
		V.Phase = S.Phase;
		V.Rocket = S.Rocket;
		const RocketDef* Rocket = Balance.Find(S.Rocket);
		V.PayloadG = Rocket ? Rocket->PayloadG : 0;
		V.LoadedG = S.LoadedG;
		V.PhaseStartMs = S.PhaseStartMs;
		V.SiloG = Silo.StockG();
		V.bBacklog = S.bBacklog;
		V.InFlight = S.InFlight;
		V.FlightsLaunched = S.FlightsLaunched;
		V.FlightsPaid = S.FlightsPaid;
		V.DeliveredG = S.DeliveredG;
		V.CreditsEarned = S.CreditsEarned;

		auto Progress = [Now](GameTimeMs Start, GameTimeMs Duration) -> Permil {
			if (Duration <= 0 || Now >= Start + Duration) return kPermilOne;
			if (Now <= Start) return 0;
			return static_cast<Permil>((Now - Start) * kPermilOne / Duration);
		};
		switch (S.Phase)
		{
		case PadPhase::Preparing:
			V.PhaseEndMs = S.PhaseStartMs + Balance.PrepareMs;
			V.PhaseProgress = Progress(S.PhaseStartMs, Balance.PrepareMs);
			break;
		case PadPhase::Loading:
			V.PhaseEndMs = -1;
			V.PhaseProgress = V.PayloadG > 0 ? static_cast<Permil>(S.LoadedG * kPermilOne / V.PayloadG) : 0;
			break;
		case PadPhase::Countdown:
			V.PhaseEndMs = S.PhaseStartMs + Balance.CountdownMs;
			V.PhaseProgress = Progress(S.PhaseStartMs, Balance.CountdownMs);
			break;
		}
		return V;
	}

	bool LaunchPad::Restore(const PadSnapshot& Snapshot)
	{
		if (Snapshot.bStarted && !Balance.Find(Snapshot.Rocket)) return false;
		if (uint8_t(Snapshot.Phase) > uint8_t(PadPhase::Countdown)) return false;
		for (const Flight& F : Snapshot.InFlight)
		{
			if (!Balance.Find(F.Rocket) || F.Number == 0 || F.Number > Snapshot.FlightsLaunched) return false;
		}
		S = Snapshot;
		Recent.clear();
		return true;
	}

	uint64_t LaunchPad::StateHash() const
	{
		uint64_t H = HashU64(kFnvOffset, Cfg.Pad);
		H = HashU64(H, Cfg.Channel);
		H = HashU64(H, Balance.Hash());
		H = HashU64(H, S.bStarted ? 1u : 0u);
		H = HashU64(H, uint64_t(S.Phase));
		H = HashU64(H, S.Rocket);
		H = HashU64(H, uint64_t(S.LoadedG));
		H = HashU64(H, uint64_t(S.PhaseStartMs));
		H = HashU64(H, uint64_t(S.LastMs));
		H = HashU64(H, uint64_t(S.FillCarry));
		H = HashU64(H, S.FlightsLaunched);
		H = HashU64(H, S.FlightsPaid);
		H = HashU64(H, S.FlightsRefused);
		H = HashU64(H, uint64_t(S.DeliveredG));
		H = HashU64(H, uint64_t(S.ReturnedG));
		H = HashU64(H, uint64_t(S.CreditsEarned));
		H = HashU64(H, S.bBacklog ? 1u : 0u);
		H = HashU64(H, S.InFlight.size());
		for (const Flight& F : S.InFlight)
		{
			H = HashU64(H, F.Number);
			H = HashU64(H, F.Rocket);
			H = HashU64(H, uint64_t(F.PayloadG));
			H = HashU64(H, uint64_t(F.LaunchMs));
			H = HashU64(H, uint64_t(F.ArrivalMs));
		}
		return H;
	}
}
