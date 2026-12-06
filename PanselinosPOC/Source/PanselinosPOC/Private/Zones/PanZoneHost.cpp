// Pansélinos - Coop à 8 joueurs sur 2 hôtes : hôte de zone. Voir Public/Zones/PanZoneHost.h.
#include "Zones/PanZoneHost.h"

#include "Economy/PanEconomyAuthority.h"

#include "PanZoneGeometry.h"
#include "../Coop/PanCoopGeometry.h"

#include <algorithm>
#include <deque>
#include <map>

namespace Pan::Zones
{
	using namespace Pan::Contracts;
	using Pan::Cleanliness::CleanlinessAuthority;
	using Pan::Coop::BlobMsg;
	using Pan::Coop::Channel;
	using Pan::Coop::StrokeCodec;

	namespace
	{
		bool SameStroke(const CleanStroke& A, const CleanStroke& B)
		{
			auto SameVec = [](const Vec3d& X, const Vec3d& Y) { return X.X == Y.X && X.Y == Y.Y && X.Z == Y.Z; };
			return SameVec(A.From, B.From) && SameVec(A.To, B.To) && SameVec(A.Up, B.Up);
		}

		/** Copie d'une tuile d'un autre hôte, demandée par cet hôte. */
		struct MySub
		{
			uint32_t Request = 0;
			bool bReady = false;
			uint64_t LogIndex = 0;       // premier passage d'ici que la copie ne contiendra pas
			uint64_t LastOutTouch = 0;   // passages envoyés au propriétaire quand le dernier qui la touche est parti
			Vec3d Center;
			double HalfDiagM = 0.0;
		};

		/** Tuile d'ici dont un autre hôte a une copie. */
		struct TheirSub
		{
			Vec3d Center;
			double HalfDiagM = 0.0;
			bool bDirty = false;
		};

		struct Pose
		{
			GameTimeMs AtMs = 0;
			Vec3d Where;
		};

		struct Peer
		{
			explicit Peer(size_t MaxPacket) : Ch(MaxPacket) {}
			Channel Ch;
			bool bHello = false;
			uint64_t MsgsOut = 0;
			uint64_t MsgsIn = 0;
			uint64_t StrokesOut = 0;
			uint64_t StrokesIn = 0;
			StrokeCodec CodecOut;
			StrokeCodec CodecIn;
			std::map<MaskTileId, TheirSub> Theirs;
			std::map<MaskTileId, MySub> Mine;
			std::map<PlayerId, std::deque<Pose>> Poses;
			GameTimeMs NextCheckMs = 0;
		};

		struct GrantEntry
		{
			ArrivalGrantMsg Grant;
			GameTimeMs AtMs = 0;
		};

		struct LogEntry
		{
			uint64_t Index = 0;
			ReplicatedStroke Stroke;
		};

		bool TileGeom(MaskTileId Tile, Vec3d& Center, double& HalfDiag)
		{
			MaskTileFrame Frame;
			if (!CleanlinessAuthority::ComputeTileFrame(Tile, Frame)) return false;
			Center = Pan::Coop::Geometry::TileCenter(Frame);
			HalfDiag = Pan::Coop::Geometry::TileHalfDiagonalM(Frame);
			return true;
		}
	}

	struct ZoneHost::Impl
	{
		/** Économie vue par le dépôt d'un hôte qui n'est pas la Vérité : la vente
		 *  part à la Vérité (E0-4 accepte toujours une vente) ; tout le reste est
		 *  lu dans le miroir. */
		struct DepotProxy final : public IEconomyAuthority
		{
			Impl* Owner = nullptr;
			TxRecord Submit(const TxRequest& Request) override
			{
				Owner->SendTruth(ZoneMsg::ForwardTx, Request);
				TxRecord R;
				R.Request = Request;
				R.Status = TxStatus::Accepted;  // provisoire : le registre de la Vérité suivra
				R.LedgerIndex = 0;
				return R;
			}
			WalletView GetWallet() const override { return Owner->Cores.Mirror->GetWallet(); }
			void GetMatrix(std::vector<MatrixNodeView>& Out) const override { Owner->Cores.Mirror->GetMatrix(Out); }
			ToolModifiers GetToolModifiers(ToolId Tool) const override { return Owner->Cores.Mirror->GetToolModifiers(Tool); }
			bool IsToolUnlocked(ToolId Tool) const override { return Owner->Cores.Mirror->IsToolUnlocked(Tool); }
			bool IsMachineUnlocked(MachineId Machine) const override { return Owner->Cores.Mirror->IsMachineUnlocked(Machine); }
			uint64_t StateHash() const override { return Owner->Cores.Mirror->StateHash(); }
		};

		ZoneHostConfig Config;
		ZoneHostCores Cores;
		ZoneMap Map;
		Channel TruthCh;
		bool bTruthReady = false;
		bool bResyncing = false;
		std::map<HostId, Peer> Peers;
		DepotProxy Proxy;
		IZoneStrokeObserver* Observer = nullptr;
		GameTimeMs Now = 0;
		ZoneStats Stats;

