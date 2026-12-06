// Pansélinos - Coop du gameplay (lot E0-10) : côté hôte. Voir Public/Coop/PanCoopHost.h.
#include "Coop/PanCoopHost.h"

#include "CleaningTools/PanPlayerTools.h"
#include "Cleanliness/PanCleanliness.h"
#include "Depot/PanDepot.h"
#include "Economy/PanEconomyAuthority.h"

#include "PanCoopGeometry.h"

#include <algorithm>
#include <deque>

namespace Pan::Coop
{
	using namespace Pan::Contracts;

	namespace
	{
		constexpr char kSaveMagic[4] = { 'P', 'C', 'O', 'O' };
		constexpr uint32_t kSaveVersion = 1;

		/** Tuiles en attente au plus par joueur (une résidence de 160 m en compte ~200). */
		constexpr size_t kMaxPendingTiles = 4096;

		struct HeldTile
		{
			Vec3d Center;
			double HalfDiagM = 0.0;
			bool bDirty = false;  // touchée par un passage envoyé depuis le dernier contrôle
		};

		struct Conn
		{
			explicit Conn(size_t MaxPacket) : Ch(MaxPacket) {}
			Channel Ch;
			PlayerId Player = kNoPlayer;
			bool bArrived = false;
			bool bClose = false;
			std::map<MaskTileId, HeldTile> Held;
			std::deque<MaskTileId> Pending;
			std::set<MaskTileId> PendingSet;
			int64_t TileTokens = 0;
			GameTimeMs LastTokenMs = 0;
			bool bTokensStarted = false;
			GameTimeMs NextCheckMs = 0;
			// Format compact (un état par sens)
			StrokeCodec CodecIn;
			StrokeCodec CodecOut;
			// Multi-hôte
			bool bAwaitingArrival = false;   // Hello reçu, la Vérité n'a pas encore répondu
			uint64_t PendingKey = 0;
			bool bRedirected = false;        // RedirectPlayer envoyé : le Bye qui suit est une bascule
		};

		struct Sample
		{
			GameTimeMs TimeMs = 0;
			Vec3d Feet;
		};
	}

	struct HostSession::Impl : public IGameEventSink
	{
		HostCores Cores;
		HostConfig Config;
		std::map<ConnectionId, Conn> Conns;
		ConnectionId NextConn = 1;
		std::map<uint64_t, PlayerRecord> ByKey;     // clé -> joueur
		std::map<PlayerId, uint64_t> KeyOf;         // joueur -> clé
		PlayerId NextPlayer = 1;
		PlayerId LocalPlayer = kNoPlayer;
		std::set<PlayerId> Present;
		std::map<PlayerId, std::deque<Sample>> Positions;
		std::map<CellId, AreaCm2> Cells;
		uint64_t Order = 0;
		GameTimeMs NextCellMs = 0;
		size_t LedgerFlushed = 0;
		HostStats Stats;
		std::vector<Pan::Cleanliness::CellDelta> DeltaScratch;
		std::map<uint64_t, std::pair<PlayerId, uint32_t>> TxPending;  // commandes transmises à la Vérité (clé de CommandId -> joueur, envois en attente)
		uint64_t LocalKey = 0;
		std::set<MaskTileId> InterestScratch;

		Impl(const HostCores& InCores, const HostConfig& InConfig) : Cores(InCores), Config(InConfig) {}

		IZoneHooks* Zone() const { return Cores.Zone; }
		bool IsTruth() const { return !Cores.Zone || Cores.Zone->IsTruth(); }

		AreaCm2 Team() const
		{
			const AreaCm2 Local = Cores.Mask->TeamCleanedCm2();
			return Cores.Zone ? Cores.Zone->TeamCleanedCm2(Local) : Local;
		}

		bool ForeignTile(MaskTileId Tile) const
		{
			return Cores.Zone && !Cores.Zone->OwnsTile(Tile);
		}

		// Joueurs ---------------------------------------------------------------

		PlayerRecord& RecordFor(uint64_t Key)
		{
			auto It = ByKey.find(Key);
			if (It != ByKey.end()) return It->second;
			PlayerRecord R;
			R.PlayerKey = Key;
			R.Player = NextPlayer++;
			KeyOf[R.Player] = Key;
			return ByKey.emplace(Key, R).first->second;
		}

		/** Multi-hôte : joueur tel que la Vérité (et la bascule) le décrit. */
		PlayerRecord& AdoptArrival(uint64_t Key, const IZoneHooks::Arrival& A)
		{
			auto It = ByKey.find(Key);
			if (It == ByKey.end())
			{
				PlayerRecord R;
				R.PlayerKey = Key;
				R.Player = A.Player;
				It = ByKey.emplace(Key, R).first;
			}
			PlayerRecord& R = It->second;
			if (R.Player != A.Player)
			{
				KeyOf.erase(R.Player);
				R.Player = A.Player;
			}
			KeyOf[R.Player] = Key;
			NextPlayer = std::max(NextPlayer, PlayerId(A.Player + 1));
			R.MaxStrokeSeq = std::max(R.MaxStrokeSeq, A.MaxStrokeSeq);
			R.MaxTxSeq = std::max(R.MaxTxSeq, A.MaxTxSeq);
			Pan::CleaningTools::Reserve& Res = Cores.Tools->ReserveOf(R.Player);
			if (A.ReserveCapacityG > 0) Res.SetCapacity(A.ReserveCapacityG);
			if (A.ReserveG > 0)
			{
				Res.TakeAll();
				Res.Add(A.ReserveG);
			}
			return R;
		}

		PlayerRecord* FindRecord(PlayerId Player)
		{
			const auto K = KeyOf.find(Player);
			if (K == KeyOf.end()) return nullptr;
			const auto It = ByKey.find(K->second);
			return It == ByKey.end() ? nullptr : &It->second;
		}

