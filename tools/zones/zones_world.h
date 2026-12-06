// Pansélinos - tests de la coop à 8 sur 2 hôtes : la Vérité, deux hôtes de
// zone (listen servers, chacun avec son joueur local) et leurs joueurs, avec
// les vrais cœurs (E0-1, E0-3, E0-4, E0-10) et un réseau simulé (latence,
// gigue, pertes rattrapées par renvoi, comme un canal fiable et ordonné).
//
// Tout est déterministe : horloge entière, générateur pseudo-aléatoire à
// graine, ordre fixe, positions en millimètres entiers, géométrie en flottant
// strict (zones_scenario.cpp).
#pragma once

#include "Zones/PanTruth.h"
#include "Zones/PanZoneClient.h"
#include "Zones/PanZoneHost.h"

#include "CleaningTools/PanPlayerTools.h"
#include "CleaningTools/PanToolBalance.h"
#include "Cleanliness/PanCleanliness.h"
#include "Depot/PanDepot.h"
#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanEconomyCatalog.h"

#include "zones_scenario.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <deque>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace ZWorld
{
	using namespace Pan::Contracts;
	using namespace Pan::Coop;
	using namespace Pan::Zones;

	inline int GFailures = 0;

	inline void Check(bool bOk, const char* What)
	{
		if (!bOk)
		{
			++GFailures;
			std::printf("ECHEC : %s\n", What);
		}
	}

	inline std::string ReadFile(const char* Path)
	{
		std::ifstream F(Path, std::ios::binary);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}

	struct Rng
	{
		uint64_t S;
		explicit Rng(uint64_t Seed) : S(Seed ? Seed : 1) {}
		uint64_t Next()
		{
			S ^= S >> 12;
			S ^= S << 25;
			S ^= S >> 27;
			return S * 0x2545F4914F6CDD1Dull;
		}
		uint32_t Below(uint32_t N) { return N ? uint32_t(Next() % N) : 0; }
	};

	struct NetParams
	{
		GameTimeMs OneWayMs = 75;
		GameTimeMs JitterMs = 10;
		uint32_t LossPermil = 0;
	};

	/** Lien fiable et ordonné (un sens). */
	struct Link
	{
		struct Packet
		{
			GameTimeMs At = 0;
			std::vector<uint8_t> Bytes;
		};
		std::deque<Packet> Queue;
		GameTimeMs Last = 0;
		uint64_t Bytes = 0;
		uint64_t WindowBytes = 0;  // depuis la dernière remise à zéro (mesures)

		void Send(std::vector<uint8_t>&& Data, GameTimeMs Now, const NetParams& Net, Rng& R)
		{
			GameTimeMs Delay = Net.OneWayMs + GameTimeMs(R.Below(uint32_t(Net.JitterMs + 1)));
			while (Net.LossPermil && R.Below(1000) < Net.LossPermil) Delay += 2 * Net.OneWayMs + 20;
			Packet P;
			P.At = std::max(Now + Delay, Last);
			Last = P.At;
			Bytes += Data.size();
			WindowBytes += Data.size();
			P.Bytes = std::move(Data);
			Queue.push_back(std::move(P));
		}

		template <class F>
		void Deliver(GameTimeMs Now, F&& Fn)
		{
			while (!Queue.empty() && Queue.front().At <= Now)
			{
				Packet P = std::move(Queue.front());
				Queue.pop_front();
				Fn(P.Bytes);
			}
		}
	};

	struct Balance
	{
		Pan::CleaningTools::ToolBalance Tools;
		Pan::Economy::EconomyCatalog Catalog;
		bool bOk = false;

		explicit Balance(const char* Path)
		{
			const std::string Text = ReadFile(Path);
			std::string Error;
			std::vector<std::string> Errors;
			bOk = Pan::CleaningTools::LoadToolBalanceJson(Text, Tools, Error)
				&& Pan::Economy::LoadCatalogFromJson(Text, Catalog, Errors);
			if (!bOk) std::printf("Équilibrage illisible (%s) : %s\n", Path, Error.c_str());
		}
	};

	struct Latency
	{
		std::vector<GameTimeMs> Samples;
		GameTimeMs Percentile(int P) const
		{
			if (Samples.empty()) return -1;
			std::vector<GameTimeMs> S = Samples;
			std::sort(S.begin(), S.end());
			return S[std::min(S.size() - 1, S.size() * size_t(P) / 100)];
		}
	};

	/** Brosse à dents synthétique, comme la brosse libre (FollowAim, PR 15)
	 *  au plus vite : 42 passages de 2 mm par seconde (83 mm/s, sous les
	 *  100 mm/s de la brosse), en rangées de 30 cm espacées de 2 cm, la tête
	 *  à moins de 1,5 m des pieds. Tout en millimètres entiers. */
	struct Brush
	{
		uint32_t PerSecond = 42;
		uint32_t Acc = 0;
		int64_t HeadE = 0;
		int64_t HeadN = 0;
		int64_t RowLeft = 0;   // mm restants dans la rangée
		int64_t Shift = 0;     // mm restants du décalage vers le nord
		int64_t DirE = 2;      // +2 / -2 mm par passage
		bool bChain = false;

		/** Prochains passages de la trame (0, 1 ou 2), dans Out ; Seq attribué par l'appelant. */
		template <class F>
		void Tick(int64_t FeetE, int64_t FeetN, GameTimeMs Now, uint32_t DtMs, F&& Emit)
		{
			Acc += PerSecond * DtMs;
			while (Acc >= 1000)
			{
				Acc -= 1000;
				const int64_t DE = HeadE - FeetE, DN = HeadN - FeetN;
				if (!bChain || DE * DE + DN * DN > 1500 * 1500)
				{
					HeadE = FeetE + 400;
					HeadN = FeetN - 300;
					RowLeft = 300;
					Shift = 0;
					DirE = 2;
					bChain = true;
				}
				int64_t E1 = HeadE, N1 = HeadN;
				if (Shift > 0)
				{
					N1 += 2;
					Shift -= 2;
					if (Shift == 0) RowLeft = 300;
				}
				else
				{
					E1 += DirE;
					RowLeft -= 2;
					if (RowLeft == 0)
					{
						Shift = 20;
						DirE = -DirE;
					}
				}
				CleanStroke S;
				S.Tool = ToolId::Toothbrush;
				S.WidthMm = 20;
				S.TimeMs = Now;
				S.DurationMs = 24;
				ZoneScenario::StrokeGeometry(HeadE, HeadN, E1, N1, S);
				HeadE = E1;
				HeadN = N1;
				Emit(S);
			}
		}
	};

	/** Déplacement entre des points (mm), à vitesse constante. */
	struct Walker
	{
		int64_t E = 0;
		int64_t N = 0;
		std::vector<std::pair<int64_t, int64_t>> Route;  // parcourue en boucle
		size_t Next = 0;
		int64_t SpeedMmPerS = 0;
		uint64_t Legs = 0;  // points atteints

		void Tick(uint32_t DtMs)
		{
			if (Route.empty() || SpeedMmPerS <= 0) return;
			int64_t Budget = SpeedMmPerS * int64_t(DtMs) / 1000;
			while (Budget > 0)
			{
				const auto& T = Route[Next];
				const int64_t DE = T.first - E, DN = T.second - N;
				const int64_t Dist = std::max(DE < 0 ? -DE : DE, DN < 0 ? -DN : DN);  // trajets en ligne droite le long d'un axe
				if (Dist <= Budget)
				{
					E = T.first;
					N = T.second;
					Budget -= Dist;
					Next = (Next + 1) % Route.size();
					++Legs;
					if (Dist == 0) break;
					continue;
				}
				E += DE == 0 ? 0 : (DE > 0 ? Budget : -Budget);
				N += DN == 0 ? 0 : (DN > 0 ? Budget : -Budget);
				Budget = 0;
			}
		}
	};

	struct World;

	/** Hôte de zone : listen server avec son joueur local. */
	struct Host
	{
		HostId Id = kNoHost;
		ZoneHost Zone;
		Pan::Cleanliness::CleanlinessAuthority Mask;
		Pan::CleaningTools::ToolHost Tools;
		Pan::Economy::EconomyAuthority Mirror;
		std::unique_ptr<Pan::Depot::Depot> Depot;
		GameEventBus Bus;
		std::unique_ptr<HostSession> Session;
		Link ToTruth, FromTruth;
		std::map<HostId, Link> ToPeer;  // liens sortants

		// Joueur de la machine hôte
		uint64_t LocalKey = 0;
		PlayerId LocalId = kNoPlayer;
		uint32_t LocalOffset = 0;
		uint32_t LocalToolSeq = 0;
		Walker LocalWalk;
		Brush LocalBrush;
		bool bLocalClean = false;
		uint64_t LocalSent = 0, LocalAccepted = 0, LocalRefused = 0;

		static Pan::Cleanliness::CleanlinessConfig MaskConfig(const Pan::Cleanliness::ITileOwnership* Owner)
		{
			Pan::Cleanliness::CleanlinessConfig C;
			C.bAuthority = true;
			C.Ownership = Owner;
			// Les essais longs touchent des centaines de tuiles : sans plafond, on
			// compare des dessins entiers (le plafond fond les plus vieilles tuiles
			// dans leur cellule, GDD §2.4, et perd leur dessin).
			C.DormantBudgetBytes = size_t(1) << 32;
			return C;
		}

		static Pan::Economy::EconomyOptions Mirrored()
		{
			Pan::Economy::EconomyOptions O;
			O.bIsAuthority = false;
			return O;
		}

		Host(HostId InId, const Balance& B, const HostConfig& Config, const ZoneHostConfig& ZConfig)
			: Id(InId), Zone(ZConfig), Mask(MaskConfig(&Zone)), Tools(B.Tools), Mirror(B.Catalog, Mirrored())
		{
			Mask.SetDustDensity(B.Tools.DustDensityGPerM2);
			Tools.SyncEconomy(&Mirror);
			Pan::Depot::DepotConfig D;
			D.Depot = KeyToId("depot_test");
			D.Position = ZoneScenario::GroundMm(0, -20000);
			D.PricePerKg = B.Tools.RawDustPricePerKg;
			Depot = std::make_unique<Pan::Depot::Depot>(D);
			HostCores Cores;
			Cores.Mask = &Mask;
			Cores.Tools = &Tools;
			Cores.Economy = &Mirror;
			Cores.Depots.push_back(Depot.get());
			Cores.Events = &Bus;
			Cores.Zone = &Zone;
			Session = std::make_unique<HostSession>(Cores, Config);
			Bus.Subscribe(&Session->EventRelay());
			ZoneHostCores ZC;
			ZC.Mask = &Mask;
			ZC.Mirror = &Mirror;
			ZC.Session = Session.get();
			Zone.Attach(ZC);
		}
	};

	inline Pan::Cleanliness::CleanlinessConfig ClientMask(const Balance& B)
	{
		Pan::Cleanliness::CleanlinessConfig C;
		C.bAuthority = false;
		C.DustDensityGPerM2 = B.Tools.DustDensityGPerM2;
		return C;
	}

	/** Joueur distant. */
	struct Client : public IClientListener
	{
		World* W = nullptr;
		uint64_t Key = 0;
		Pan::Cleanliness::CleanlinessAuthority Mask;
		Pan::Economy::EconomyAuthority Mirror;
		GameEventBus Bus;
		std::unique_ptr<ZoneClient> ZC;
		struct Conn
		{
			ConnectionId Id = kNoConnection;
			Link Up, Down;
			bool bHostClosed = false;
		};
		std::map<HostId, Conn> Conns;
		Walker Walk;
		Brush Brushing;
		bool bClean = false;
		uint32_t ToolSeq = 0;
		uint64_t Sent = 0, Accepted = 0, Refused = 0, OutOfReach = 0, Duplicates = 0;
		std::map<uint32_t, GameTimeMs> SentAt;   // séquence de l'outil -> instant
		std::deque<std::pair<GameTimeMs, std::pair<int64_t, int64_t>>> FeetHistory;
		std::vector<TxRecord> TxResults;
		uint64_t SwitchesSeen = 0;

		Client(World* InW, uint64_t InKey, const Balance& B, const ClientConfig& Config);

		std::pair<int64_t, int64_t> DelayedFeet(GameTimeMs Now, GameTimeMs DelayMs) const
		{
			std::pair<int64_t, int64_t> Out = FeetHistory.empty() ? std::make_pair(Walk.E, Walk.N) : FeetHistory.front().second;
			for (const auto& S : FeetHistory)
			{
				if (S.first + DelayMs <= Now) Out = S.second;
			}
			return Out;
		}

		void OnStrokeResult(const CleanResult& Result, MassG ReserveG) override;
		void OnTxResult(const TxRecord& Record) override { TxResults.push_back(Record); }
	};

	struct Measure
	{
		Latency Confirm;      // passage confirmé à son joueur (hôte d'ici)
		Latency SwitchMs;     // bascules : Redirect reçu -> prêt chez le nouvel hôte
	};

	struct RefObserver : public IZoneStrokeObserver
	{
		Pan::Cleanliness::CleanlinessAuthority* Ref = nullptr;
		uint64_t Applied = 0, Refused = 0;
		void OnHomeStroke(HostId Host, const ReplicatedStroke& Stroke) override
		{
			const CleanResult R = Ref->ApplyStroke(Stroke.Stroke, Stroke.Limits);
			if (R.IsAccepted()) ++Applied;
			else
			{
				++Refused;
				if (std::getenv("PAN_ZONES_DEBUG")) std::printf("  référence : refus %d du passage %u/%u (hôte %u)\n", int(R.Refusal), Stroke.Stroke.Id.Player, Stroke.Stroke.Id.Seq, Host);
			}
		}
	};

	struct World
	{
		const Balance& B;
		NetParams ClientNet;
		NetParams PeerNet;
		ClientConfig ClientCfg;
		Rng R;
		GameTimeMs Now = 0;
		static constexpr uint32_t kDtMs = 32;

		Pan::Economy::EconomyAuthority Economy;
		ZoneMap Map;
		std::unique_ptr<TruthService> Truth;
		std::vector<std::unique_ptr<Host>> Hosts;
		std::vector<std::unique_ptr<Client>> Clients;
		Measure M;
		bool bMeasure = false;

		// Référence : un seul masque qui applique tous les passages jugés.
		Pan::Cleanliness::CleanlinessAuthority Ref;
		RefObserver Observer;

		static Pan::Economy::EconomyOptions Authority()
		{
			Pan::Economy::EconomyOptions O;
			O.bIsAuthority = true;
			return O;
		}

		static Pan::Cleanliness::CleanlinessConfig RefConfig()
		{
			Pan::Cleanliness::CleanlinessConfig C;
			C.bAuthority = true;
			C.DormantBudgetBytes = size_t(1) << 40;
			C.UnloadRadiusM = 1.0e9;  // jamais rien au repos : toutes les marges dessinées
			return C;
		}

		World(const Balance& InB, const ZoneMap& InMap, const NetParams& InClientNet, const NetParams& InPeerNet, uint64_t Seed,
			const HostConfig& HConfig, const ClientConfig& CConfig, bool bHandover)
			: B(InB), ClientNet(InClientNet), PeerNet(InPeerNet), ClientCfg(CConfig), R(Seed), Economy(InB.Catalog, Authority()), Map(InMap), Ref(RefConfig())
		{
			Ref.SetDustDensity(B.Tools.DustDensityGPerM2);
			Observer.Ref = &Ref;
			Truth = std::make_unique<TruthService>(Economy, Map);
			for (HostId H = 1; H <= 2; ++H)
			{
				ZoneHostConfig ZC;
				ZC.Self = H;
				ZC.bHandover = bHandover;
				Hosts.push_back(std::make_unique<Host>(H, B, HConfig, ZC));
				Truth->AddHost(H);
				Hosts.back()->Zone.SetStrokeObserver(&Observer);
			}
			for (auto& A : Hosts)
			{
				for (auto& Bh : Hosts)
				{
					if (A->Id == Bh->Id) continue;
					A->Zone.AddPeer(Bh->Id);
					A->ToPeer[Bh->Id];
				}
			}
		}

		Host& HostOf(HostId Id) { return *Hosts[size_t(Id - 1)]; }

		/** Lien Vérité <-> hôte : boucle locale chez l'hôte 1 (créateur), réseau pour l'autre. */
		NetParams TruthNet(HostId Id) const
		{
			if (Id == 1) return NetParams{ 0, 0, 0 };
			return PeerNet;
		}

		void SetLocalPlayer(HostId H, uint64_t Key, int64_t E, int64_t N)
		{
			Host& Ho = HostOf(H);
			Ho.LocalKey = Key;
			Ho.LocalWalk.E = E;
			Ho.LocalWalk.N = N;
		}

		Client& AddClient(uint64_t Key, HostId H, int64_t E, int64_t N)
		{
			Clients.push_back(std::make_unique<Client>(this, Key, B, ClientCfg));
			Client& C = *Clients.back();
			C.Walk.E = E;
			C.Walk.N = N;
			C.ZC->Start(Key, H, Now);
			return C;
		}

		void StepClient(Client& C)
		{
			C.FeetHistory.emplace_back(Now, std::make_pair(C.Walk.E, C.Walk.N));
			while (C.FeetHistory.size() > 64) C.FeetHistory.pop_front();
			for (auto& Entry : C.Conns)
			{
				const HostId H = Entry.first;
				Entry.second.Down.Deliver(Now, [&](const std::vector<uint8_t>& P) { C.ZC->Receive(H, P.data(), P.size(), Now); });
			}
			for (auto It = C.Conns.begin(); It != C.Conns.end();)
			{
				if (It->second.bHostClosed && It->second.Down.Queue.empty())
				{
					const HostId H = It->first;
					It = C.Conns.erase(It);
					C.ZC->OnConnectionClosed(H);
				}
				else
				{
					++It;
				}
			}
			const Vec3d Feet = ZoneScenario::GroundMm(C.Walk.E, C.Walk.N);
			C.Mask.UpdateResidency(std::vector<Vec3d>{ Feet });
			C.ZC->Tick(Now);
			if (!C.ZC->IsSwitching() && C.ZC->Stats().Switches > C.SwitchesSeen)
			{
				C.SwitchesSeen = C.ZC->Stats().Switches;
				if (bMeasure) M.SwitchMs.Samples.push_back(C.ZC->Stats().LastSwitchMs);
			}
			if (C.bClean && (C.ZC->IsReady() || C.ZC->IsSwitching()))
			{
				C.Brushing.Tick(C.Walk.E, C.Walk.N, Now, kDtMs, [&](CleanStroke S) {
					S.Id.Seq = ++C.ToolSeq;
					if (C.ZC->SendStroke(S))
					{
						++C.Sent;
						C.SentAt[S.Id.Seq] = Now;
					}
					else
					{
						--C.ToolSeq;
					}
				});
			}
			HostId To = kNoHost;
			std::vector<uint8_t> Packet;
			while (C.ZC->TakePacket(To, Packet))
			{
				auto It = C.Conns.find(To);
				if (It == C.Conns.end())
				{
					It = C.Conns.emplace(To, Client::Conn()).first;
					It->second.Id = HostOf(To).Session->OpenConnection();
				}
				It->second.Up.Send(std::move(Packet), Now, ClientNet, R);
			}
		}

		void StepHost(Host& Ho)
		{
			for (auto& Ptr : Clients)
			{
				const auto It = Ptr->Conns.find(Ho.Id);
				if (It == Ptr->Conns.end() || It->second.bHostClosed) continue;
				const ConnectionId Conn = It->second.Id;
				It->second.Up.Deliver(Now, [&](const std::vector<uint8_t>& P) { Ho.Session->Receive(Conn, P.data(), P.size(), Now); });
			}
			Ho.FromTruth.Deliver(Now, [&](const std::vector<uint8_t>& P) { Ho.Zone.ReceiveTruth(P.data(), P.size(), Now); });
			for (auto& Other : Hosts)
			{
				if (Other->Id == Ho.Id) continue;
				Other->ToPeer[Ho.Id].Deliver(Now, [&](const std::vector<uint8_t>& P) { Ho.Zone.ReceivePeer(Other->Id, P.data(), P.size(), Now); });
			}

			std::vector<Vec3d> Focus;
			// Joueur local
			if (Ho.LocalKey != 0 && Ho.LocalId == kNoPlayer)
			{
				Ho.LocalId = Ho.Session->AddLocalPlayer(Ho.LocalKey, Now);
				if (Ho.LocalId != kNoPlayer) Ho.LocalOffset = Ho.Session->NextStrokeSeq(Ho.LocalId) - 1;
			}
			if (Ho.LocalId != kNoPlayer)
			{
				const Vec3d Feet = ZoneScenario::GroundMm(Ho.LocalWalk.E, Ho.LocalWalk.N);
				Ho.Session->SetPlayerPosition(Ho.LocalId, Feet, Now);
				Focus.push_back(Feet);
				if (Ho.bLocalClean)
				{
					Ho.LocalBrush.Tick(Ho.LocalWalk.E, Ho.LocalWalk.N, Now, kDtMs, [&](CleanStroke S) {
						S.Id.Player = Ho.LocalId;
						S.Id.Seq = ++Ho.LocalToolSeq + Ho.LocalOffset;
						++Ho.LocalSent;
						const CleanResult Res = Ho.Session->SubmitLocalStroke(S, Now);
						if (Res.IsAccepted()) ++Ho.LocalAccepted;
						else ++Ho.LocalRefused;
					});
				}
			}
			for (auto& Ptr : Clients)
			{
				Client& C = *Ptr;
				const auto It = C.Conns.find(Ho.Id);
				if (It == C.Conns.end() || It->second.bHostClosed) continue;
				const PlayerId Pl = Ho.Session->PlayerOf(It->second.Id);
				if (Pl == kNoPlayer) continue;
				const auto F = C.DelayedFeet(Now, ClientNet.OneWayMs);
				Ho.Session->SetPlayerPosition(Pl, ZoneScenario::GroundMm(F.first, F.second), Now);
				Focus.push_back(ZoneScenario::GroundMm(C.Walk.E, C.Walk.N));
			}
			Ho.Zone.AppendResidencyFocus(Focus);
			Ho.Mask.UpdateResidency(Focus);
			Ho.Session->Tick(Now);
			Ho.Zone.Tick(Now);

			for (auto& Ptr : Clients)
			{
				Client& C = *Ptr;
				const auto It = C.Conns.find(Ho.Id);
				if (It == C.Conns.end() || It->second.bHostClosed) continue;
				std::vector<uint8_t> Packet;
				while (Ho.Session->TakePacket(It->second.Id, Packet)) It->second.Down.Send(std::move(Packet), Now, ClientNet, R);
				if (Ho.Session->ShouldClose(It->second.Id))
				{
					// Fermée par l'hôte (Bye) : tout ce qui précède est parti.
					Ho.Session->CloseConnection(It->second.Id, Now);
					It->second.bHostClosed = true;
				}
			}
			std::vector<uint8_t> Packet;
			while (Ho.Zone.TakeTruthPacket(Packet)) Ho.ToTruth.Send(std::move(Packet), Now, TruthNet(Ho.Id), R);
			for (auto& Entry : Ho.ToPeer)
			{
				while (Ho.Zone.TakePeerPacket(Entry.first, Packet)) Entry.second.Send(std::move(Packet), Now, PeerNet, R);
			}
		}

		void StepTruth()
		{
			for (auto& Ho : Hosts)
			{
				const HostId H = Ho->Id;
				Ho->ToTruth.Deliver(Now, [&](const std::vector<uint8_t>& P) { Truth->Receive(H, P.data(), P.size(), Now); });
			}
			Truth->Tick(Now);
			for (auto& Ho : Hosts)
			{
				std::vector<uint8_t> Packet;
				while (Truth->TakePacket(Ho->Id, Packet)) Ho->FromTruth.Send(std::move(Packet), Now, TruthNet(Ho->Id), R);
			}
		}

		void Step()
		{
			for (auto& C : Clients) C->Walk.Tick(kDtMs);
			for (auto& Ho : Hosts) Ho->LocalWalk.Tick(kDtMs);
			// La référence charge tout ce que voit un joueur et ne rend rien.
			std::vector<Vec3d> All;
			for (auto& C : Clients) All.push_back(ZoneScenario::GroundMm(C->Walk.E, C->Walk.N));
			for (auto& Ho : Hosts)
			{
				if (Ho->LocalKey != 0) All.push_back(ZoneScenario::GroundMm(Ho->LocalWalk.E, Ho->LocalWalk.N));
			}
			Ref.UpdateResidency(All);
			for (auto& C : Clients) StepClient(*C);
			for (auto& Ho : Hosts) StepHost(*Ho);
			StepTruth();
			Now += kDtMs;
		}

		void RunUntil(GameTimeMs T)
		{
			while (Now < T) Step();
		}

		void SetCleaning(bool bOn)
		{
			for (auto& C : Clients) C->bClean = bOn;
			for (auto& Ho : Hosts) Ho->bLocalClean = bOn;
		}

		bool AllReady() const
		{
			for (const auto& C : Clients)
			{
				if (!C->ZC->IsReady()) return false;
			}
			for (const auto& Ho : Hosts)
			{
				if (Ho->LocalKey != 0 && Ho->LocalId == kNoPlayer) return false;
			}
			return true;
		}

		// Vérifications -------------------------------------------------------------

		struct Exactness
		{
			size_t RefTiles = 0;
			size_t OwnerMismatch = 0;
			size_t CopiesCompared = 0;
			size_t CopyMismatch = 0;
			size_t ClientCompared = 0;
			size_t ClientMismatch = 0;
			AreaCm2 RefArea = 0;
			AreaCm2 HostsArea = 0;
			AreaCm2 TruthTeam = 0;
		};

		Exactness CompareWithReference()
		{
			Exactness X;
			std::vector<MaskTileId> Tiles;
			Ref.TilesNear(Vec3d{ kMoonRadiusM, 0.0, 0.0 }, 1.0e7, Tiles);
			X.RefTiles = Tiles.size();
			for (const MaskTileId T : Tiles)
			{
				const HostId Owner = Map.OwnerOfTile(T);
				Host& Ho = HostOf(Owner);
				if (!Ho.Mask.LoadTile(T) || Ho.Mask.TileHash(T) != Ref.TileHash(T))
				{
					++X.OwnerMismatch;
					if (std::getenv("PAN_ZONES_DEBUG"))
					{
						std::vector<uint8_t> A(768 * 768), Bv(768 * 768);
						Ho.Mask.CopyTexels(T, 0, 0, 768, 768, A.data());
						Ref.CopyTexels(T, 0, 0, 768, 768, Bv.data());
						int Diff = 0, MinX = 9999, MaxX = -1, MinY = 9999, MaxY = -1, OnlyRef = 0;
						for (int Y = 0; Y < 768; ++Y)
							for (int Xx = 0; Xx < 768; ++Xx)
							{
								const size_t I = size_t(Y) * 768 + size_t(Xx);
								if (A[I] != Bv[I])
								{
									++Diff;
									if (Bv[I] > A[I]) ++OnlyRef;
									MinX = std::min(MinX, Xx); MaxX = std::max(MaxX, Xx); MinY = std::min(MinY, Y); MaxY = std::max(MaxY, Y);
								}
							}
						MaskTileFrame Fr;
						Pan::Cleanliness::CleanlinessAuthority::ComputeTileFrame(T, Fr);
						const Vec3d O = ZoneScenario::GroundMm(0, 0);
						Vec3d Ea, No, Up;
						LocalFrameAt(O, Ea, No, Up);
						const double Cx = Fr.Origin.X + (Fr.East.X + Fr.North.X) * 15.36 - O.X;
						const double Cy = Fr.Origin.Y + (Fr.East.Y + Fr.North.Y) * 15.36 - O.Y;
						const double Cz = Fr.Origin.Z + (Fr.East.Z + Fr.North.Z) * 15.36 - O.Z;
						std::printf("  tuile %llx hôte %u (centre à %.0f m est, %.0f m nord) : %d texels différents (%d où la référence a plus), x %d..%d y %d..%d\n",
							static_cast<unsigned long long>(T), Owner, Cx * Ea.X + Cy * Ea.Y + Cz * Ea.Z, Cx * No.X + Cy * No.Y + Cz * No.Z, Diff, OnlyRef, MinX, MaxX, MinY, MaxY);
					}
				}
			}
			for (auto& Ho : Hosts)
			{
				for (const MaskTileId T : Ho->Zone.ReadyCopies())
				{
					if (!Ref.IsTileLoaded(T)) continue;  // jamais touchée : vierge des deux côtés
					++X.CopiesCompared;
					if (Ho->Mask.TileHash(T) != Ref.TileHash(T)) ++X.CopyMismatch;
				}
				X.HostsArea += Ho->Mask.TeamCleanedCm2();
			}
			for (auto& C : Clients)
			{
				std::vector<MaskTileId> Held;
				C->Mask.TilesNear(Vec3d{ kMoonRadiusM, 0.0, 0.0 }, 1.0e7, Held);
				for (const MaskTileId T : Held)
				{
					if (!C->ZC->IsReady() || !C->ZC->Session().HoldsTile(T) || !Ref.IsTileLoaded(T)) continue;
					++X.ClientCompared;
					if (C->Mask.TileHash(T) != Ref.TileHash(T)) ++X.ClientMismatch;
				}
			}
			X.RefArea = Ref.TeamCleanedCm2();
			X.TruthTeam = Truth->TeamCleanedCm2();
			return X;
		}

		bool MirrorsMatch() const
		{
			const uint64_t H = Economy.StateHash();
			for (const auto& Ho : Hosts)
			{
				if (Ho->Mirror.StateHash() != H) return false;
			}
			for (const auto& C : Clients)
			{
				if (C->Mirror.StateHash() != H) return false;
			}
			return true;
		}

		uint64_t StateHash() const
		{
			uint64_t H = Truth->StateHash();
			for (const auto& Ho : Hosts)
			{
				H = HashU64(H, Ho->Mask.StateHash());
				H = HashU64(H, Ho->Session->StateHash());
				H = HashU64(H, Ho->Tools.StateHash());
			}
			for (const auto& C : Clients) H = HashU64(H, C->Mask.MaskHash());
			return HashU64(H, Ref.StateHash());
		}
	};

	inline Client::Client(World* InW, uint64_t InKey, const Balance& B, const ClientConfig& Config)
		: W(InW), Key(InKey), Mask(ClientMask(B)), Mirror(B.Catalog, Host::Mirrored())
	{
		Mask.SetDustDensity(B.Tools.DustDensityGPerM2);
		ClientCores Cores;
		Cores.Mask = &Mask;
		Cores.Economy = &Mirror;
		Cores.Events = &Bus;
		ZC = std::make_unique<ZoneClient>(Cores, this, Config);
	}

	inline void Client::OnStrokeResult(const CleanResult& Result, MassG ReserveG)
	{
		(void)ReserveG;
		if (Result.IsAccepted()) ++Accepted;
		else
		{
			++Refused;
			if (Result.Refusal == CleanRefusal::OutOfReach) ++OutOfReach;
			if (Result.Refusal == CleanRefusal::Duplicate) ++Duplicates;
		}
		const auto It = SentAt.find(Result.Stroke.Seq);
		if (It != SentAt.end())
		{
			if (W->bMeasure) W->M.Confirm.Samples.push_back(W->Now - It->second);
			SentAt.erase(It);
		}
	}
}