		// Arrivées
		std::set<uint64_t> Requested;
		std::map<uint64_t, GrantEntry> Grants;
		std::set<PlayerId> Redirected;
		uint64_t NextTicket = 1;
		std::map<PlayerId, MassG> PendingDust;
		std::map<PlayerId, GameTimeMs> PendingDustSince;

		// Passages jugés ici, gardés tant qu'une copie demandée ne les contient pas.
		std::deque<LogEntry> Log;
		uint64_t LogNext = 1;
		std::vector<MaskTileId> AroundScratch;
		uint32_t NextRequest = 1;

		// Copies voulues
		std::set<MaskTileId> ClientWant;
		std::vector<MaskTileId> LocalWant;
		Vec3d LocalAt;
		bool bLocalAt = false;

		// Cellules des autres hôtes (venues de la Vérité)
		std::map<CellId, AreaCm2> Foreign;
		AreaCm2 ForeignSum = 0;

		GameTimeMs NextPoseMs = 0;
		GameTimeMs NextHandoverMs = 0;

		explicit Impl(const ZoneHostConfig& InConfig) : Config(InConfig), TruthCh(InConfig.MaxPacketBytes)
		{
			Proxy.Owner = this;
			Map.SetDefaultHost(kNoHost);  // inconnue tant que la Vérité n'a pas répondu
			HostHelloMsg Hello;
			Hello.Host = Config.Self;
			TruthCh.Push(ZoneMsg::HostHello, EncodeZone(Hello));
		}

		template <class T>
		void SendTruth(MsgType Type, const T& Message)
		{
			TruthCh.Push(Type, EncodeZone(Message));
		}

		void SendPeerRaw(Peer& Pe, MsgType Type, const std::vector<uint8_t>& Payload)
		{
			Pe.Ch.Push(Type, Payload);
			++Pe.MsgsOut;
		}

		template <class T>
		void SendPeer(Peer& Pe, MsgType Type, const T& Message)
		{
			SendPeerRaw(Pe, Type, EncodeZone(Message));
		}

		bool Owns(MaskTileId Tile) const { return Map.OwnerOfTile(Tile) == Config.Self; }

		// Passages ------------------------------------------------------------------

		bool AnyPendingCopy() const
		{
			for (const auto& Entry : Peers)
			{
				for (const auto& M : Entry.second.Mine)
				{
					if (!M.second.bReady) return true;
				}
			}
			return false;
		}

		/** Vrai si un autre hôte possède un point à moins de 30 m (test rapide avant le détail). */
		bool NearForeign(const Vec3d& At) const
		{
			static const double Dirs[8][2] = {
				{ 30.0, 0.0 }, { -30.0, 0.0 }, { 0.0, 30.0 }, { 0.0, -30.0 },
				{ 21.3, 21.3 }, { 21.3, -21.3 }, { -21.3, 21.3 }, { -21.3, -21.3 } };
			for (const auto& D : Dirs)
			{
				if (Map.OwnerAt(Geometry::Offset(At, D[0], D[1])) != Config.Self) return true;
			}
			return false;
		}

		void ForwardHomeStroke(const ReplicatedStroke& Repl)
		{
			if (Observer) Observer->OnHomeStroke(Config.Self, Repl);
			const uint64_t Index = LogNext++;
			if (AnyPendingCopy()) Log.push_back(LogEntry{ Index, Repl });

			// Propriétaires des tuiles sous le passage (extrémités et coins).
			MaskTileId Samples[6];
			Geometry::StrokeSampleTiles(Repl.Stroke, Samples);
			std::set<HostId> Owners;
			CellId FirstCell = kNoCell;
			bool bSeveralCells = false;
			for (const MaskTileId Tile : Samples)
			{
				const CellId Cell = CleanlinessAuthority::CellOfTile(Tile);
				if (FirstCell == kNoCell) FirstCell = Cell;
				else if (Cell != FirstCell) bSeveralCells = true;
				const HostId Owner = Map.OwnerOfCell(Cell);
				if (Owner != Config.Self) Owners.insert(Owner);
			}
			// Une tuile déborde de sa cellule (carré de 30,72 m pour une cellule de
			// ~21 m) : un passage près d'une frontière dessine aussi dans la marge
			// des tuiles de l'autre côté. Leur propriétaire doit le voir.
			if (NearForeign(Repl.Stroke.From))
			{
				const double Radius = Geometry::DistanceM(Repl.Stroke.From, Repl.Stroke.To) + double(Repl.Stroke.WidthMm) / 2000.0 + 25.0;
				Geometry::TilesAround(Repl.Stroke.From, Radius, 10.0, AroundScratch);
				for (const MaskTileId Tile : AroundScratch)
				{
					const HostId Owner = Map.OwnerOfTile(Tile);
					if (Owner == Config.Self || Owners.count(Owner)) continue;
					Vec3d Center;
					double HalfDiag = 0.0;
					if (TileGeom(Tile, Center, HalfDiag) && Pan::Coop::Geometry::StrokeMayTouch(Repl.Stroke, Center, HalfDiag, Config.InterestMarginM)) Owners.insert(Owner);
				}
			}

			const bool bCompact = Config.bCompactPeerStrokes && SameStroke(Pan::Coop::QuantizeStroke(Repl.Stroke), Repl.Stroke);
			std::vector<MySub*> Touched;
			for (auto& Entry : Peers)
			{
				Peer& Pe = Entry.second;
				// Une empreinte à cheval sur deux cellules part à tous (test prudent).
				bool bSend = bSeveralCells || Owners.count(Entry.first) != 0;
				for (auto& T : Pe.Theirs)
				{
					if (Pan::Coop::Geometry::StrokeMayTouch(Repl.Stroke, T.second.Center, T.second.HalfDiagM, Config.InterestMarginM))
					{
						T.second.bDirty = true;
						bSend = true;
					}
				}
				Touched.clear();
				for (auto& M : Pe.Mine)
				{
					if (Pan::Coop::Geometry::StrokeMayTouch(Repl.Stroke, M.second.Center, M.second.HalfDiagM, Config.InterestMarginM))
					{
						Touched.push_back(&M.second);
						bSend = true;
					}
				}
				if (!bSend) continue;
				++Pe.StrokesOut;
				for (MySub* M : Touched) M->LastOutTouch = Pe.StrokesOut;
				std::vector<uint8_t> Payload;
				ByteWriter W(Payload);
				if (bCompact)
				{
					Pan::Coop::EncodeCompact(W, Repl, Pe.CodecOut);
					SendPeerRaw(Pe, ZoneMsg::PeerStrokeQ, Payload);
				}
				else
				{
					Encode(W, Repl);
					SendPeerRaw(Pe, ZoneMsg::PeerStroke, Payload);
				}
				++Stats.StrokesForwarded;
			}
		}

