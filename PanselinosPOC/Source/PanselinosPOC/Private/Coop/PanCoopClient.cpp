// Pansélinos - Coop du gameplay (lot E0-10) : côté joueur. Voir Public/Coop/PanCoopClient.h.
#include "Coop/PanCoopClient.h"

#include "Cleanliness/PanCleanliness.h"
#include "Economy/PanEconomyAuthority.h"
#include "Hq/PanHq.h"

namespace Pan::Coop
{
	using namespace Pan::Contracts;

	struct ClientSession::Impl
	{
		ClientCores Cores;
		IClientListener* Listener = nullptr;
		IClientListener NoListener;
		Channel Ch;
		ClientStats Stats;

		bool bStarted = false;
		bool bWelcomed = false;
		bool bReady = false;
		bool bRefused = false;
		bool bAwaitingEconomy = false;
		PlayerId Me = kNoPlayer;
		uint32_t StrokeOffset = 0;  // séquence sur le réseau = séquence de PlayerTools + StrokeOffset
		uint32_t NextTx = 1;
		AreaCm2 Team = 0;

		std::set<MaskTileId> Held;      // reçues de l'hôte, tenues à jour par le canal
		std::set<MaskTileId> Awaiting;  // demandées, pas encore reçues
		std::vector<MaskTileId> Loaded;

		Impl(const ClientCores& InCores, IClientListener* InListener, const ClientConfig& InConfig)
			: Cores(InCores), Listener(InListener ? InListener : &NoListener), Ch(InConfig.MaxPacketBytes)
		{
		}

		void RequestTiles(const std::vector<MaskTileId>& Tiles)
		{
			if (Tiles.empty()) return;
			TileListMsg M;
			M.Tiles = Tiles;
			Ch.Send(MsgType::TileRequest, M);
			Stats.TilesRequested += Tiles.size();
		}

		void OnLedger(const TxRecord& Record)
		{
			Pan::Economy::EconomyAuthority* Eco = Cores.Economy;
			if (!Eco) return;
			if (bAwaitingEconomy) return;  // l'instantané redemandé contiendra cet enregistrement
			if (Record.LedgerIndex <= Eco->GetLedger().size()) return;  // déjà dans l'instantané
			if (!Eco->ApplyReplicated(Record))
			{
				++Stats.LedgerResyncs;
				bAwaitingEconomy = true;
				ResyncMsg M;
				M.LedgerSize = Eco->GetLedger().size();
				Ch.Send(MsgType::EconomyResync, M);
				return;
			}
			++Stats.LedgerApplied;
			Listener->OnLedgerRecord(Record);
			if (Record.Request.Id.Player == Me) Listener->OnTxResult(Record);
		}