		/** Séquence de transaction la plus haute de ce joueur dans le registre
		 *  (repli si la sauvegarde de la coop manque). */
		uint32_t MaxLedgerSeq(PlayerId Player) const
		{
			uint32_t Max = 0;
			for (const TxRecord& R : Cores.Economy->GetLedger())
			{
				if (R.Request.Id.Player == Player) Max = std::max(Max, R.Request.Id.Seq);
			}
			return Max;
		}

		void NoteStrokeSeq(PlayerId Player, uint32_t Seq)
		{
			if (PlayerRecord* R = FindRecord(Player)) R->MaxStrokeSeq = std::max(R->MaxStrokeSeq, Seq);
		}

		void NoteTxSeq(PlayerId Player, uint32_t Seq)
		{
			if (PlayerRecord* R = FindRecord(Player)) R->MaxTxSeq = std::max(R->MaxTxSeq, Seq);
		}

		void Emit(GameEventType Type, PlayerId Player, GameTimeMs Now, int64_t Value, uint64_t Ref, const Vec3d* Where)
		{
			if (!Cores.Events) return;
			GameEvent E;
			E.Type = Type;
			E.Player = Player;
			E.TimeMs = Now;
			E.Value = Value;
			E.Ref = Ref;
			if (Where)
			{
				E.bHasWhere = true;
				E.Where = *Where;
			}
			Cores.Events->OnGameEvent(E);
		}

		// Diffusion -------------------------------------------------------------

		template <class T>
		void SendToArrived(MsgType Type, const T& Message)
		{
			std::vector<uint8_t> Payload;
			ByteWriter W(Payload);
			Encode(W, Message);
			for (auto& Entry : Conns)
			{
				if (Entry.second.bArrived && !Entry.second.bClose) Entry.second.Ch.Push(Type, Payload);
			}
		}

		template <class T>
		void SendToPlayer(PlayerId Player, MsgType Type, const T& Message)
		{
			for (auto& Entry : Conns)
			{
				if (Entry.second.bArrived && !Entry.second.bClose && Entry.second.Player == Player) Entry.second.Ch.Send(Type, Message);
			}
		}

		void OnGameEvent(const GameEvent& Event) override
		{
			const GameEventInfo* Info = FindGameEventInfo(Event.Type);
			if (!Info || Info->Scope != EventScope::Host) return;
			if (Cores.Zone)
			{
				// Multi-hôte : les paliers d'équipe viennent de la Vérité (RelayEvent),
				// pas du cumul partiel de cet hôte ; un passage transmis à un autre
				// hôte (rien à nous dessous) n'est pas un refus pour le joueur.
				if (Event.Type == GameEventType::FirstSquareMeter || Event.Type == GameEventType::CleanedAreaMilestone) return;
				if (Event.Type == GameEventType::StrokeRefused && Event.Value == int64_t(CleanRefusal::NotLoaded)) return;
			}
			if (Event.Type == GameEventType::StrokeRefused && Event.Player != kNoPlayer)
			{
				SendToPlayer(Event.Player, MsgType::Event, Event);
				return;
			}
			SendToArrived(MsgType::Event, Event);
		}

		void FlushLedger()
		{
			const std::vector<TxRecord>& Ledger = Cores.Economy->GetLedger();
			bool bPurchase = false;
			while (LedgerFlushed < Ledger.size())
			{
				const TxRecord& R = Ledger[LedgerFlushed++];
				bPurchase = bPurchase || R.Request.Kind == TxKind::Purchase;
				SendToArrived(MsgType::LedgerRecord, R);
				for (const auto& Entry : Conns)
				{
					if (Entry.second.bArrived && !Entry.second.bClose) ++Stats.LedgerRecordsSent;
				}
			}
			// Les achats changent les outils débloqués et les modificateurs.
			if (bPurchase) Cores.Tools->SyncEconomy(Cores.Economy);
		}

		void FlushCells(GameTimeMs Now, bool bForce)
		{
			if (!bForce && Now < NextCellMs) return;
			NextCellMs = Now + Config.CellPeriodMs;
			Cores.Mask->TakeCellDeltas(DeltaScratch);
			if (DeltaScratch.empty()) return;
			CellTableMsg M;
			M.bFull = false;
			M.Cells.reserve(DeltaScratch.size());
			for (const Pan::Cleanliness::CellDelta& D : DeltaScratch)
			{
				Cells[D.Cell] = D.CleanedCm2;
				M.Cells.push_back(CellValue{ D.Cell, D.CleanedCm2 });
			}
			if (Cores.Zone) Cores.Zone->OnCellDeltas(M.Cells);
			M.TeamCleanedCm2 = Team();
			SendToArrived(MsgType::CellTable, M);
		}

		// Passages --------------------------------------------------------------

		bool InReach(PlayerId Player, const CleanStroke& Stroke, GameTimeMs Now) const
		{
			const auto It = Positions.find(Player);
			if (It == Positions.end() || It->second.empty()) return false;
			const std::deque<Sample>& H = It->second;
			for (size_t I = 0; I < H.size(); ++I)
			{
				const bool bRecent = H[I].TimeMs + Config.ReachWindowMs >= Now || I + 1 == H.size();
				if (bRecent && Geometry::WithinReach(H[I].Feet, Stroke, Config.ReachM)) return true;
			}
			return false;
		}