		void OnPeerStroke(HostId From, Peer& Pe, const ReplicatedStroke& Repl)
		{
			++Pe.StrokesIn;
			++Stats.StrokesFromPeers;
			const CleanResult R = Cores.Session->ApplyForeignStroke(Repl, Now);
			for (auto& T : Pe.Theirs)
			{
				if (Pan::Coop::Geometry::StrokeMayTouch(Repl.Stroke, T.second.Center, T.second.HalfDiagM, Config.InterestMarginM)) T.second.bDirty = true;
			}
			if (R.IsAccepted() && (R.CleanedCm2 > 0 || R.DustG > 0))
			{
				PeerStrokeResultMsg M;
				M.Player = Repl.Stroke.Id.Player;
				M.Seq = Repl.Stroke.Id.Seq;
				M.CleanedCm2 = R.CleanedCm2;
				M.DustG = R.DustG;
				SendPeer(Pe, ZoneMsg::PeerStrokeResult, M);
			}
			(void)From;
		}

		void GiveDust(PlayerId Player, MassG DustG)
		{
			if (DustG <= 0) return;
			if (Cores.Session->IsPresent(Player))
			{
				Cores.Session->CreditDust(Player, DustG);
				Stats.DustCreditedG += uint64_t(DustG);
				return;
			}
			// Parti d'ici : la Vérité sait où il est (ou garde la poussière avec sa réserve).
			DustMsg M;
			M.Player = Player;
			M.DustG = DustG;
			SendTruth(ZoneMsg::LateDust, M);
			Stats.LateDustG += uint64_t(DustG);
		}

		// Copies ------------------------------------------------------------------------

		void RequestCopy(MaskTileId Tile, MySub& M, SubscribeMsg& Batch)
		{
			M.Request = NextRequest++;
			M.bReady = false;
			M.LogIndex = LogNext;
			Batch.Tiles.emplace_back(Tile, M.Request);
			++Stats.SubscribeAdds;
		}

		void OnSubscribe(Peer& Pe, const SubscribeMsg& M)
		{
			for (const auto& Entry : M.Tiles)
			{
				const MaskTileId Tile = Entry.first;
				if (M.Op == SubscribeOp::Remove)
				{
					Pe.Theirs.erase(Tile);
					continue;
				}
				PeerTileMsg Out;
				Out.Tile = Tile;
				Out.Request = Entry.second;
				TheirSub S;
				if (Owns(Tile) && TileGeom(Tile, S.Center, S.HalfDiagM) && Cores.Mask->LoadTile(Tile) && Cores.Mask->ExportTile(Tile, Out.Blob))
				{
					Out.Cell = CleanlinessAuthority::CellOfTile(Tile);
					CellView View;
					if (Cores.Mask->GetCellView(Out.Cell, View)) Out.CellCleanedCm2 = View.CleanedCm2;
					Pe.Theirs[Tile] = S;
					++Stats.TilesServedToPeers;
				}
				else
				{
					Out.Blob.clear();
					Pe.Theirs.erase(Tile);
				}
				SendPeer(Pe, ZoneMsg::PeerTile, Out);
			}
		}

