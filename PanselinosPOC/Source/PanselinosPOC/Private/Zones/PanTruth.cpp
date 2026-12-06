// Pansélinos - Coop à 8 joueurs sur 2 hôtes : la Vérité. Voir Public/Zones/PanTruth.h.
#include "Zones/PanTruth.h"

#include "Economy/PanEconomyAuthority.h"

#include <algorithm>

namespace Pan::Zones
{
	using namespace Pan::Contracts;
	using Pan::Coop::BlobMsg;
	using Pan::Coop::Channel;

	namespace
	{
		constexpr int kMaxMilestonePow10 = 14;  // comme E0-1

		int64_t Pow10(int N)
		{
			int64_t V = 1;
			for (int I = 0; I < N; ++I) V *= 10;
			return V;
		}

		struct HostLink
		{
			explicit HostLink(size_t MaxPacket) : Ch(MaxPacket) {}
			Channel Ch;
			bool bHello = false;
		};
	}

	struct TruthService::Impl
	{
		Pan::Economy::EconomyAuthority& Economy;
		ZoneMap Map;
		TruthConfig Config;
		std::map<HostId, HostLink> Hosts;
		std::map<uint64_t, TruthPlayer> Players;
		std::map<PlayerId, uint64_t> KeyOf;
		PlayerId NextPlayer = 1;
		std::map<uint64_t, std::vector<HostId>> Waiting;  // clé -> hôtes qui attendent le départ
		std::map<CellId, AreaCm2> Cells;
		std::map<CellId, HostId> CellFrom;
		std::set<CellId> Changed;
		AreaCm2 Team = 0;
		AreaCm2 TeamSent = -1;
		size_t LedgerFlushed = 0;
		GameTimeMs NextCellMs = 0;
		int NextMilestone = 0;
		IGameEventSink* Sink = nullptr;
		TruthStats Stats;

		Impl(Pan::Economy::EconomyAuthority& InEconomy, const ZoneMap& InMap, const TruthConfig& InConfig)
			: Economy(InEconomy), Map(InMap), Config(InConfig)
		{
			LedgerFlushed = Economy.GetLedger().size();
		}

		template <class T>
		void Send(HostId To, MsgType Type, const T& Message)
		{
			const auto It = Hosts.find(To);
			if (It == Hosts.end()) return;
			It->second.Ch.Push(Type, EncodeZone(Message));
		}

		void SendRecord(HostId To, MsgType Type, const TxRecord& Record)
		{
			const auto It = Hosts.find(To);
			if (It == Hosts.end()) return;
			std::vector<uint8_t> Payload;
			ByteWriter W(Payload);
			Pan::Coop::Encode(W, Record);
			It->second.Ch.Push(Type, Payload);
		}

		void FlushLedger()
		{
			const std::vector<TxRecord>& Ledger = Economy.GetLedger();
			while (LedgerFlushed < Ledger.size())
			{
				const TxRecord& R = Ledger[LedgerFlushed++];
				for (auto& Entry : Hosts)
				{
					if (Entry.second.bHello) SendRecord(Entry.first, ZoneMsg::Ledger, R);
				}
			}
		}

		void Grant(HostId To, TruthPlayer& E)
		{
			ArrivalGrantMsg G;
			G.PlayerKey = E.PlayerKey;
			G.Player = E.Player;
			G.MaxStrokeSeq = E.MaxStrokeSeq;
			G.MaxTxSeq = E.MaxTxSeq;
			G.ReserveG = E.ReserveG;
			G.ReserveCapacityG = E.ReserveCapacityG;
			if (E.LastHost != kNoHost && E.LastHost != To)
			{
				G.FromHost = E.LastHost;
				for (const auto& Mark : E.PeerMarks)
				{
					if (Mark.first == To) G.PeerMark = Mark.second;
				}
			}
			E.Home = To;
			E.ReserveG = 0;
			++Stats.Arrivals;
			Send(To, ZoneMsg::ArrivalGrant, G);
		}

		void OnArrivalRequest(HostId From, const ArrivalRequestMsg& M)
		{
			auto It = Players.find(M.PlayerKey);
			if (It == Players.end())
			{
				TruthPlayer E;
				E.PlayerKey = M.PlayerKey;
				E.Player = NextPlayer++;
				KeyOf[E.Player] = M.PlayerKey;
				It = Players.emplace(M.PlayerKey, E).first;
			}
			TruthPlayer& E = It->second;
			if (E.Home == kNoHost || E.Home == From)
			{
				Grant(From, E);
				return;
			}
			// Encore chez un autre hôte : accueilli à son départ (ticket).
			std::vector<HostId>& W = Waiting[M.PlayerKey];
			if (std::find(W.begin(), W.end(), From) == W.end()) W.push_back(From);
			++Stats.ArrivalsWaited;
		}