		bool Handle(MsgType Type, const std::vector<uint8_t>& Payload)
		{
			switch (Type)
			{
			case MsgType::Welcome:
			{
				WelcomeMsg M;
				if (!DecodePayload(Payload, M) || M.Protocol != kProtocolVersion) return false;
				bWelcomed = true;
				Me = M.Player;
				StrokeOffset = M.NextStrokeSeq > 0 ? M.NextStrokeSeq - 1 : 0;
				NextTx = M.NextTxSeq > 0 ? M.NextTxSeq : 1;
				Listener->OnWelcome(Me);
				return true;
			}
			case MsgType::Refused:
			{
				RefusedMsg M;
				if (!DecodePayload(Payload, M)) return false;
				bRefused = true;
				bReady = false;
				Listener->OnRefused(M.Reason);
				return true;
			}
			case MsgType::EconomySnapshot:
			{
				BlobMsg M;
				if (!DecodePayload(Payload, M)) return false;
				bAwaitingEconomy = false;
				if (Cores.Economy)
				{
					const Pan::Economy::LoadReport Report = Cores.Economy->Load(M.Bytes);
					if (!Report.bOk) return false;
				}
				return true;
			}
			case MsgType::CellTable:
			{
				CellTableMsg M;
				if (!DecodePayload(Payload, M)) return false;
				for (const CellValue& C : M.Cells) Cores.Mask->SetCellCleaned(C.Cell, C.CleanedCm2);
				Team = M.TeamCleanedCm2;
				return true;
			}
			case MsgType::Reserve:
			{
				ReserveMsg M;
				if (!DecodePayload(Payload, M)) return false;
				Listener->OnReserve(M.ReserveG);
				return true;
			}
			case MsgType::Ready:
			{
				ReadyMsg M;
				if (!DecodePayload(Payload, M)) return false;
				bReady = true;
				Team = M.TeamCleanedCm2;
				Listener->OnReady();
				return true;
			}
			case MsgType::MapCoverage:
			{
				++Stats.MapMessages;
				Stats.MapBytes += Payload.size();
				Listener->OnMapCoverage(Payload);
				return true;
			}
			case MsgType::Footprint:
			{
				Listener->OnFootprint(Payload);
				return true;
			}
			case MsgType::FootprintTile:
			{
				if (Payload.size() < 8) return false;
				uint64_t Tile = 0;
				for (int B = 0; B < 8; ++B) Tile |= uint64_t(Payload[size_t(B)]) << (8 * B);
				if (!Held.count(MaskTileId(Tile))) return true;  // tuile rendue ou ignorée entre-temps
				Listener->OnFootprintTile(MaskTileId(Tile), Payload.data() + 8, Payload.size() - 8);
				return true;
			}
			case MsgType::ReplStroke:
			{
				ReplicatedStroke M;
				if (!DecodePayload(Payload, M)) return false;
				++Stats.StrokesReplayed;
				const CleanResult R = Cores.Mask->ApplyStroke(M.Stroke, M.Limits);
				if (R.Refusal == CleanRefusal::NotLoaded) ++Stats.ReplayNotLoaded;
				else if (!R.IsAccepted()) ++Stats.ReplayOtherRefusal;
				Listener->OnStrokeReplayed(M, R);
				return true;
			}
			case MsgType::StrokeResult:
			{
				StrokeResultMsg M;
				if (!DecodePayload(Payload, M)) return false;
				if (M.Result.Stroke.Seq > StrokeOffset) M.Result.Stroke.Seq -= StrokeOffset;
				Listener->OnStrokeResult(M.Result, M.ReserveG);
				return true;
			}
			case MsgType::LedgerRecord:
			{
				TxRecord M;
				if (!DecodePayload(Payload, M)) return false;
				OnLedger(M);
				return true;
			}
			case MsgType::TxResult:
			{
				TxRecord M;
				if (!DecodePayload(Payload, M)) return false;
				Listener->OnTxResult(M);
				return true;
			}
			case MsgType::BuildResult:
			{
				BuildResultMsg M;
				if (!DecodePayload(Payload, M)) return false;
				Listener->OnBuildResult(M);
				return true;
			}
			case MsgType::HqSnapshot:
			{
				BlobMsg M;
				if (!DecodePayload(Payload, M)) return false;
				++Stats.HqSnapshots;
				bool bApplied = false;
				if (Cores.Hq)
				{
					bApplied = Cores.Hq->ApplySnapshot(M.Bytes);
					if (!bApplied) ++Stats.HqSnapshotFailures;
				}
				Listener->OnHqSnapshot(M.Bytes, bApplied);
				return true;
			}
			case MsgType::UnloadResult:
			{
				UnloadResultMsg M;
				if (!DecodePayload(Payload, M)) return false;
				Listener->OnUnloadResult(M);
				Listener->OnReserve(M.ReserveG);
				return true;
			}
			case MsgType::TileData:
			{
				TileDataMsg M;
				if (!DecodePayload(Payload, M)) return false;
				if (!Awaiting.erase(M.Tile))
				{
					++Stats.TilesIgnored;  // rendue entre-temps
					return true;
				}
				if (M.Blob.empty() || !Cores.Mask->ImportTile(M.Blob)) return false;
				++Stats.TilesReceived;
				Held.insert(M.Tile);
				if (M.Cell != kNoCell) Cores.Mask->SetCellCleaned(M.Cell, M.CellCleanedCm2);
				return true;
			}
			case MsgType::TileCheck:
			{
				TileCheckMsg M;
				if (!DecodePayload(Payload, M)) return false;
				if (!Held.count(M.Tile)) return true;
				if (Cores.Mask->TileHash(M.Tile) == M.Hash)
				{
					++Stats.TileChecksOk;
					return true;
				}
				// La copie locale a décroché (marge d'une tuile voisine absente,
				// zone interdite vue autrement...) : on la redemande.
				++Stats.TileResyncs;
				Held.erase(M.Tile);
				Awaiting.insert(M.Tile);
				RequestTiles(std::vector<MaskTileId>{ M.Tile });
				return true;
			}
			case MsgType::Event:
			{
				GameEvent M;
				if (!DecodePayload(Payload, M)) return false;
				if (Cores.Events) Cores.Events->OnGameEvent(M);
				return true;
			}
			default:
				return false;
			}
		}
	};

	ClientSession::ClientSession(const ClientCores& InCores, IClientListener* InListener, const ClientConfig& InConfig)
		: P(new Impl(InCores, InListener, InConfig))
	{
	}

	ClientSession::~ClientSession() = default;

	void ClientSession::Start(uint64_t PlayerKey)
	{
		if (P->bStarted) return;
		P->bStarted = true;
		HelloMsg M;
		M.PlayerKey = PlayerKey;
		P->Ch.Send(MsgType::Hello, M);
	}