		void OnPeerTile(Peer& Pe, const PeerTileMsg& M)
		{
			const auto It = Pe.Mine.find(M.Tile);
			if (It == Pe.Mine.end() || It->second.Request != M.Request) return;  // rendue ou redemandée depuis
			MySub& S = It->second;
			if (M.Blob.empty() || !Cores.Session->ImportForeignTile(M.Tile, M.Blob, M.Cell, M.CellCleanedCm2))
			{
				// Le propriétaire a changé (bail) : la demande repartira vers le bon hôte.
				++Stats.CopiesRefused;
				Pe.Mine.erase(It);
				return;
			}
			++Stats.CopiesImported;
			// Les passages d'ici partis après la demande n'y sont pas : on les redessine.
			for (const LogEntry& E : Log)
			{
				if (E.Index < S.LogIndex) continue;
				if (!Pan::Coop::Geometry::StrokeMayTouch(E.Stroke.Stroke, S.Center, S.HalfDiagM, Config.InterestMarginM)) continue;
				if (Cores.Mask->RedrawOnCopy(M.Tile, E.Stroke.Stroke)) ++Stats.Redraws;
			}
			S.bReady = true;
		}

		void OnPeerTileCheck(Peer& Pe, const PeerTileCheckMsg& M)
		{
			const auto It = Pe.Mine.find(M.Tile);
			if (It == Pe.Mine.end() || !It->second.bReady || !Cores.Mask->IsTileLoaded(M.Tile)) return;
			MySub& S = It->second;
			if (S.LastOutTouch > M.StrokesIn)
			{
				++Stats.PeerChecksSkipped;
				return;
			}
			if (Cores.Mask->TileHash(M.Tile) == M.Hash)
			{
				++Stats.PeerChecksOk;
				return;
			}
			++Stats.PeerChecksBad;
			SubscribeMsg Batch;
			Batch.Op = SubscribeOp::Add;
			RequestCopy(M.Tile, S, Batch);
			SendPeer(Pe, ZoneMsg::Subscribe, Batch);
		}

		void UpdateCopies()
		{
			// Copies voulues : tuiles d'autres hôtes que nos joueurs tiennent ou
			// attendent, et celles qui entourent le joueur de cette machine.
			std::map<HostId, SubscribeMsg> Adds, Removes;
			std::set<MaskTileId> Want = ClientWant;
			Want.insert(LocalWant.begin(), LocalWant.end());
			for (auto& Entry : Peers)
			{
				Peer& Pe = Entry.second;
				for (auto It = Pe.Mine.begin(); It != Pe.Mine.end();)
				{
					const bool bStillOwner = Map.OwnerOfTile(It->first) == Entry.first;
					if (!Want.count(It->first) || !bStillOwner)
					{
						SubscribeMsg& R = Removes[Entry.first];
						R.Op = SubscribeOp::Remove;
						R.Tiles.emplace_back(It->first, It->second.Request);
						++Stats.SubscribeRemoves;
						It = Pe.Mine.erase(It);
						continue;
					}
					if (It->second.bReady && !Cores.Mask->IsTileLoaded(It->first))
					{
						// Copie sortie de la résidence alors qu'elle est voulue : on la redemande.
						SubscribeMsg& A = Adds[Entry.first];
						A.Op = SubscribeOp::Add;
						RequestCopy(It->first, It->second, A);
					}
					++It;
				}
			}
			for (const MaskTileId Tile : Want)
			{
				const HostId Owner = Map.OwnerOfTile(Tile);
				if (Owner == Config.Self) continue;
				const auto PeerIt = Peers.find(Owner);
				if (PeerIt == Peers.end() || PeerIt->second.Mine.count(Tile)) continue;
				MySub S;
				if (!TileGeom(Tile, S.Center, S.HalfDiagM)) continue;
				MySub& Slot = PeerIt->second.Mine[Tile];
				Slot = S;
				SubscribeMsg& A = Adds[Owner];
				A.Op = SubscribeOp::Add;
				RequestCopy(Tile, Slot, A);
			}
			for (auto& Entry : Removes) SendPeer(Peers.at(Entry.first), ZoneMsg::Subscribe, Entry.second);
			for (auto& Entry : Adds) SendPeer(Peers.at(Entry.first), ZoneMsg::Subscribe, Entry.second);

			// Journal : gardé depuis la plus ancienne demande en attente.
			uint64_t Keep = LogNext;
			for (const auto& Entry : Peers)
			{
				for (const auto& M : Entry.second.Mine)
				{
					if (!M.second.bReady) Keep = std::min(Keep, M.second.LogIndex);
				}
			}
			while (!Log.empty() && Log.front().Index < Keep) Log.pop_front();
		}

		void UpdateLocalWant()
		{
			const PlayerId Local = Cores.Session->LocalPlayer();
			Vec3d At;
			if (Local == kNoPlayer || !Cores.Session->GetPlayerPosition(Local, At))
			{
				LocalWant.clear();
				bLocalAt = false;
				return;
			}
			if (bLocalAt && Geometry::DistanceM(At, LocalAt) < 8.0) return;
			bLocalAt = true;
			LocalAt = At;
			std::vector<MaskTileId> Around;
			Geometry::TilesAround(At, Config.LocalInterestRadiusM, Config.LocalInterestStepM, Around);
			LocalWant.clear();
			for (const MaskTileId Tile : Around)
			{
				if (!Owns(Tile)) LocalWant.push_back(Tile);
			}
		}