		void OnDeparture(HostId From, const DepartureMsg& M)
		{
			const auto It = Players.find(M.PlayerKey);
			if (It == Players.end() || It->second.Player != M.Player)
			{
				++Stats.BadMessages;
				return;
			}
			TruthPlayer& E = It->second;
			if (E.Home != From) return;  // départ périmé
			++Stats.Departures;
			E.Home = kNoHost;
			E.LastHost = From;
			E.MaxStrokeSeq = std::max(E.MaxStrokeSeq, M.MaxStrokeSeq);
			E.MaxTxSeq = std::max(E.MaxTxSeq, M.MaxTxSeq);
			E.ReserveG += M.ReserveG;
			if (M.ReserveCapacityG > 0) E.ReserveCapacityG = M.ReserveCapacityG;
			if (E.ReserveCapacityG > 0) E.ReserveG = std::min(E.ReserveG, E.ReserveCapacityG);
			E.PeerMarks = M.PeerMarks;
			const auto W = Waiting.find(M.PlayerKey);
			if (W != Waiting.end() && !W->second.empty())
			{
				const HostId Next = W->second.front();
				W->second.erase(W->second.begin());
				if (W->second.empty()) Waiting.erase(W);
				Grant(Next, E);
			}
		}

		void OnForwardTx(HostId From, const TxRequest& Request)
		{
			++Stats.TxReceived;
			FlushLedger();
			const size_t Before = Economy.GetLedger().size();
			const TxRecord Record = Economy.Submit(Request);
			TxOutcomeMsg M;
			M.Record = Record;
			M.bNew = Record.IsAccepted() && Record.LedgerIndex > Before;
			if (M.bNew) ++Stats.TxAccepted;
			else ++Stats.TxReplayed;
			// Le registre part avant l'issue : le miroir de l'hôte a l'enregistrement quand l'issue arrive.
			FlushLedger();
			Send(From, ZoneMsg::TxOutcome, M);
			const auto K = KeyOf.find(Request.Id.Player);
			if (K != KeyOf.end())
			{
				TruthPlayer& E = Players[K->second];
				E.MaxTxSeq = std::max(E.MaxTxSeq, Request.Id.Seq);
			}
		}

		void OnCellDeltas(HostId From, const CellListMsg& M)
		{
			for (const CellValue& V : M.Cells)
			{
				// Une cellule n'est comptée que par son propriétaire (bail de la carte).
				if (Map.OwnerOfCell(V.Cell) != From)
				{
					++Stats.BadMessages;
					continue;
				}
				AreaCm2& Slot = Cells[V.Cell];
				Team += V.CleanedCm2 - Slot;
				Slot = V.CleanedCm2;
				CellFrom[V.Cell] = From;
				Changed.insert(V.Cell);
				++Stats.CellUpdates;
			}
		}

		void OnLateDust(const DustMsg& M)
		{
			const auto K = KeyOf.find(M.Player);
			if (K == KeyOf.end() || M.DustG <= 0) return;
			Stats.LateDustG += uint64_t(M.DustG);
			TruthPlayer& E = Players[K->second];
			if (E.Home != kNoHost)
			{
				Send(E.Home, ZoneMsg::PlayerDust, M);
				return;
			}
			E.ReserveG += M.DustG;
			if (E.ReserveCapacityG > 0) E.ReserveG = std::min(E.ReserveG, E.ReserveCapacityG);
		}

		void Welcome(HostId To)
		{
			FlushLedger();
			TruthWelcomeMsg M;
			Map.Save(M.ZoneMapBytes);
			M.EconomyBytes = Economy.Save();
			M.Cells.TeamCleanedCm2 = Team;
			for (const auto& Entry : Cells) M.Cells.Cells.push_back(CellValue{ Entry.first, Entry.second });
			Send(To, ZoneMsg::TruthWelcome, M);
		}

		void Dispatch(HostId From, HostLink& L, MsgType Type, const std::vector<uint8_t>& Payload)
		{
			if (!L.bHello)
			{
				HostHelloMsg Hello;
				if (Type == ZoneMsg::HostHello && DecodeZone(Payload, Hello) && Hello.Protocol == kZoneProtocolVersion && Hello.Host == From)
				{
					Welcome(From);
					L.bHello = true;
				}
				else
				{
					++Stats.BadMessages;
				}
				return;
			}
			if (Type == ZoneMsg::ArrivalRequest)
			{
				ArrivalRequestMsg M;
				if (DecodeZone(Payload, M)) return OnArrivalRequest(From, M);
			}
			else if (Type == ZoneMsg::Departure)
			{
				DepartureMsg M;
				if (DecodeZone(Payload, M)) return OnDeparture(From, M);
			}
			else if (Type == ZoneMsg::ForwardTx)
			{
				TxRequest M;
				if (Pan::Coop::DecodePayload(Payload, M)) return OnForwardTx(From, M);
			}
			else if (Type == ZoneMsg::CellDeltas)
			{
				CellListMsg M;
				if (DecodeZone(Payload, M)) return OnCellDeltas(From, M);
			}
			else if (Type == ZoneMsg::LateDust)
			{
				DustMsg M;
				if (DecodeZone(Payload, M)) return OnLateDust(M);
			}
			else if (Type == ZoneMsg::EconomyResync)
			{
				FlushLedger();
				BlobMsg M;
				M.Bytes = Economy.Save();
				std::vector<uint8_t> Out;
				ByteWriter W(Out);
				Pan::Coop::Encode(W, M);
				L.Ch.Push(ZoneMsg::EconomySnapshot, Out);
				return;
			}
			++Stats.BadMessages;
		}

