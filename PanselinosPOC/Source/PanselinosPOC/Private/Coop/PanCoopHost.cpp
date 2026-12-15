// Pansélinos - Coop du gameplay (lot E0-10) : côté hôte. Voir Public/Coop/PanCoopHost.h.
#include "Coop/PanCoopHost.h"

#include "CleaningTools/PanPlayerTools.h"
#include "Cleanliness/PanCleanliness.h"
#include "Depot/PanDepot.h"
#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanHqTreasury.h"
#include "Hq/PanHq.h"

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

		// QG évolutif (lot E0-22) : trésorerie de l'économie, dernière empreinte diffusée.
		std::unique_ptr<Pan::Economy::HqTreasury> Treasury;
		uint64_t HqHashSent = 0;
		bool bHqSent = false;
		GameTimeMs NextHqCheckMs = 0;

		Impl(const HostCores& InCores, const HostConfig& InConfig) : Cores(InCores), Config(InConfig)
		{
			if (Cores.Hq && Cores.Economy) Treasury = std::make_unique<Pan::Economy::HqTreasury>(*Cores.Economy);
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
			M.TeamCleanedCm2 = Cores.Mask->TeamCleanedCm2();
			M.Cells.reserve(DeltaScratch.size());
			for (const Pan::Cleanliness::CellDelta& D : DeltaScratch)
			{
				Cells[D.Cell] = D.CleanedCm2;
				M.Cells.push_back(CellValue{ D.Cell, D.CleanedCm2 });
			}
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
			ByteWriter W(Payload);
			Encode(W, Repl);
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
					C.Ch.Push(MsgType::ReplStroke, Payload);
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
				Result = Cores.Tools->ProcessStroke(Stroke, *Cores.Mask, &Repl);
				if (Result.IsAccepted())
				{
					++Stats.StrokesAccepted;
					Order = Repl.HostOrder;
					Broadcast(Repl);
					if (Cores.OnStrokeApplied) Cores.OnStrokeApplied(Stroke, Result);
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
				const Pan::Depot::UnloadResult R = Target->Unload(Req, Feet, Res, *Cores.Economy, Cores.Events);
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

		// QG évolutif (lot E0-22) ---------------------------------------------------

		/** Diffuse l'instantané du QG à tous les joueurs arrivés s'il a changé. */
		void FlushHq(GameTimeMs Now, bool bForce)
		{
			if (!Cores.Hq) return;
			if (!bForce && Now < NextHqCheckMs) return;
			NextHqCheckMs = Now + Config.HqSnapshotPeriodMs;
			const uint64_t Hash = Cores.Hq->StateHash();
			if (bHqSent && Hash == HqHashSent) return;
			BlobMsg M;
			Cores.Hq->WriteSnapshot(M.Bytes);
			HqHashSent = Hash;
			bHqSent = true;
			for (const auto& Entry : Conns)
			{
				if (!Entry.second.bArrived || Entry.second.bClose) continue;
				++Stats.HqSnapshotsSent;
				Stats.HqBytesSent += M.Bytes.size();
			}
			SendToArrived(MsgType::HqSnapshot, M);
		}

		BuildResultMsg HandleBuild(PlayerId Player, Conn* Origin, const BuildMsg& Request, GameTimeMs Now)
		{
			++Stats.BuildsReceived;
			NoteTxSeq(Player, Request.Id.Seq);
			BuildResultMsg M;
			M.Id = Request.Id;
			M.Kind = Request.Kind;
			const auto Kind = static_cast<Pan::Hq::BuildKind>(Request.Kind);
			const bool bKnownKind = Kind == Pan::Hq::BuildKind::ForwardDepot || Kind == Pan::Hq::BuildKind::Changing;
			if (!Cores.Hq || !Treasury || !bKnownKind || (Kind == Pan::Hq::BuildKind::ForwardDepot && !Cores.HqProbe))
			{
				M.Status = BuildStatusWire::NoHq;
			}
			else
			{
				const size_t LedgerBefore = Cores.Economy->GetLedger().size();
				Pan::Hq::BuildResult R;
				bool bRun = true;
				if (Kind == Pan::Hq::BuildKind::ForwardDepot)
				{
					// La balise se plante aux pieds du joueur (mur d'équipement d'E0-20) : on
					// vérifie la portée depuis la dernière position connue, comme un passage.
					const auto It = Positions.find(Player);
					const bool bKnown = It != Positions.end() && !It->second.empty();
					if (!bKnown || !Geometry::WithinDistance(It->second.back().Feet, Request.Where, Config.ReachM))
					{
						M.Status = BuildStatusWire::OutOfReach;
						bRun = false;
					}
					else
					{
						Pan::Hq::BeaconRequest B;
						B.Id = Request.Id;
						B.Where = Request.Where;
						B.TimeMs = Request.TimeMs;
						R = Cores.Hq->PlaceBeacon(B, *Cores.HqProbe, *Treasury);
					}
				}
				else
				{
					Pan::Hq::ChangingRequest C;
					C.Id = Request.Id;
					C.Hq = Request.Hq;
					C.TimeMs = Request.TimeMs;
					R = Cores.Hq->BuyChanging(C, *Treasury);
				}
				if (bRun)
				{
					M.Status = static_cast<BuildStatusWire>(R.Status);
					M.Tx = static_cast<uint8_t>(R.Tx);
					M.bReplayed = R.bReplayed;
					M.Capsule = R.Capsule;
					M.DepotRank = R.DepotRank;
					M.Depot = R.Depot;
					M.MeasuredPermil = R.MeasuredPermil;
					M.NearestM = R.NearestM;
					// Rang du débit : celui de la commande au registre (nouveau ou rejoué).
					const std::vector<TxRecord>& Ledger = Cores.Economy->GetLedger();
					for (size_t I = Ledger.size(); I > 0; --I)
					{
						const TxRecord& T = Ledger[I - 1];
						if (T.Request.Id == Request.Id && T.Request.Kind == TxKind::Build)
						{
							M.LedgerIndex = T.LedgerIndex;
							break;
						}
					}
					if (R.IsAccepted() && !R.bReplayed && Ledger.size() > LedgerBefore) ++Stats.BuildsAccepted;
				}
			}
			// Débit (registre) puis nouvel état du QG, puis l'issue au joueur : quand il la lit,
			// son portefeuille et sa copie du QG sont déjà à jour.
			FlushLedger();
			FlushHq(Now, true);
			if (Origin) Origin->Ch.Send(MsgType::BuildResult, M);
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
			while (!C.Pending.empty() && C.TileTokens > 0)
			{
				const MaskTileId Tile = C.Pending.front();
				C.Pending.pop_front();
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
				std::vector<uint8_t> Prints;
				if (!M.Blob.empty() && Cores.ExportFootprintTile && Cores.ExportFootprintTile(Tile, Prints))
				{
					std::vector<uint8_t> Msg(8 + Prints.size());
					for (int B = 0; B < 8; ++B) Msg[size_t(B)] = uint8_t(uint64_t(Tile) >> (8 * B));
					std::copy(Prints.begin(), Prints.end(), Msg.begin() + 8);
					C.TileTokens -= int64_t(Msg.size());
					C.Ch.Push(MsgType::FootprintTile, Msg);
				}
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
			PlayerRecord& R = RecordFor(Hello.PlayerKey);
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
			Table.TeamCleanedCm2 = Cores.Mask->TeamCleanedCm2();
			Table.Cells.reserve(Cells.size());
			for (const auto& Entry : Cells) Table.Cells.push_back(CellValue{ Entry.first, Entry.second });
			C.Ch.Send(MsgType::CellTable, Table);

			C.Ch.Send(MsgType::Reserve, ReserveMsg{ Cores.Tools->ReserveOf(R.Player).AmountG() });

			// QG évolutif (lot E0-22) : état complet avant Ready. Les instantanés suivants
			// partent à tous (FlushHq) ; l'empreinte diffusée ne change pas pour les autres.
			if (Cores.Hq)
			{
				FlushHq(Now, true);  // les autres d'abord, si le QG a changé depuis le dernier envoi
				BlobMsg Hq;
				Cores.Hq->WriteSnapshot(Hq.Bytes);
				++Stats.HqSnapshotsSent;
				Stats.HqBytesSent += Hq.Bytes.size();
				C.Ch.Send(MsgType::HqSnapshot, Hq);
			}

			C.bArrived = true;
			Present.insert(R.Player);
			ReadyMsg Ready;
			Ready.HostOrder = Order;
			Ready.LedgerSize = Cores.Economy->GetLedger().size();
			Ready.TeamCleanedCm2 = Table.TeamCleanedCm2;
			Ready.NumPlayers = uint32_t(Present.size());
			C.Ch.Send(MsgType::Ready, Ready);
			C.NextCheckMs = Now + Config.TileCheckPeriodMs;

			// Carte de l'équipe (E0-19) : après Ready, pour ne pas retarder le jeu ; les deltas
			// diffusés ensuite (BroadcastMapCoverage) le complètent dans l'ordre du canal.
			std::vector<uint8_t> Map;
			if (Cores.ExportMapCoverage && Cores.ExportMapCoverage(Map) && !Map.empty())
			{
				C.Ch.Push(MsgType::MapCoverage, Map);
				++Stats.MapMessagesSent;
				Stats.MapBytesSent += Map.size();
			}

			Emit(GameEventType::PlayerJoined, R.Player, Now, int64_t(Present.size()), 0, nullptr);
		}

		void Dispatch(Conn& C, MsgType Type, const std::vector<uint8_t>& Payload, GameTimeMs Now)
		{
			if (C.bClose) return;
			if (!C.bArrived)
			{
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
			case MsgType::Build:
			{
				BuildMsg Request;
				if (!DecodePayload(Payload, Request)) break;
				if (Request.Id.Player != C.Player)
				{
					++Stats.Spoofed;
					return;
				}
				HandleBuild(C.Player, &C, Request, Now);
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
		PlayerRecord& R = P->RecordFor(PlayerKey);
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
		return P->HandleStroke(P->LocalPlayer, nullptr, Stroke, Now);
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

	BuildResultMsg HostSession::SubmitLocalBuild(const BuildMsg& Request, GameTimeMs Now)
	{
		if (P->LocalPlayer == kNoPlayer || Request.Id.Player != P->LocalPlayer)
		{
			BuildResultMsg R;
			R.Id = Request.Id;
			R.Kind = Request.Kind;
			R.Status = BuildStatusWire::Malformed;
			return R;
		}
		return P->HandleBuild(P->LocalPlayer, nullptr, Request, Now);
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
		P->FlushLedger();
		P->FlushCells(Now, false);
		P->FlushHq(Now, false);
		for (auto& Entry : P->Conns)
		{
			Conn& C = Entry.second;
			if (!C.bArrived || C.bClose) continue;
			P->ServeTiles(C, Now);
			P->CheckTiles(C, Now);
		}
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

	void HostSession::BroadcastFootprint(MaskTileId Tile, const std::vector<uint8_t>& Payload)
	{
		for (auto& Entry : P->Conns)
		{
			auto& C = Entry.second;
			if (!C.bArrived || C.bClose || !C.Held.count(Tile)) continue;
			C.Ch.Push(MsgType::Footprint, Payload);
		}
	}

	void HostSession::BroadcastMapCoverage(const std::vector<uint8_t>& Payload)
	{
		if (Payload.empty()) return;
		for (auto& Entry : P->Conns)
		{
			auto& C = Entry.second;
			if (!C.bArrived || C.bClose) continue;
			C.Ch.Push(MsgType::MapCoverage, Payload);
			++P->Stats.MapMessagesSent;
			P->Stats.MapBytesSent += Payload.size();
		}
	}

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