		void Broadcast(const ReplicatedStroke& Repl)
		{
			std::vector<uint8_t> Payload;
			if (!Config.bCompactStrokes)
			{
				ByteWriter W(Payload);
				Encode(W, Repl);
			}
			for (auto& Entry : Conns)
			{
				Conn& C = Entry.second;
				if (!C.bArrived || C.bClose) continue;
				bool bAny = false;
				for (auto& Tile : C.Held)
				{
					if (Geometry::StrokeMayTouch(Repl.Stroke, Tile.second.Center, Tile.second.HalfDiagM, Config.InterestMarginM))
					{
						Tile.second.bDirty = true;
						bAny = true;
					}
				}
				if (bAny)
				{
					if (Config.bCompactStrokes)
					{
						// L'écart se code par rapport au passage précédent dans CE canal.
						std::vector<uint8_t> Compact;
						ByteWriter W(Compact);
						EncodeCompact(W, Repl, C.CodecOut);
						C.Ch.Push(MsgType::ReplStrokeQ, Compact);
					}
					else
					{
						C.Ch.Push(MsgType::ReplStroke, Payload);
					}
					++Stats.StrokesSent;
				}
				else
				{
					++Stats.StrokesFiltered;
				}
			}
		}

		CleanResult HandleStroke(PlayerId Player, Conn* Origin, const CleanStroke& Stroke, GameTimeMs Now)
		{
			++Stats.StrokesReceived;
			NoteStrokeSeq(Player, Stroke.Id.Seq);
			CleanResult Result;
			Result.Stroke = Stroke.Id;
			if (!InReach(Player, Stroke, Now))
			{
				++Stats.StrokesOutOfReach;
				Result.Refusal = CleanRefusal::OutOfReach;
				// Comme les refus de E0-1 : passage_refuse, émis par l'hôte.
				Emit(GameEventType::StrokeRefused, Player, Now, int64_t(CleanRefusal::OutOfReach), uint64_t(Stroke.Tool), &Stroke.To);
			}
			else
			{
				ReplicatedStroke Repl;
				const StrokeLimits Limits = Cores.Zone ? Cores.Tools->LimitsFor(Player, Stroke.Tool) : StrokeLimits{};
				Result = Cores.Tools->ProcessStroke(Stroke, *Cores.Mask, &Repl);
				if (Result.IsAccepted())
				{
					++Stats.StrokesAccepted;
					Order = Repl.HostOrder;
					Broadcast(Repl);
					if (Cores.Zone) Cores.Zone->OnLocalStroke(Repl, Result);
				}
				else if (Cores.Zone && Result.Refusal == CleanRefusal::NotLoaded)
				{
					// Rien à nous sous le passage : il part à l'hôte propriétaire, qui
					// comptera et rendra la poussière (CreditDust). Les joueurs d'ici
					// qui tiennent une copie des tuiles le rejouent aussi. Pour le
					// joueur, c'est un passage accepté (Proposition).
					++Stats.ForwardedOnly;
					Repl.HostOrder = Order;
					Repl.Stroke = Stroke;
					Repl.Limits = Limits;
					Broadcast(Repl);
					Result = CleanResult{};
					Result.Stroke = Stroke.Id;
					Result.Flags = CleanFlag_AlreadyClean;
					Cores.Zone->OnLocalStroke(Repl, Result);
				}
			}
			if (Origin)
			{
				StrokeResultMsg M;
				M.Result = Result;
				M.ReserveG = Cores.Tools->ReserveOf(Player).AmountG();
				Origin->Ch.Send(MsgType::StrokeResult, M);
			}
			return Result;
		}

		// Transactions ----------------------------------------------------------

		TxRecord HandleTx(PlayerId Player, Conn* Origin, const TxRequest& Request)
		{
			++Stats.TxReceived;
			NoteTxSeq(Player, Request.Id.Seq);
			if (!IsTruth())
			{
				// La Vérité juge ; son issue revient par OnTxOutcome.
				++Stats.TxForwarded;
				auto& Pending = TxPending[Request.Id.Key()];
				Pending.first = Player;
				++Pending.second;
				Cores.Zone->ForwardTx(Request);
				TxRecord Waiting;
				Waiting.Request = Request;
				Waiting.Status = TxStatus::NotAuthority;  // pas encore jugée
				(void)Origin;
				return Waiting;
			}
			const size_t Before = Cores.Economy->GetLedger().size();
			const TxRecord Record = Cores.Economy->Submit(Request);
			const bool bNew = Record.IsAccepted() && Record.LedgerIndex > Before;
			FlushLedger();
			// Une commande acceptée pour la première fois arrive au joueur par le
			// registre ; une commande refusée ou rejouée, par un résultat à lui seul.
			if (!bNew && Origin) Origin->Ch.Send(MsgType::TxResult, Record);
			return Record;
		}

		UnloadResultMsg HandleUnload(PlayerId Player, Conn* Origin, const UnloadMsg& Request)
		{
			++Stats.UnloadsReceived;
			NoteTxSeq(Player, Request.Id.Seq);
			UnloadResultMsg M;
			M.Id = Request.Id;
			M.Depot = Request.Depot;
			Pan::Depot::Depot* Target = nullptr;
			for (Pan::Depot::Depot* D : Cores.Depots)
			{
				if (D && D->Config().Depot == Request.Depot) Target = D;
			}
			Pan::CleaningTools::Reserve& Res = Cores.Tools->ReserveOf(Player);
			if (!Target)
			{
				M.Status = UnloadStatusWire::NoDepot;
			}
			else
			{
				Vec3d Feet;  // centre de la Lune : hors de portée de tout dépôt
				const auto It = Positions.find(Player);
				if (It != Positions.end() && !It->second.empty()) Feet = It->second.back().Feet;
				Pan::Depot::UnloadRequest Req;
				Req.Id = Request.Id;
				Req.Depot = Request.Depot;
				Req.TimeMs = Request.TimeMs;
				IEconomyAuthority& Eco = IsTruth() ? static_cast<IEconomyAuthority&>(*Cores.Economy) : Cores.Zone->DepotEconomy();
				const Pan::Depot::UnloadResult R = Target->Unload(Req, Feet, Res, Eco, Cores.Events);
				M.Status = static_cast<UnloadStatusWire>(R.Status);
				M.bReplayed = R.bReplayed;
				M.DepositedG = R.DepositedG;
				M.SoldG = R.SoldG;
				M.ExpectedCredits = R.ExpectedCredits;
				M.SaleLedgerIndex = R.bHasSale && R.Sale.IsAccepted() ? R.Sale.LedgerIndex : 0;
				M.StockAfterG = R.StockAfterG;
			}
			M.ReserveG = Res.AmountG();
			FlushLedger();
			if (Origin) Origin->Ch.Send(MsgType::UnloadResult, M);
			return M;
		}

