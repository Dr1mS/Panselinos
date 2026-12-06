// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Outils côté joueur et côté hôte (voir PanPlayerTools.h). Entiers seulement,
// sauf les positions recopiées de la tête.
#include "CleaningTools/PanPlayerTools.h"

#include <algorithm>

namespace Pan::CleaningTools
{
	// ------------------------------------------------------------------------
	// PlayerTools
	// ------------------------------------------------------------------------

	PlayerTools::PlayerTools(PlayerId InPlayer, const ToolBalance& Balance)
		: Owner(InPlayer)
		, Tools(Balance)
	{
		const ToolId Start = Tools.BestUnlocked();
		if (Start != ToolId::None)
		{
			EquippedTool = Start;
			PlayerReserve.SetCapacity(Tools.Effective(Start).ReserveCapacityG);
		}
	}

	void PlayerTools::Emit(IGameEventSink* Events, GameEventType Type, GameTimeMs Now, int64_t Value, uint64_t Ref) const
	{
		if (!Events) return;
		GameEvent E;
		E.Type = Type;
		E.Player = Owner;
		E.TimeMs = Now;
		E.Value = Value;
		E.Ref = Ref;
		Events->OnGameEvent(E);
	}

	void PlayerTools::EmitReserveFullIfNeeded(GameTimeMs Now, IGameEventSink* Events)
	{
		if (PlayerReserve.ConsumeBecameFull())
		{
			Emit(Events, GameEventType::ReserveFull, Now, PlayerReserve.AmountG(), uint64_t(EquippedTool));
		}
	}

	void PlayerTools::SyncEconomy(const IEconomyAuthority* Economy, GameTimeMs Now, IGameEventSink* Events)
	{
		const bool bNewUnlock = Tools.Sync(Economy);
		if (bNewUnlock && bAutoEquipNewTools)
		{
			const ToolId Best = Tools.BestUnlocked();
			if (Best != EquippedTool)
			{
				Equip(Best, Now, Events);
				return;
			}
		}
		// Un achat a pu agrandir la réserve de l'outil en main.
		if (EquippedTool != ToolId::None)
		{
			PlayerReserve.SetCapacity(Tools.Effective(EquippedTool).ReserveCapacityG);
			EmitReserveFullIfNeeded(Now, Events);
		}
	}

	bool PlayerTools::Equip(ToolId Tool, GameTimeMs Now, IGameEventSink* Events)
	{
		if (!Tools.IsUnlocked(Tool)) return false;
		if (bActionHeld && Tool != EquippedTool)
		{
			// Le geste de l'ancien outil s'arrête net.
			Emit(Events, GameEventType::ToolActionStopped, Now, 0, uint64_t(EquippedTool));
			bActionHeld = false;
		}
		HeadState.Reset();
		EquippedTool = Tool;
		PlayerReserve.SetCapacity(Tools.Effective(Tool).ReserveCapacityG);
		Emit(Events, GameEventType::ToolEquipped, Now, 0, uint64_t(Tool));
		EmitReserveFullIfNeeded(Now, Events);
		return true;
	}

	void PlayerTools::Tick(const ToolHeadInput& Input, uint32_t DtMs, GameTimeMs NowMs, IGameEventSink* Events, std::vector<CleanStroke>& Out)
	{
		const bool bCanWork = EquippedTool != ToolId::None;
		const bool bAction = Input.bAction && bCanWork;
		const GameTimeMs TickStart = NowMs - GameTimeMs(DtMs);
		if (bAction && !bActionHeld) Emit(Events, GameEventType::ToolActionStarted, TickStart, 0, uint64_t(EquippedTool));
		if (!bAction && bActionHeld) Emit(Events, GameEventType::ToolActionStopped, TickStart, 0, uint64_t(EquippedTool));
		bActionHeld = bAction;
		if (!bCanWork) return;

		ToolHeadInput HeadInput = Input;
		// Réserve pleine : l'outil cesse de ramasser, la tête s'arrête.
		HeadInput.bAction = bAction && !PlayerReserve.IsFull();

		const ToolSpec Spec = Tools.Effective(EquippedTool);
		Scratch.clear();
		ToolHeadParams Params = DefaultHeadParams(EquippedTool);
		Params.PassesPerRow = Tools.Balance().PassesPerRow(EquippedTool);
		Params.Mode = Mode;
		HeadState.Tick(HeadInput, Spec, Params, DtMs, Scratch);
		for (const HeadStroke& H : Scratch)
		{
			CleanStroke S;
			S.Id = CommandId{ Owner, NextStrokeSeq++ };
			S.Tool = EquippedTool;
			S.From = H.From;
			S.To = H.To;
			S.Up = H.Up;
			S.WidthMm = H.WidthMm;
			S.TimeMs = TickStart + GameTimeMs(H.EndOffsetMs);
			S.DurationMs = H.DurationMs;
			Out.push_back(S);
		}
	}