		void SendChecks(GameTimeMs T)
		{
			for (auto& Entry : Peers)
			{
				Peer& Pe = Entry.second;
				if (T < Pe.NextCheckMs) continue;
				Pe.NextCheckMs = T + Config.TileCheckPeriodMs;
				uint32_t Sent = 0;
				for (auto& Sub : Pe.Theirs)
				{
					if (Sent >= Config.TileChecksPerPeriod) break;
					if (!Sub.second.bDirty) continue;
					const uint64_t Hash = Cores.Mask->TileHash(Sub.first);
					if (Hash == 0) continue;
					Sub.second.bDirty = false;
					PeerTileCheckMsg M;
					M.Tile = Sub.first;
					M.Hash = Hash;
					M.StrokesIn = Pe.StrokesIn;
					SendPeer(Pe, ZoneMsg::PeerTileCheck, M);
					++Stats.PeerChecksSent;
					++Sent;
				}
			}
		}

		// Joueurs -----------------------------------------------------------------------

		void SendPoses(GameTimeMs T)
		{
			if (T < NextPoseMs) return;
			NextPoseMs = T + Config.PosePeriodMs;
			PeerPoseMsg M;
			for (const PlayerRecord& R : Cores.Session->Players())
			{
				Vec3d At;
				if (Cores.Session->IsPresent(R.Player) && Cores.Session->GetPlayerPosition(R.Player, At)) M.Players.emplace_back(R.Player, At);
			}
			for (auto& Entry : Peers) SendPeer(Entry.second, ZoneMsg::PeerPose, M);
		}

		bool AllOwnedBy(const Vec3d& At, HostId Owner) const
		{
			static const double Dirs[8][2] = {
				{ 1.0, 0.0 }, { -1.0, 0.0 }, { 0.0, 1.0 }, { 0.0, -1.0 },
				{ 0.70710678118654752, 0.70710678118654752 }, { 0.70710678118654752, -0.70710678118654752 },
				{ -0.70710678118654752, 0.70710678118654752 }, { -0.70710678118654752, -0.70710678118654752 } };
			for (double D = Config.HandoverStepM; D <= Config.HandoverDepthM + 1.0e-6; D += Config.HandoverStepM)
			{
				for (const auto& Dir : Dirs)
				{
					if (Map.OwnerAt(Geometry::Offset(At, Dir[0] * D, Dir[1] * D)) != Owner) return false;
				}
			}
			return true;
		}

		void Handover(GameTimeMs T)
		{
			if (!Config.bHandover || T < NextHandoverMs) return;
			NextHandoverMs = T + Config.HandoverPeriodMs;
			const PlayerId Local = Cores.Session->LocalPlayer();
			for (const PlayerRecord& R : Cores.Session->Players())
			{
				if (R.Player == Local || Redirected.count(R.Player) || !Cores.Session->IsPresent(R.Player)) continue;
				Vec3d At;
				if (!Cores.Session->GetPlayerPosition(R.Player, At)) continue;
				const HostId Owner = Map.OwnerAt(At);
				if (Owner == Config.Self || !Peers.count(Owner) || !AllOwnedBy(At, Owner)) continue;
				Pan::Coop::RedirectMsg M;
				M.TargetHost = Owner;
				M.Ticket = NextTicket++;
				if (Cores.Session->RedirectPlayer(R.Player, M))
				{
					Redirected.insert(R.Player);
					++Stats.Redirects;
				}
			}
		}

		void SeedPositions(PlayerId Player)
		{
			// Contrôle de portée dès l'arrivée : les positions que l'ancien hôte nous envoyait.
			for (const auto& Entry : Peers)
			{
				const auto It = Entry.second.Poses.find(Player);
				if (It == Entry.second.Poses.end()) continue;
				for (const Pose& Po : It->second) Cores.Session->SetPlayerPosition(Player, Po.Where, Po.AtMs);
			}
		}

		// Vérité ------------------------------------------------------------------------

		void OnTruthWelcome(const TruthWelcomeMsg& M)
		{
			ZoneMap NewMap;
			if (!NewMap.Load(M.ZoneMapBytes))
			{
				++Stats.BadMessages;
				return;
			}
			if (!Cores.Mirror->Load(M.EconomyBytes).bOk)
			{
				++Stats.BadMessages;
				return;
			}
			Map = NewMap;
			bTruthReady = true;
			OnGlobalCells(M.Cells);
		}

		void OnGlobalCells(const CellListMsg& M)
		{
			std::vector<CellValue> Mine;
			for (const CellValue& V : M.Cells)
			{
				if (Map.OwnerOfCell(V.Cell) == Config.Self) continue;  // nous en sommes l'autorité
				AreaCm2& Slot = Foreign[V.Cell];
				ForeignSum += V.CleanedCm2 - Slot;
				Slot = V.CleanedCm2;
				Mine.push_back(V);
			}
			Cores.Session->SetForeignCells(Mine, M.TeamCleanedCm2);
		}