		// Tuiles ------------------------------------------------------------------

		void ServeTiles(Conn& C, GameTimeMs Now)
		{
			if (!C.bTokensStarted)
			{
				C.bTokensStarted = true;
				C.LastTokenMs = Now;
				C.TileTokens = int64_t(Config.TileBurstBytes);
			}
			if (Now > C.LastTokenMs)
			{
				const int64_t Refill = (Now - C.LastTokenMs) * int64_t(Config.TileBytesPerSecond) / 1000;
				C.TileTokens = std::min<int64_t>(C.TileTokens + Refill, int64_t(Config.TileBurstBytes));
				C.LastTokenMs = Now;
			}
			size_t Deferred = 0;
			while (C.Pending.size() > Deferred && C.TileTokens > 0)
			{
				const MaskTileId Tile = C.Pending.front();
				C.Pending.pop_front();
				if (ForeignTile(Tile) && (!Cores.Mask->IsTileLoaded(Tile) || !Cores.Zone->ForeignTileReady(Tile)))
				{
					// Tuile d'un autre hôte pas encore reçue ici : elle attend.
					C.Pending.push_back(Tile);
					++Deferred;
					continue;
				}
				C.PendingSet.erase(Tile);
				TileDataMsg M;
				M.Tile = Tile;
				M.HostOrder = Order;
				MaskTileFrame Frame;
				// Une tuile au repos se recharge telle que l'hôte l'a gardée ; une
				// tuile jamais vue se crée vierge (avec ses zones interdites).
				if (Cores.Mask->LoadTile(Tile) && Cores.Mask->GetTileFrame(Tile, Frame) && Cores.Mask->ExportTile(Tile, M.Blob))
				{
					M.Cell = Pan::Cleanliness::CleanlinessAuthority::CellOfTile(Tile);
					CellView View;
					if (Cores.Mask->GetCellView(M.Cell, View)) M.CellCleanedCm2 = View.CleanedCm2;
					HeldTile& H = C.Held[Tile];
					H.Center = Geometry::TileCenter(Frame);
					H.HalfDiagM = Geometry::TileHalfDiagonalM(Frame);
					H.bDirty = false;
				}
				else
				{
					M.Blob.clear();  // identifiant qui n'est pas une tuile
				}
				C.TileTokens -= int64_t(M.Blob.size() + 48);
				++Stats.TilesSent;
				Stats.TileBytesSent += M.Blob.size();
				C.Ch.Send(MsgType::TileData, M);
			}
		}

		void CheckTiles(Conn& C, GameTimeMs Now)
		{
			if (Now < C.NextCheckMs) return;
			C.NextCheckMs = Now + Config.TileCheckPeriodMs;
			uint32_t Sent = 0;
			for (auto& Entry : C.Held)
			{
				if (Sent >= Config.TileChecksPerPeriod) break;
				if (!Entry.second.bDirty) continue;
				// Copie d'un autre hôte en cours de (re)chargement : contrôlée plus tard.
				if (ForeignTile(Entry.first) && !Cores.Zone->ForeignTileReady(Entry.first)) continue;
				Entry.second.bDirty = false;
				const uint64_t Hash = Cores.Mask->TileHash(Entry.first);
				if (Hash == 0) continue;  // plus chargée chez l'hôte
				C.Ch.Send(MsgType::TileCheck, TileCheckMsg{ Entry.first, Hash });
				++Stats.TileChecksSent;
				++Sent;
			}
		}

		// Arrivée -----------------------------------------------------------------

		bool KeyConnected(uint64_t Key) const
		{
			const auto R = ByKey.find(Key);
			if (R == ByKey.end()) return false;
			if (R->second.Player == LocalPlayer) return true;
			for (const auto& Entry : Conns)
			{
				if (Entry.second.bArrived && !Entry.second.bClose && Entry.second.Player == R->second.Player) return true;
			}
			return false;
		}

		uint32_t NumArrived() const
		{
			uint32_t N = 0;
			for (const auto& Entry : Conns) N += (Entry.second.bArrived && !Entry.second.bClose) ? 1u : 0u;
			return N;
		}

		void Refuse(Conn& C, RefuseReason Why)
		{
			RefusedMsg M;
			M.Reason = Why;
			C.Ch.Send(MsgType::Refused, M);
			C.bClose = true;
		}

