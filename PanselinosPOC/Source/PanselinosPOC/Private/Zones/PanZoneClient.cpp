// Pansélinos - Coop à 8 joueurs sur 2 hôtes : côté joueur. Voir Public/Zones/PanZoneClient.h.
#include "Zones/PanZoneClient.h"

#include "Cleanliness/PanCleanliness.h"

namespace Pan::Zones
{
	using namespace Pan::Contracts;

	ZoneClient::ZoneClient(const ClientCores& InCores, IClientListener* InOuter, const ClientConfig& InConfig)
		: Cores(InCores), Outer(InOuter), Config(InConfig)
	{
	}

	ZoneClient::~ZoneClient() = default;

	void ZoneClient::Start(uint64_t PlayerKey, HostId Host, GameTimeMs InNow)
	{
		Now = InNow;
		Key = PlayerKey;
		CurrentHostId = Host;
		Current = std::make_unique<ClientSession>(Cores, this, Config);
		Current->Start(Key);
	}

	void ZoneClient::Receive(HostId From, const uint8_t* Data, size_t Size, GameTimeMs InNow)
	{
		Now = InNow;
		if (Old && From == OldHostId)
		{
			Old->Receive(Data, Size, Now);
		}
		else if (Current && From == CurrentHostId)
		{
			if (Old) Held.emplace_back(Data, Data + Size);
			else Current->Receive(Data, Size, Now);
		}
		if (bRedirectPending) SwitchNow();
	}

	void ZoneClient::SwitchNow()
	{
		if (Old) return;  // une bascule à la fois : l'ancienne connexion doit d'abord se fermer
		bRedirectPending = false;
		if (!Current || Pending.TargetHost == kNoHost || Pending.TargetHost == CurrentHostId) return;
		++Counters.Switches;
		SwitchStartMs = Now;
		Old = std::move(Current);
		OldHostId = CurrentHostId;
		Old->Leave();
		CurrentHostId = Pending.TargetHost;
		Current = std::make_unique<ClientSession>(Cores, this, Config);
		Current->Start(Key);
		bSwitching = true;
	}

	bool ZoneClient::TakePacket(HostId& To, std::vector<uint8_t>& Out)
	{
		if (Old && Old->TakePacket(Out))
		{
			To = OldHostId;
			return true;
		}
		if (Current && Current->TakePacket(Out))
		{
			To = CurrentHostId;
			return true;
		}
		Out.clear();
		return false;
	}

	void ZoneClient::OnConnectionClosed(HostId Host)
	{
		if (!Old || Host != OldHostId) return;
		Old.reset();
		OldHostId = kNoHost;
		// Le nouvel hôte renvoie les tuiles et les passages dans son ordre.
		if (Cores.Mask) Cores.Mask->ForgetStrokeOrder();
		while (!Held.empty() && Current)
		{
			const std::vector<uint8_t> Packet = std::move(Held.front());
			Held.pop_front();
			Current->Receive(Packet.data(), Packet.size(), Now);
		}
		if (bRedirectPending) SwitchNow();
	}

	void ZoneClient::Tick(GameTimeMs InNow)
	{
		Now = InNow;
		if (Current && !Old) Current->Tick(Now);
	}

	bool ZoneClient::SendStroke(const CleanStroke& Stroke)
	{
		if (Current && Current->IsReady() && !bSwitching) return Current->SendStroke(Stroke);
		if (!bSwitching) return false;
		Queued.push_back(Stroke);
		++Counters.StrokesQueued;
		return true;
	}

	uint32_t ZoneClient::AllocateTxSeq()
	{
		return Current && Current->IsReady() && !bSwitching ? Current->AllocateTxSeq() : 0;
	}

	bool ZoneClient::SendTx(const TxRequest& Request)
	{
		return Current && Current->IsReady() && !bSwitching && Current->SendTx(Request);
	}

	HostId ZoneClient::CurrentHost() const { return CurrentHostId; }
	HostId ZoneClient::DrainingHost() const { return Old ? OldHostId : kNoHost; }
	bool ZoneClient::IsSwitching() const { return bSwitching; }
	bool ZoneClient::IsReady() const { return Current && Current->IsReady() && !bSwitching; }
	ClientSession& ZoneClient::Session() { return *Current; }
	const ClientSession& ZoneClient::Session() const { return *Current; }
	const ZoneClientStats& ZoneClient::Stats() const { return Counters; }

	void ZoneClient::OnWelcome(PlayerId Player)
	{
		if (Outer) Outer->OnWelcome(Player);
	}

	void ZoneClient::OnRefused(Pan::Coop::RefuseReason Reason)
	{
		if (Outer) Outer->OnRefused(Reason);
	}

	void ZoneClient::OnReady()
	{
		if (bSwitching && Current && Current->IsReady())
		{
			bSwitching = false;
			Counters.LastSwitchMs = Now - SwitchStartMs;
			if (Counters.LastSwitchMs > Counters.MaxSwitchMs) Counters.MaxSwitchMs = Counters.LastSwitchMs;
			for (const CleanStroke& S : Queued) Current->SendStroke(S);
			Queued.clear();
		}
		if (Outer) Outer->OnReady();
	}

	void ZoneClient::OnStrokeResult(const CleanResult& Result, MassG ReserveG)
	{
		if (Outer) Outer->OnStrokeResult(Result, ReserveG);
	}

	void ZoneClient::OnReserve(MassG ReserveG)
	{
		if (Outer) Outer->OnReserve(ReserveG);
	}

	void ZoneClient::OnStrokeReplayed(const ReplicatedStroke& Stroke, const CleanResult& Local)
	{
		if (Outer) Outer->OnStrokeReplayed(Stroke, Local);
	}

	void ZoneClient::OnLedgerRecord(const TxRecord& Record)
	{
		if (Outer) Outer->OnLedgerRecord(Record);
	}

	void ZoneClient::OnTxResult(const TxRecord& Record)
	{
		if (Outer) Outer->OnTxResult(Record);
	}

	void ZoneClient::OnUnloadResult(const Pan::Coop::UnloadResultMsg& Result)
	{
		if (Outer) Outer->OnUnloadResult(Result);
	}

	void ZoneClient::OnRedirect(const Pan::Coop::RedirectMsg& Message)
	{
		// Traitée après le paquet en cours (on ne détruit pas la session qui appelle).
		Pending = Message;
		bRedirectPending = true;
	}
}