		void OnLedger(const TxRecord& Record)
		{
			if (bResyncing) return;
			if (Record.LedgerIndex <= Cores.Mirror->GetLedger().size()) return;  // déjà dans l'instantané
			if (Cores.Mirror->ApplyReplicated(Record))
			{
				++Stats.LedgerApplied;
				return;
			}
			++Stats.LedgerResyncs;
			bResyncing = true;
			TruthCh.Push(ZoneMsg::EconomyResync, std::vector<uint8_t>());
		}

		void DispatchTruth(MsgType Type, const std::vector<uint8_t>& Payload)
		{
			if (Type == ZoneMsg::TruthWelcome)
			{
				TruthWelcomeMsg M;
				if (DecodeZone(Payload, M)) return OnTruthWelcome(M);
			}
			else if (!bTruthReady)
			{
				// Rien d'autre n'arrive avant l'accueil.
			}
			else if (Type == ZoneMsg::ArrivalGrant)
			{
				ArrivalGrantMsg M;
				if (DecodeZone(Payload, M))
				{
					Requested.erase(M.PlayerKey);
					Grants[M.PlayerKey] = GrantEntry{ M, Now };
					return;
				}
			}
			else if (Type == ZoneMsg::TxOutcome)
			{
				TxOutcomeMsg M;
				if (DecodeZone(Payload, M))
				{
					Cores.Session->OnTxOutcome(M.Record, M.bNew);
					return;
				}
			}
			else if (Type == ZoneMsg::Ledger)
			{
				TxRecord M;
				if (Pan::Coop::DecodePayload(Payload, M)) return OnLedger(M);
			}
			else if (Type == ZoneMsg::EconomySnapshot)
			{
				BlobMsg M;
				if (Pan::Coop::DecodePayload(Payload, M) && Cores.Mirror->Load(M.Bytes).bOk)
				{
					bResyncing = false;
					return;
				}
			}
			else if (Type == ZoneMsg::GlobalCells)
			{
				CellListMsg M;
				if (DecodeZone(Payload, M)) return OnGlobalCells(M);
			}
			else if (Type == ZoneMsg::TruthEvent)
			{
				GameEvent M;
				if (Pan::Coop::DecodePayload(Payload, M))
				{
					Cores.Session->RelayEvent(M);
					return;
				}
			}
			else if (Type == ZoneMsg::PlayerDust)
			{
				DustMsg M;
				if (DecodeZone(Payload, M))
				{
					PendingDust[M.Player] += M.DustG;
					if (!PendingDustSince.count(M.Player)) PendingDustSince[M.Player] = Now;
					return;
				}
			}
			++Stats.BadMessages;
		}

		void DispatchPeer(HostId From, Peer& Pe, MsgType Type, const std::vector<uint8_t>& Payload)
		{
			++Pe.MsgsIn;
			if (!Pe.bHello)
			{
				PeerHelloMsg Hello;
				if (Type == ZoneMsg::PeerHello && DecodeZone(Payload, Hello) && Hello.Protocol == kZoneProtocolVersion && Hello.Host == From) Pe.bHello = true;
				else ++Stats.BadMessages;
				return;
			}
			if (Type == ZoneMsg::PeerStroke)
			{
				ReplicatedStroke M;
				if (Pan::Coop::DecodePayload(Payload, M)) return OnPeerStroke(From, Pe, M);
			}
			else if (Type == ZoneMsg::PeerStrokeQ)
			{
				ByteReader R(Payload.data(), Payload.size());
				ReplicatedStroke M;
				if (Pan::Coop::DecodeCompact(R, M, Pe.CodecIn) && R.AtEnd()) return OnPeerStroke(From, Pe, M);
			}
			else if (Type == ZoneMsg::PeerStrokeResult)
			{
				PeerStrokeResultMsg M;
				if (DecodeZone(Payload, M))
				{
					++Stats.PeerResults;
					GiveDust(M.Player, M.DustG);
					return;
				}
			}
			else if (Type == ZoneMsg::Subscribe)
			{
				SubscribeMsg M;
				if (DecodeZone(Payload, M)) return OnSubscribe(Pe, M);
			}
			else if (Type == ZoneMsg::PeerTile)
			{
				PeerTileMsg M;
				if (DecodeZone(Payload, M)) return OnPeerTile(Pe, M);
			}
			else if (Type == ZoneMsg::PeerTileCheck)
			{
				PeerTileCheckMsg M;
				if (DecodeZone(Payload, M)) return OnPeerTileCheck(Pe, M);
			}
			else if (Type == ZoneMsg::PeerPose)
			{
				PeerPoseMsg M;
				if (DecodeZone(Payload, M))
				{
					for (const auto& Entry : M.Players)
					{
						std::deque<Pose>& H = Pe.Poses[Entry.first];
						H.push_back(Pose{ Now, Entry.second });
					}
					return;
				}
			}
			++Stats.BadMessages;
		}