		void HandleHello(Conn& C, const HelloMsg& Hello, GameTimeMs Now)
		{
			if (Hello.Protocol != kProtocolVersion || Hello.Contracts != Pan::Contracts::kVersion)
			{
				Refuse(C, RefuseReason::ProtocolMismatch);
				return;
			}
			if (KeyConnected(Hello.PlayerKey))
			{
				Refuse(C, RefuseReason::AlreadyConnected);
				return;
			}
			if (NumArrived() >= Config.MaxClients)
			{
				Refuse(C, RefuseReason::Full);
				return;
			}
			PlayerRecord* Rec = nullptr;
			if (Cores.Zone)
			{
				// Multi-hôte : l'identifiant vient de la Vérité, et une bascule
				// apporte les séquences et la réserve.
				IZoneHooks::Arrival A;
				const IZoneHooks::ArrivalStatus Status = Cores.Zone->ResolveArrival(Hello.PlayerKey, A);
				if (Status == IZoneHooks::ArrivalStatus::Pending)
				{
					C.bAwaitingArrival = true;
					C.PendingKey = Hello.PlayerKey;
					return;
				}
				C.bAwaitingArrival = false;
				if (Status == IZoneHooks::ArrivalStatus::Refuse)
				{
					Refuse(C, RefuseReason::AlreadyConnected);
					return;
				}
				Rec = &AdoptArrival(Hello.PlayerKey, A);
			}
			else
			{
				Rec = &RecordFor(Hello.PlayerKey);
			}
			PlayerRecord& R = *Rec;
			R.MaxTxSeq = std::max(R.MaxTxSeq, MaxLedgerSeq(R.Player));
			C.Player = R.Player;

			// Ce qui précède part d'abord aux autres, pour que l'instantané et le
			// flux qui suit se raccordent sans trou ni doublon.
			FlushLedger();
			FlushCells(Now, true);

			WelcomeMsg W;
			W.Player = R.Player;
			W.NextStrokeSeq = R.MaxStrokeSeq + 1;
			W.NextTxSeq = R.MaxTxSeq + 1;
			W.HostTimeMs = Now;
			C.Ch.Send(MsgType::Welcome, W);

			BlobMsg Economy;
			Economy.Bytes = Cores.Economy->Save();
			C.Ch.Send(MsgType::EconomySnapshot, Economy);

			CellTableMsg Table;
			Table.bFull = true;
			Table.TeamCleanedCm2 = Team();
			Table.Cells.reserve(Cells.size());
			for (const auto& Entry : Cells) Table.Cells.push_back(CellValue{ Entry.first, Entry.second });
			C.Ch.Send(MsgType::CellTable, Table);

			C.Ch.Send(MsgType::Reserve, ReserveMsg{ Cores.Tools->ReserveOf(R.Player).AmountG() });

			C.bArrived = true;
			Present.insert(R.Player);
			ReadyMsg Ready;
			Ready.HostOrder = Order;
			Ready.LedgerSize = Cores.Economy->GetLedger().size();
			Ready.TeamCleanedCm2 = Table.TeamCleanedCm2;
			Ready.NumPlayers = uint32_t(Present.size());
			C.Ch.Send(MsgType::Ready, Ready);
			C.NextCheckMs = Now + Config.TileCheckPeriodMs;

			Emit(GameEventType::PlayerJoined, R.Player, Now, int64_t(Present.size()), 0, nullptr);
		}

		void Dispatch(Conn& C, MsgType Type, const std::vector<uint8_t>& Payload, GameTimeMs Now)
		{
			if (C.bClose) return;
			if (!C.bArrived)
			{
				if (C.bAwaitingArrival)
				{
					// Le joueur attend la Vérité : il n'envoie rien d'autre avant Welcome.
					++Stats.BadMessages;
					return;
				}
				HelloMsg Hello;
				if (Type == MsgType::Hello && DecodePayload(Payload, Hello))
				{
					HandleHello(C, Hello, Now);
				}
				else
				{
					++Stats.BadMessages;
					Refuse(C, RefuseReason::NotHello);
				}
				return;
			}
			switch (Type)
			{
			case MsgType::Stroke:
			{
				CleanStroke S;
				if (!DecodePayload(Payload, S)) break;
				if (S.Id.Player != C.Player)
				{
					++Stats.Spoofed;
					return;
				}
				HandleStroke(C.Player, &C, S, Now);
				return;
			}
			case MsgType::StrokeQ:
			{
				ByteReader R(Payload.data(), Payload.size());
				CleanStroke S;
				if (!DecodeCompact(R, C.Player, S, C.CodecIn) || !R.AtEnd()) break;
				HandleStroke(C.Player, &C, S, Now);
				return;
			}
			case MsgType::Tx:
			{
				TxRequest Request;
				if (!DecodePayload(Payload, Request)) break;
				if (Request.Id.Player != C.Player)
				{
					++Stats.Spoofed;
					return;
				}
				HandleTx(C.Player, &C, Request);
				return;
			}
			case MsgType::Unload:
			{
				UnloadMsg Request;
				if (!DecodePayload(Payload, Request)) break;
				if (Request.Id.Player != C.Player)
				{
					++Stats.Spoofed;
					return;
				}
				HandleUnload(C.Player, &C, Request);
				return;
			}
			case MsgType::TileRequest:
			{
				TileListMsg M;
				if (!DecodePayload(Payload, M)) break;
				for (const MaskTileId Tile : M.Tiles)
				{
					if (C.PendingSet.size() >= kMaxPendingTiles) break;
					if (C.PendingSet.insert(Tile).second) C.Pending.push_back(Tile);
				}
				return;
			}
			case MsgType::TileRelease:
			{
				TileListMsg M;
				if (!DecodePayload(Payload, M)) break;
				for (const MaskTileId Tile : M.Tiles)
				{
					C.Held.erase(Tile);
					if (C.PendingSet.erase(Tile)) C.Pending.erase(std::remove(C.Pending.begin(), C.Pending.end(), Tile), C.Pending.end());
				}
				return;
			}
			case MsgType::EconomyResync:
			{
				ResyncMsg M;
				if (!DecodePayload(Payload, M)) break;
				++Stats.EconomyResyncs;
				FlushLedger();
				BlobMsg Economy;
				Economy.Bytes = Cores.Economy->Save();
				C.Ch.Send(MsgType::EconomySnapshot, Economy);
				return;
			}
			case MsgType::Bye:
				C.bClose = true;
				return;
			case MsgType::Hello:
			default:
				break;
			}
			++Stats.BadMessages;
		}