		void Milestones(GameTimeMs Now)
		{
			while (NextMilestone <= kMaxMilestonePow10 && Team >= Pow10(NextMilestone) * kCm2PerM2)
			{
				GameEvent E;
				E.Type = NextMilestone == 0 ? GameEventType::FirstSquareMeter : GameEventType::CleanedAreaMilestone;
				E.Player = kNoPlayer;
				E.TimeMs = Now;
				E.Value = Team;
				E.Ref = NextMilestone == 0 ? 0 : uint64_t(Pow10(NextMilestone));
				for (auto& Entry : Hosts)
				{
					if (Entry.second.bHello) Send(Entry.first, ZoneMsg::TruthEvent, E);
				}
				if (Sink) Sink->OnGameEvent(E);
				++NextMilestone;
			}
		}
	};

	TruthService::TruthService(Pan::Economy::EconomyAuthority& Economy, const ZoneMap& Map, const TruthConfig& Config)
		: P(new Impl(Economy, Map, Config))
	{
	}

	TruthService::~TruthService() = default;

	void TruthService::AddHost(HostId Host)
	{
		P->Hosts.emplace(Host, HostLink(P->Config.MaxPacketBytes));
	}

	void TruthService::Receive(HostId From, const uint8_t* Data, size_t Size, GameTimeMs Now)
	{
		(void)Now;
		const auto It = P->Hosts.find(From);
		if (It == P->Hosts.end()) return;
		HostLink& L = It->second;
		if (!L.Ch.Feed(Data, Size)) ++P->Stats.BadMessages;
		MsgType Type = MsgType::None;
		std::vector<uint8_t> Payload;
		while (L.Ch.Pop(Type, Payload)) P->Dispatch(From, L, Type, Payload);
	}

	bool TruthService::TakePacket(HostId To, std::vector<uint8_t>& Out)
	{
		const auto It = P->Hosts.find(To);
		if (It == P->Hosts.end())
		{
			Out.clear();
			return false;
		}
		return It->second.Ch.TakePacket(Out);
	}

	void TruthService::Tick(GameTimeMs Now)
	{
		P->FlushLedger();
		P->Milestones(Now);
		if (Now < P->NextCellMs) return;
		P->NextCellMs = Now + P->Config.CellPeriodMs;
		if (P->Changed.empty() && P->Team == P->TeamSent) return;
		for (auto& Entry : P->Hosts)
		{
			if (!Entry.second.bHello) continue;
			CellListMsg M;
			M.TeamCleanedCm2 = P->Team;
			for (const CellId Cell : P->Changed)
			{
				if (P->CellFrom[Cell] != Entry.first) M.Cells.push_back(CellValue{ Cell, P->Cells[Cell] });
			}
			P->Send(Entry.first, ZoneMsg::GlobalCells, M);
		}
		P->Changed.clear();
		P->TeamSent = P->Team;
	}

	void TruthService::SetEventSink(IGameEventSink* Sink) { P->Sink = Sink; }
	const ZoneMap& TruthService::Map() const { return P->Map; }
	AreaCm2 TruthService::TeamCleanedCm2() const { return P->Team; }
	const std::map<CellId, AreaCm2>& TruthService::Cells() const { return P->Cells; }
	const std::map<uint64_t, TruthPlayer>& TruthService::Players() const { return P->Players; }
	const TruthStats& TruthService::Stats() const { return P->Stats; }

	const Pan::Coop::ChannelStats* TruthService::LinkStats(HostId Host) const
	{
		const auto It = P->Hosts.find(Host);
		return It == P->Hosts.end() ? nullptr : &It->second.Ch.Stats();
	}

	uint64_t TruthService::StateHash() const
	{
		uint64_t H = HashU64(kFnvOffset, P->Map.Hash());
		H = HashU64(H, P->Economy.StateHash());
		H = HashU64(H, P->NextPlayer);
		for (const auto& Entry : P->Players)
		{
			const TruthPlayer& E = Entry.second;
			H = HashU64(H, E.PlayerKey);
			H = HashU64(H, E.Player);
			H = HashU64(H, E.MaxStrokeSeq);
			H = HashU64(H, E.MaxTxSeq);
			H = HashU64(H, uint64_t(E.ReserveG));
			H = HashU64(H, E.Home);
		}
		for (const auto& Entry : P->Cells)
		{
			H = HashU64(H, Entry.first);
			H = HashU64(H, uint64_t(Entry.second));
		}
		return HashU64(H, uint64_t(P->Team));
	}
}