		void TrimPoses(GameTimeMs T)
		{
			for (auto& Entry : Peers)
			{
				for (auto It = Entry.second.Poses.begin(); It != Entry.second.Poses.end();)
				{
					std::deque<Pose>& H = It->second;
					while (!H.empty() && H.front().AtMs + Config.PoseHistoryMs < T) H.pop_front();
					if (H.empty()) It = Entry.second.Poses.erase(It);
					else ++It;
				}
			}
		}
	};

	// ----------------------------------------------------------------------------

	ZoneHost::ZoneHost(const ZoneHostConfig& Config) : P(new Impl(Config)) {}
	ZoneHost::~ZoneHost() = default;

	void ZoneHost::Attach(const ZoneHostCores& Cores) { P->Cores = Cores; }

	void ZoneHost::AddPeer(HostId PeerId)
	{
		if (PeerId == P->Config.Self || P->Peers.count(PeerId)) return;
		Peer& Pe = P->Peers.emplace(PeerId, Peer(P->Config.MaxPacketBytes)).first->second;
		PeerHelloMsg Hello;
		Hello.Host = P->Config.Self;
		P->SendPeer(Pe, ZoneMsg::PeerHello, Hello);
	}

	void ZoneHost::SetStrokeObserver(IZoneStrokeObserver* Observer) { P->Observer = Observer; }

	void ZoneHost::ReceiveTruth(const uint8_t* Data, size_t Size, GameTimeMs Now)
	{
		P->Now = Now;
		if (!P->TruthCh.Feed(Data, Size)) ++P->Stats.BadMessages;
		MsgType Type = MsgType::None;
		std::vector<uint8_t> Payload;
		while (P->TruthCh.Pop(Type, Payload)) P->DispatchTruth(Type, Payload);
	}

	bool ZoneHost::TakeTruthPacket(std::vector<uint8_t>& Out) { return P->TruthCh.TakePacket(Out); }

	void ZoneHost::ReceivePeer(HostId From, const uint8_t* Data, size_t Size, GameTimeMs Now)
	{
		P->Now = Now;
		const auto It = P->Peers.find(From);
		if (It == P->Peers.end()) return;
		Peer& Pe = It->second;
		if (!Pe.Ch.Feed(Data, Size)) ++P->Stats.BadMessages;
		MsgType Type = MsgType::None;
		std::vector<uint8_t> Payload;
		while (Pe.Ch.Pop(Type, Payload)) P->DispatchPeer(From, Pe, Type, Payload);
	}

	bool ZoneHost::TakePeerPacket(HostId To, std::vector<uint8_t>& Out)
	{
		const auto It = P->Peers.find(To);
		if (It == P->Peers.end())
		{
			Out.clear();
			return false;
		}
		return It->second.Ch.TakePacket(Out);
	}

	void ZoneHost::Tick(GameTimeMs Now)
	{
		P->Now = Now;
		if (!P->bTruthReady) return;
		P->TrimPoses(Now);
		P->UpdateLocalWant();
		P->UpdateCopies();
		P->SendPoses(Now);
		P->Handover(Now);
		P->SendChecks(Now);
		// Accueils jamais utilisés : rendus à la Vérité.
		for (auto It = P->Grants.begin(); It != P->Grants.end();)
		{
			if (It->second.AtMs + P->Config.GrantTimeoutMs >= Now)
			{
				++It;
				continue;
			}
			const ArrivalGrantMsg& G = It->second.Grant;
			DepartureMsg D;
			D.PlayerKey = G.PlayerKey;
			D.Player = G.Player;
			D.MaxStrokeSeq = G.MaxStrokeSeq;
			D.MaxTxSeq = G.MaxTxSeq;
			D.ReserveG = G.ReserveG;
			D.ReserveCapacityG = G.ReserveCapacityG;
			for (const auto& Entry : P->Peers) D.PeerMarks.emplace_back(Entry.first, Entry.second.MsgsOut);
			P->SendTruth(ZoneMsg::Departure, D);
			++P->Stats.GrantTimeouts;
			It = P->Grants.erase(It);
		}
		// Poussière rendue par la Vérité pour un joueur qui arrive.
		for (auto It = P->PendingDust.begin(); It != P->PendingDust.end();)
		{
			if (P->Cores.Session->IsPresent(It->first))
			{
				P->Cores.Session->CreditDust(It->first, It->second);
				P->Stats.DustCreditedG += uint64_t(It->second);
				P->PendingDustSince.erase(It->first);
				It = P->PendingDust.erase(It);
			}
			else if (P->PendingDustSince[It->first] + P->Config.GrantTimeoutMs < Now)
			{
				DustMsg M;
				M.Player = It->first;
				M.DustG = It->second;
				P->SendTruth(ZoneMsg::LateDust, M);
				P->PendingDustSince.erase(It->first);
				It = P->PendingDust.erase(It);
			}
			else
			{
				++It;
			}
		}
	}

	void ZoneHost::AppendResidencyFocus(std::vector<Vec3d>& Focus) const
	{
		for (const auto& Entry : P->Peers)
		{
			for (const auto& Po : Entry.second.Poses)
			{
				if (!Po.second.empty()) Focus.push_back(Po.second.back().Where);
			}
		}
	}