		void Leave(Conn& C, GameTimeMs Now)
		{
			if (!C.bArrived) return;
			C.bArrived = false;
			const PlayerId Player = C.Player;
			Present.erase(Player);
			Positions.erase(Player);
			Emit(GameEventType::PlayerLeft, Player, Now, int64_t(Present.size()), 0, nullptr);
			if (Cores.Zone)
			{
				// La réserve part avec le joueur (bascule) ou est gardée par la Vérité.
				Pan::CleaningTools::Reserve& Res = Cores.Tools->ReserveOf(Player);
				const MassG Capacity = Res.CapacityG();
				const MassG Amount = Res.TakeAll();
				PlayerRecord Copy;
				if (const PlayerRecord* R = FindRecord(Player)) Copy = *R;
				Cores.Zone->OnDeparture(Copy, Amount, Capacity, C.bRedirected);
			}
		}
	};

	// ------------------------------------------------------------------------

	HostSession::HostSession(const HostCores& InCores, const HostConfig& InConfig)
		: P(new Impl(InCores, InConfig))
	{
		P->LedgerFlushed = P->Cores.Economy ? P->Cores.Economy->GetLedger().size() : 0;
	}

	HostSession::~HostSession() = default;

	ConnectionId HostSession::OpenConnection()
	{
		const ConnectionId Id = P->NextConn++;
		P->Conns.emplace(Id, Conn(P->Config.MaxPacketBytes));
		return Id;
	}

	void HostSession::CloseConnection(ConnectionId ConnId, GameTimeMs Now)
	{
		const auto It = P->Conns.find(ConnId);
		if (It == P->Conns.end()) return;
		P->Leave(It->second, Now);
		P->Conns.erase(It);
	}

	void HostSession::Receive(ConnectionId ConnId, const uint8_t* Data, size_t Size, GameTimeMs Now)
	{
		const auto It = P->Conns.find(ConnId);
		if (It == P->Conns.end()) return;
		Conn& C = It->second;
		if (!C.Ch.Feed(Data, Size)) ++P->Stats.BadMessages;
		MsgType Type = MsgType::None;
		std::vector<uint8_t> Payload;
		while (C.Ch.Pop(Type, Payload))
		{
			P->Dispatch(C, Type, Payload, Now);
		}
		if (C.bClose) P->Leave(C, Now);
	}

	bool HostSession::TakePacket(ConnectionId ConnId, std::vector<uint8_t>& Out)
	{
		const auto It = P->Conns.find(ConnId);
		if (It == P->Conns.end())
		{
			Out.clear();
			return false;
		}
		return It->second.Ch.TakePacket(Out);
	}

	PlayerId HostSession::PlayerOf(ConnectionId ConnId) const
	{
		const auto It = P->Conns.find(ConnId);
		return It == P->Conns.end() || !It->second.bArrived ? kNoPlayer : It->second.Player;
	}

	bool HostSession::ShouldClose(ConnectionId ConnId) const
	{
		const auto It = P->Conns.find(ConnId);
		return It == P->Conns.end() || It->second.bClose;
	}

	std::vector<ConnectionId> HostSession::Connections() const
	{
		std::vector<ConnectionId> Out;
		for (const auto& Entry : P->Conns) Out.push_back(Entry.first);
		return Out;
	}

	const ChannelStats* HostSession::ConnectionStats(ConnectionId ConnId) const
	{
		const auto It = P->Conns.find(ConnId);
		return It == P->Conns.end() ? nullptr : &It->second.Ch.Stats();
	}

	PlayerId HostSession::AddLocalPlayer(uint64_t PlayerKey, GameTimeMs Now)
	{
		if (P->LocalPlayer != kNoPlayer && P->LocalKey == PlayerKey) return P->LocalPlayer;
		PlayerRecord* Rec = nullptr;
		if (P->Cores.Zone)
		{
			IZoneHooks::Arrival A;
			if (P->Cores.Zone->ResolveArrival(PlayerKey, A) != IZoneHooks::ArrivalStatus::Ready) return kNoPlayer;
			Rec = &P->AdoptArrival(PlayerKey, A);
		}
		else
		{
			Rec = &P->RecordFor(PlayerKey);
		}
		P->LocalKey = PlayerKey;
		PlayerRecord& R = *Rec;
		R.MaxTxSeq = std::max(R.MaxTxSeq, P->MaxLedgerSeq(R.Player));
		P->LocalPlayer = R.Player;
		if (P->Present.insert(R.Player).second)
		{
			P->Emit(GameEventType::PlayerJoined, R.Player, Now, int64_t(P->Present.size()), 0, nullptr);
		}
		return R.Player;
	}

	uint32_t HostSession::NextStrokeSeq(PlayerId Player) const
	{
		const PlayerRecord* R = P->FindRecord(Player);
		return R ? R->MaxStrokeSeq + 1 : 1;
	}

	uint32_t HostSession::NextTxSeq(PlayerId Player) const
	{
		const PlayerRecord* R = P->FindRecord(Player);
		return R ? R->MaxTxSeq + 1 : 1;
	}

	CleanResult HostSession::SubmitLocalStroke(const CleanStroke& Stroke, GameTimeMs Now)
	{
		if (P->LocalPlayer == kNoPlayer || Stroke.Id.Player != P->LocalPlayer)
		{
			CleanResult R;
			R.Stroke = Stroke.Id;
			R.Refusal = CleanRefusal::Malformed;
			return R;
		}
		// Format compact : le passage est arrondi comme celui d'un joueur distant,
		// pour être diffusé sans perte.
		return P->HandleStroke(P->LocalPlayer, nullptr, P->Config.bCompactStrokes ? QuantizeStroke(Stroke) : Stroke, Now);
	}