	bool PlayerTools::PendingStroke(CleanStroke& Out) const
	{
		if (EquippedTool == ToolId::None) return false;
		HeadStroke H;
		if (!HeadState.PendingStroke(H)) return false;
		Out = CleanStroke{};
		Out.Id = CommandId{ Owner, 0 };
		Out.Tool = EquippedTool;
		Out.From = H.From;
		Out.To = H.To;
		Out.Up = H.Up;
		Out.WidthMm = H.WidthMm;
		Out.DurationMs = H.DurationMs;
		return true;
	}

	void PlayerTools::OnStrokeResult(const CleanResult& Result, GameTimeMs Now, IGameEventSink* Events)
	{
		if (Result.Stroke.Player != Owner || !Result.IsAccepted())
		{
			// Refus « réserve pleine » : l'hôte sait mieux que nous.
			if (Result.Stroke.Player == Owner && Result.Refusal == CleanRefusal::ReserveFull)
			{
				PlayerReserve.SetAmount(PlayerReserve.CapacityG());
				EmitReserveFullIfNeeded(Now, Events);
			}
			return;
		}
		CleanedCm2 += Result.CleanedCm2;
		PlayerReserve.Add(Result.DustG);
		if (Result.Flags & CleanFlag_ClippedByReserve) PlayerReserve.SetAmount(PlayerReserve.CapacityG());
		EmitReserveFullIfNeeded(Now, Events);
	}

	void PlayerTools::SetReserveFromHost(MassG AmountG)
	{
		PlayerReserve.SetAmount(AmountG);
	}

	PlayerToolView PlayerTools::View() const
	{
		PlayerToolView V;
		V.Equipped = EquippedTool;
		V.ReserveG = PlayerReserve.AmountG();
		V.ReserveCapacityG = PlayerReserve.CapacityG();
		V.PlayerCleanedCm2 = CleanedCm2;
		return V;
	}

	// ------------------------------------------------------------------------
	// ToolHost
	// ------------------------------------------------------------------------

	ToolHost::ToolHost(const ToolBalance& Balance)
		: Tools(Balance)
	{
	}

	Reserve& ToolHost::ReserveOf(PlayerId Player)
	{
		auto It = std::lower_bound(Reserves.begin(), Reserves.end(), Player,
			[](const std::pair<PlayerId, Reserve>& Entry, PlayerId P) { return Entry.first < P; });
		if (It == Reserves.end() || It->first != Player) It = Reserves.insert(It, std::make_pair(Player, Reserve{}));
		return It->second;
	}

	const Reserve* ToolHost::FindReserve(PlayerId Player) const
	{
		auto It = std::lower_bound(Reserves.begin(), Reserves.end(), Player,
			[](const std::pair<PlayerId, Reserve>& Entry, PlayerId P) { return Entry.first < P; });
		return (It != Reserves.end() && It->first == Player) ? &It->second : nullptr;
	}

	StrokeLimits ToolHost::LimitsFor(PlayerId Player, ToolId Tool)
	{
		StrokeLimits L;
		if (!Tools.IsUnlocked(Tool)) return L;
		const ToolSpec Spec = Tools.Effective(Tool);
		Reserve& R = ReserveOf(Player);
		R.SetCapacity(Spec.ReserveCapacityG);
		L.MaxDustG = R.FreeG();
		L.MaxWidthMm = Spec.WidthMm;
		// La tête d'un outil à passages répétés va plus vite (PanToolHead.cpp) ; le débit reste celui du GDD.
		L.MaxHeadSpeedMmPerS = static_cast<SpeedMmPerS>(int64_t(Spec.HeadSpeedMmPerS) * int64_t(Tools.Balance().PassesPerRow(Tool)));
		return L;
	}

	CleanResult ToolHost::ProcessStroke(const CleanStroke& Stroke, ICleanAuthority& Authority, ReplicatedStroke* OutReplicated)
	{
		if (!Tools.IsUnlocked(Stroke.Tool))
		{
			CleanResult Refused;
			Refused.Stroke = Stroke.Id;
			Refused.Refusal = CleanRefusal::UnknownTool;
			return Refused;
		}
		const StrokeLimits Limits = LimitsFor(Stroke.Id.Player, Stroke.Tool);
		CleanResult Result = Authority.ApplyStroke(Stroke, Limits);
		if (Result.IsAccepted())
		{
			// L'autorité ne dépasse jamais MaxDustG ; on plafonne quand même.
			ReserveOf(Stroke.Id.Player).Add(Result.DustG);
			if (OutReplicated)
			{
				OutReplicated->HostOrder = NextHostOrder;
				OutReplicated->Stroke = Stroke;
				OutReplicated->Limits = Limits;
			}
			++NextHostOrder;
		}
		return Result;
	}

	uint64_t ToolHost::StateHash() const
	{
		uint64_t H = Tools.Hash(kFnvOffset);
		H = HashU64(H, NextHostOrder);
		for (const auto& Entry : Reserves)
		{
			H = HashU64(H, Entry.first);
			H = Entry.second.Hash(H);
		}
		return H;
	}
}