	bool ZoneHost::IsReady() const { return P->bTruthReady; }
	HostId ZoneHost::Self() const { return P->Config.Self; }
	const ZoneMap& ZoneHost::Map() const { return P->Map; }
	const ZoneStats& ZoneHost::Stats() const { return P->Stats; }
	const ChannelStats& ZoneHost::TruthLinkStats() const { return P->TruthCh.Stats(); }

	const ChannelStats* ZoneHost::PeerLinkStats(HostId PeerId) const
	{
		const auto It = P->Peers.find(PeerId);
		return It == P->Peers.end() ? nullptr : &It->second.Ch.Stats();
	}

	std::vector<MaskTileId> ZoneHost::ReadyCopies() const
	{
		std::vector<MaskTileId> Out;
		for (const auto& Entry : P->Peers)
		{
			for (const auto& M : Entry.second.Mine)
			{
				if (M.second.bReady && P->Cores.Mask->IsTileLoaded(M.first)) Out.push_back(M.first);
			}
		}
		return Out;
	}

	size_t ZoneHost::RedirectsInFlight() const { return P->Redirected.size(); }

	// IZoneHooks ----------------------------------------------------------------------

	IZoneHooks::ArrivalStatus ZoneHost::ResolveArrival(uint64_t PlayerKey, Arrival& Out)
	{
		if (!P->bTruthReady) return ArrivalStatus::Pending;
		const auto It = P->Grants.find(PlayerKey);
		if (It == P->Grants.end())
		{
			if (P->Requested.insert(PlayerKey).second)
			{
				ArrivalRequestMsg M;
				M.PlayerKey = PlayerKey;
				P->SendTruth(ZoneMsg::ArrivalRequest, M);
			}
			return ArrivalStatus::Pending;
		}
		const ArrivalGrantMsg& G = It->second.Grant;
		if (G.FromHost != kNoHost && G.FromHost != P->Config.Self)
		{
			const auto Pe = P->Peers.find(G.FromHost);
			if (Pe != P->Peers.end() && Pe->second.MsgsIn < G.PeerMark)
			{
				// Les derniers passages du joueur, relayés par l'hôte quitté, ne sont pas tous là.
				++P->Stats.ArrivalsWaitedMark;
				return ArrivalStatus::Pending;
			}
		}
		Out.Player = G.Player;
		Out.MaxStrokeSeq = G.MaxStrokeSeq;
		Out.MaxTxSeq = G.MaxTxSeq;
		Out.ReserveG = G.ReserveG;
		Out.ReserveCapacityG = G.ReserveCapacityG;
		P->SeedPositions(G.Player);
		P->Grants.erase(It);
		++P->Stats.Arrivals;
		return ArrivalStatus::Ready;
	}

	void ZoneHost::OnDeparture(const PlayerRecord& Record, MassG ReserveG, MassG CapacityG, bool bRedirected)
	{
		DepartureMsg D;
		D.PlayerKey = Record.PlayerKey;
		D.Player = Record.Player;
		D.MaxStrokeSeq = Record.MaxStrokeSeq;
		D.MaxTxSeq = Record.MaxTxSeq;
		D.ReserveG = ReserveG;
		D.ReserveCapacityG = CapacityG;
		D.bRedirected = bRedirected;
		for (const auto& Entry : P->Peers) D.PeerMarks.emplace_back(Entry.first, Entry.second.MsgsOut);
		P->SendTruth(ZoneMsg::Departure, D);
		P->Redirected.erase(Record.Player);
	}

	bool ZoneHost::IsTruth() const { return false; }

	void ZoneHost::ForwardTx(const TxRequest& Request) { P->SendTruth(ZoneMsg::ForwardTx, Request); }

	IEconomyAuthority& ZoneHost::DepotEconomy() { return P->Proxy; }

	bool ZoneHost::OwnsTile(MaskTileId Tile) const { return P->Owns(Tile); }

	bool ZoneHost::ForeignTileReady(MaskTileId Tile) const
	{
		const HostId Owner = P->Map.OwnerOfTile(Tile);
		const auto Pe = P->Peers.find(Owner);
		if (Pe == P->Peers.end()) return false;
		const auto It = Pe->second.Mine.find(Tile);
		return It != Pe->second.Mine.end() && It->second.bReady && P->Cores.Mask->IsTileLoaded(Tile);
	}

	void ZoneHost::OnLocalStroke(const ReplicatedStroke& Stroke, const CleanResult& Local)
	{
		(void)Local;
		P->ForwardHomeStroke(Stroke);
	}

	void ZoneHost::SetClientInterest(const std::set<MaskTileId>& ForeignTiles) { P->ClientWant = ForeignTiles; }

	void ZoneHost::OnCellDeltas(const std::vector<CellValue>& Cells)
	{
		CellListMsg M;
		M.Cells = Cells;
		P->SendTruth(ZoneMsg::CellDeltas, M);
	}

	AreaCm2 ZoneHost::TeamCleanedCm2(AreaCm2 Local) const { return Local + P->ForeignSum; }
}