	void ClientSession::Leave()
	{
		if (!P->bStarted) return;
		P->Ch.SendEmpty(MsgType::Bye);
		P->bReady = false;
	}

	void ClientSession::Receive(const uint8_t* Data, size_t Size, GameTimeMs Now)
	{
		(void)Now;
		if (!P->Ch.Feed(Data, Size)) ++P->Stats.BadMessages;
		MsgType Type = MsgType::None;
		std::vector<uint8_t> Payload;
		while (P->Ch.Pop(Type, Payload))
		{
			if (!P->Handle(Type, Payload)) ++P->Stats.BadMessages;
		}
	}

	bool ClientSession::TakePacket(std::vector<uint8_t>& Out)
	{
		return P->Ch.TakePacket(Out);
	}

	void ClientSession::Tick(GameTimeMs Now)
	{
		(void)Now;
		if (!P->bReady) return;
		// Toutes les tuiles chargées sur cette machine (le rayon couvre la Lune).
		P->Cores.Mask->TilesNear(Vec3d{ kMoonRadiusM, 0.0, 0.0 }, 1.0e7, P->Loaded);
		std::set<MaskTileId> Loaded(P->Loaded.begin(), P->Loaded.end());
		std::vector<MaskTileId> Request, Release;
		for (const MaskTileId Tile : Loaded)
		{
			if (!P->Held.count(Tile) && !P->Awaiting.count(Tile))
			{
				P->Awaiting.insert(Tile);
				Request.push_back(Tile);
			}
		}
		for (auto It = P->Held.begin(); It != P->Held.end();)
		{
			if (!Loaded.count(*It))
			{
				Release.push_back(*It);
				P->Listener->OnTileReleased(*It);
				It = P->Held.erase(It);
			}
			else
			{
				++It;
			}
		}
		for (auto It = P->Awaiting.begin(); It != P->Awaiting.end();)
		{
			if (!Loaded.count(*It))
			{
				Release.push_back(*It);
				It = P->Awaiting.erase(It);
			}
			else
			{
				++It;
			}
		}
		if (!Release.empty())
		{
			TileListMsg M;
			M.Tiles = Release;
			P->Ch.Send(MsgType::TileRelease, M);
		}
		P->RequestTiles(Request);
	}

	bool ClientSession::IsReady() const { return P->bReady; }
	uint32_t ClientSession::StrokeSeqOffset() const { return P->StrokeOffset; }
	bool ClientSession::IsRefused() const { return P->bRefused; }
	PlayerId ClientSession::Player() const { return P->Me; }

	bool ClientSession::SendStroke(const CleanStroke& Stroke)
	{
		if (!P->bReady || Stroke.Id.Seq == 0)
		{
			++P->Stats.StrokesDropped;
			return false;
		}
		CleanStroke S = Stroke;
		S.Id.Player = P->Me;
		S.Id.Seq = Stroke.Id.Seq + P->StrokeOffset;
		P->Ch.Send(MsgType::Stroke, S);
		++P->Stats.StrokesSent;
		return true;
	}

	uint32_t ClientSession::AllocateTxSeq()
	{
		return P->bWelcomed ? P->NextTx++ : 0;
	}

	bool ClientSession::SendTx(const TxRequest& Request)
	{
		if (!P->bReady || Request.Id.Seq == 0) return false;
		TxRequest R = Request;
		R.Id.Player = P->Me;
		P->Ch.Send(MsgType::Tx, R);
		return true;
	}

	bool ClientSession::SendUnload(const UnloadMsg& Request)
	{
		if (!P->bReady || Request.Id.Seq == 0) return false;
		UnloadMsg R = Request;
		R.Id.Player = P->Me;
		P->Ch.Send(MsgType::Unload, R);
		return true;
	}

	bool ClientSession::SendBuild(const BuildMsg& Request)
	{
		if (!P->bReady || Request.Id.Seq == 0) return false;
		BuildMsg R = Request;
		R.Id.Player = P->Me;
		P->Ch.Send(MsgType::Build, R);
		return true;
	}

	AreaCm2 ClientSession::TeamCleanedCm2() const { return P->Team; }
	size_t ClientSession::TilesAwaited() const { return P->Awaiting.size(); }
	size_t ClientSession::TilesHeld() const { return P->Held.size(); }
	bool ClientSession::HoldsTile(MaskTileId Tile) const { return P->Held.count(Tile) != 0; }
	const ClientStats& ClientSession::Stats() const { return P->Stats; }
	const ChannelStats& ClientSession::ChannelCounters() const { return P->Ch.Stats(); }
}