	TxRecord HostSession::SubmitLocalTx(const TxRequest& Request, GameTimeMs Now)
	{
		(void)Now;
		if (P->LocalPlayer == kNoPlayer || Request.Id.Player != P->LocalPlayer)
		{
			TxRecord R;
			R.Request = Request;
			R.Status = TxStatus::UnknownTarget;
			return R;
		}
		return P->HandleTx(P->LocalPlayer, nullptr, Request);
	}

	UnloadResultMsg HostSession::SubmitLocalUnload(const UnloadMsg& Request, GameTimeMs Now)
	{
		(void)Now;
		if (P->LocalPlayer == kNoPlayer || Request.Id.Player != P->LocalPlayer)
		{
			UnloadResultMsg R;
			R.Id = Request.Id;
			R.Depot = Request.Depot;
			R.Status = UnloadStatusWire::Malformed;
			return R;
		}
		return P->HandleUnload(P->LocalPlayer, nullptr, Request);
	}

	void HostSession::SetPlayerPosition(PlayerId Player, const Vec3d& Feet, GameTimeMs Now)
	{
		std::deque<Sample>& H = P->Positions[Player];
		H.push_back(Sample{ Now, Feet });
		while (H.size() > 1 && H.front().TimeMs + P->Config.ReachWindowMs < Now) H.pop_front();
	}

	bool HostSession::GetPlayerPosition(PlayerId Player, Vec3d& Out) const
	{
		const auto It = P->Positions.find(Player);
		if (It == P->Positions.end() || It->second.empty()) return false;
		Out = It->second.back().Feet;
		return true;
	}

	IGameEventSink& HostSession::EventRelay()
	{
		return *P;
	}

	void HostSession::Tick(GameTimeMs Now)
	{
		if (P->Cores.Zone)
		{
			// Joueurs qui attendent la réponse de la Vérité.
			for (auto& Entry : P->Conns)
			{
				Conn& C = Entry.second;
				if (!C.bAwaitingArrival || C.bClose || C.bArrived) continue;
				HelloMsg Hello;
				Hello.PlayerKey = C.PendingKey;
				P->HandleHello(C, Hello, Now);
			}
		}
		P->FlushLedger();
		P->FlushCells(Now, false);
		for (auto& Entry : P->Conns)
		{
			Conn& C = Entry.second;
			if (!C.bArrived || C.bClose) continue;
			P->ServeTiles(C, Now);
			P->CheckTiles(C, Now);
		}
		if (P->Cores.Zone)
		{
			// Tuiles d'autres hôtes que nos joueurs tiennent ou attendent.
			std::set<MaskTileId>& Want = P->InterestScratch;
			Want.clear();
			for (const auto& Entry : P->Conns)
			{
				const Conn& C = Entry.second;
				if (!C.bArrived || C.bClose) continue;
				for (const auto& H : C.Held)
				{
					if (P->ForeignTile(H.first)) Want.insert(H.first);
				}
				for (const MaskTileId T : C.Pending)
				{
					if (P->ForeignTile(T)) Want.insert(T);
				}
			}
			P->Cores.Zone->SetClientInterest(Want);
		}
	}

	// Multi-hôte ---------------------------------------------------------------

	CleanResult HostSession::ApplyForeignStroke(const ReplicatedStroke& Stroke, GameTimeMs Now)
	{
		(void)Now;
		++P->Stats.ForeignStrokes;
		const CleanResult R = P->Cores.Mask->ApplyStroke(Stroke.Stroke, Stroke.Limits);
		ReplicatedStroke Repl = Stroke;
		Repl.HostOrder = P->Order;
		P->Broadcast(Repl);
		return R;
	}

	bool HostSession::ImportForeignTile(MaskTileId Tile, const std::vector<uint8_t>& Blob, CellId Cell, AreaCm2 CellCleanedCm2)
	{
		if (!P->Cores.Mask->ImportTile(Blob) || !P->Cores.Mask->IsTileLoaded(Tile)) return false;
		++P->Stats.ForeignTilesImported;
		if (Cell != kNoCell)
		{
			P->Cores.Mask->SetCellCleaned(Cell, CellCleanedCm2);
			P->Cells[Cell] = CellCleanedCm2;
		}
		// Les joueurs qui la tiennent déjà recevront un contrôle d'empreinte.
		for (auto& Entry : P->Conns)
		{
			const auto H = Entry.second.Held.find(Tile);
			if (H != Entry.second.Held.end()) H->second.bDirty = true;
		}
		return true;
	}

	void HostSession::OnTxOutcome(const TxRecord& Record, bool bNew)
	{
		const auto It = P->TxPending.find(Record.Request.Id.Key());
		if (It == P->TxPending.end()) return;
		const PlayerId Player = It->second.first;
		if (--It->second.second == 0) P->TxPending.erase(It);
		// Acceptée pour la première fois : le joueur l'a (ou l'aura) par le registre.
		if (bNew) return;
		P->SendToPlayer(Player, MsgType::TxResult, Record);
	}

	void HostSession::SetForeignCells(const std::vector<CellValue>& Cells, AreaCm2 TeamCleanedCm2)
	{
		(void)TeamCleanedCm2;  // lu par IZoneHooks::TeamCleanedCm2
		CellTableMsg M;
		M.bFull = false;
		M.TeamCleanedCm2 = P->Team();
		for (const CellValue& V : Cells)
		{
			P->Cores.Mask->SetCellCleaned(V.Cell, V.CleanedCm2);
			P->Cells[V.Cell] = V.CleanedCm2;
			M.Cells.push_back(V);
		}
		P->SendToArrived(MsgType::CellTable, M);
	}

	void HostSession::CreditDust(PlayerId Player, MassG DustG)
	{
		if (DustG <= 0) return;
		Pan::CleaningTools::Reserve& Res = P->Cores.Tools->ReserveOf(Player);
		if (Res.Add(DustG) == 0) return;
		P->SendToPlayer(Player, MsgType::Reserve, ReserveMsg{ Res.AmountG() });
	}

	bool HostSession::RedirectPlayer(PlayerId Player, const RedirectMsg& Message)
	{
		for (auto& Entry : P->Conns)
		{
			Conn& C = Entry.second;
			if (!C.bArrived || C.bClose || C.Player != Player || C.bRedirected) continue;
			C.bRedirected = true;
			C.Ch.Send(MsgType::Redirect, Message);
			++P->Stats.Redirects;
			return true;
		}
		return false;
	}

	void HostSession::RelayEvent(const GameEvent& Event)
	{
		P->SendToArrived(MsgType::Event, Event);
	}

	MassG HostSession::ReserveOf(PlayerId Player) const
	{
		const Pan::CleaningTools::Reserve* R = P->Cores.Tools->FindReserve(Player);
		return R ? R->AmountG() : 0;
	}

	bool HostSession::IsPresent(PlayerId Player) const
	{
		return P->Present.count(Player) != 0;
	}

	PlayerId HostSession::LocalPlayer() const
	{
		return P->LocalPlayer;
	}

	std::vector<PlayerRecord> HostSession::Players() const
	{
		std::vector<PlayerRecord> Out;
		for (const auto& Entry : P->ByKey) Out.push_back(Entry.second);
		std::sort(Out.begin(), Out.end(), [](const PlayerRecord& A, const PlayerRecord& B) { return A.Player < B.Player; });
		return Out;
	}

	const std::map<CellId, AreaCm2>& HostSession::CellTotals() const { return P->Cells; }
	uint64_t HostSession::HostOrder() const { return P->Order; }
	const HostStats& HostSession::Stats() const { return P->Stats; }

	uint32_t HostSession::NumPlayersPresent() const
	{
		return uint32_t(P->Present.size());
	}

	void HostSession::SaveState(std::vector<uint8_t>& Out) const
	{
		Out.clear();
		ByteWriter W(Out);
		W.Raw(reinterpret_cast<const uint8_t*>(kSaveMagic), sizeof(kSaveMagic));
		W.U32(kSaveVersion);
		W.VarU(P->NextPlayer);
		W.VarU(P->ByKey.size());
		for (const auto& Entry : P->ByKey)
		{
			W.U64(Entry.second.PlayerKey);
			W.VarU(Entry.second.Player);
			W.VarU(Entry.second.MaxStrokeSeq);
			W.VarU(Entry.second.MaxTxSeq);
		}
		W.VarU(P->Cells.size());
		for (const auto& Entry : P->Cells)
		{
			W.U64(Entry.first);
			W.VarI(Entry.second);
		}
		W.U64(HashBytes(Out.data(), Out.size()));
	}

	bool HostSession::LoadState(const std::vector<uint8_t>& Data)
	{
		if (Data.size() < sizeof(kSaveMagic) + 4 + 8) return false;
		const size_t Body = Data.size() - 8;
		ByteReader Tail(Data.data() + Body, 8);
		if (Tail.U64() != HashBytes(Data.data(), Body)) return false;
		ByteReader R(Data.data(), Body);
		for (const char C : kSaveMagic)
		{
			if (R.U8() != static_cast<uint8_t>(C)) return false;
		}
		if (R.U32() != kSaveVersion) return false;
		const PlayerId Next = static_cast<PlayerId>(R.VarUMax(UINT32_MAX));
		std::map<uint64_t, PlayerRecord> Keys;
		std::map<PlayerId, uint64_t> Ids;
		const uint64_t NumPlayers = R.VarUMax(kMaxListEntries);
		for (uint64_t I = 0; I < NumPlayers && R.Ok(); ++I)
		{
			PlayerRecord Rec;
			Rec.PlayerKey = R.U64();
			Rec.Player = static_cast<PlayerId>(R.VarUMax(UINT32_MAX));
			Rec.MaxStrokeSeq = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
			Rec.MaxTxSeq = static_cast<uint32_t>(R.VarUMax(UINT32_MAX));
			if (Rec.Player == kNoPlayer || Rec.Player >= Next || Ids.count(Rec.Player) || Keys.count(Rec.PlayerKey)) return false;
			Ids[Rec.Player] = Rec.PlayerKey;
			Keys[Rec.PlayerKey] = Rec;
		}
		std::map<CellId, AreaCm2> NewCells;
		const uint64_t NumCells = R.VarUMax(kMaxListEntries);
		for (uint64_t I = 0; I < NumCells && R.Ok(); ++I)
		{
			const CellId Cell = R.U64();
			NewCells[Cell] = R.VarI();
		}
		if (!R.Ok() || !R.AtEnd() || Next == kNoPlayer) return false;
		P->NextPlayer = Next;
		P->ByKey = std::move(Keys);
		P->KeyOf = std::move(Ids);
		P->Cells = std::move(NewCells);
		return true;
	}

	uint64_t HostSession::StateHash() const
	{
		uint64_t H = kFnvOffset;
		H = HashU64(H, P->NextPlayer);
		for (const auto& Entry : P->ByKey)
		{
			H = HashU64(H, Entry.second.PlayerKey);
			H = HashU64(H, Entry.second.Player);
			H = HashU64(H, Entry.second.MaxStrokeSeq);
			H = HashU64(H, Entry.second.MaxTxSeq);
		}
		for (const auto& Entry : P->Cells)
		{
			H = HashU64(H, Entry.first);
			H = HashU64(H, uint64_t(Entry.second));
		}
		H = HashU64(H, P->Order);
		return H;
	}
}
