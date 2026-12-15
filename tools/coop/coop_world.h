// Pansélinos - tests du lot E0-10 : un hôte et ses joueurs, avec les vrais
// cœurs (E0-1, E0-3, E0-4) et un réseau simulé (latence, gigue, pertes
// rattrapées par renvoi, comme le canal fiable et ordonné d'Unreal).
//
// Tout est déterministe : horloge entière, générateur pseudo-aléatoire à
// graine, ordre fixe des joueurs, positions calculées en flottant strict.
#pragma once

#include "Coop/PanCoopClient.h"
#include "Coop/PanCoopHost.h"

#include "CleaningTools/PanPlayerTools.h"
#include "CleaningTools/PanToolBalance.h"
#include "Cleanliness/PanCleanliness.h"
#include "Depot/PanDepot.h"
#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanEconomyCatalog.h"

#include "coop_scenario.h"

#include <algorithm>
#include <cstdio>
#include <deque>
#include <fstream>
#include <functional>
#include <map>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace CoopWorld
{
	using namespace Pan::Contracts;
	using namespace Pan::Coop;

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

	/** xorshift64* : pseudo-aléatoire reproductible. */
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

	/** Lien réseau fiable et ordonné : chaque paquet arrive après la latence,
	 *  la gigue, et un renvoi s'il est « perdu » ; jamais avant le précédent. */
	struct NetParams
	{
		GameTimeMs OneWayMs = 75;
		GameTimeMs JitterMs = 10;
		uint32_t LossPermil = 0;  // pertes en millièmes : le paquet repart après un aller-retour
	};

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

		void Send(std::vector<uint8_t>&& Data, GameTimeMs Now, const NetParams& Net, Rng& R)
		{
			GameTimeMs Delay = Net.OneWayMs + GameTimeMs(R.Below(uint32_t(Net.JitterMs + 1)));
			while (Net.LossPermil && R.Below(1000) < Net.LossPermil) Delay += 2 * Net.OneWayMs + 20;
			Packet P;
			P.At = std::max(Now + Delay, Last);
			Last = P.At;
			Bytes += Data.size();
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

	/** Données communes (Data/Balance/ere0.json). */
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

	/** Ce qu'un joueur fait pendant une trame. */
	struct Intent
	{
		bool bClean = false;
		double FacingEast = 1.0;
		double FacingNorth = 0.0;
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

	struct World;

	/** Un joueur distant : ses cœurs, sa session, ses liens. */
	struct Client : public IClientListener
	{
		World* W = nullptr;
		uint64_t Key = 0;
		Pan::Cleanliness::CleanlinessAuthority Mask;
		Pan::Economy::EconomyAuthority Mirror;
		GameEventBus Bus;
		std::unique_ptr<ClientSession> Session;
		std::unique_ptr<Pan::CleaningTools::PlayerTools> Tools;
		ConnectionId Conn = kNoConnection;
		Link Up, Down;
		Vec3d Feet;
		Intent Do;
		bool bConnected = false;
		std::vector<CleanStroke> Scratch;
		std::vector<GameEvent> Events;
		std::vector<TxRecord> TxResults;
		std::vector<UnloadResultMsg> Unloads;
		RefuseReason Refusal = RefuseReason::None;
		uint64_t StrokeRefusals = 0;
		uint64_t OutOfReach = 0;
		uint64_t StrokesAccepted = 0;
		const Balance* Bal = nullptr;
		std::deque<std::pair<GameTimeMs, Vec3d>> FeetHistory;

		void RecordFeet(GameTimeMs Now)
		{
			FeetHistory.emplace_back(Now, Feet);
			while (FeetHistory.size() > 64) FeetHistory.pop_front();
		}

		/** Position que l'hôte voit : celle d'il y a DelayMs (pion répliqué). */
		Vec3d DelayedFeet(GameTimeMs Now, GameTimeMs DelayMs) const
		{
			Vec3d Out = FeetHistory.empty() ? Feet : FeetHistory.front().second;
			for (const auto& S : FeetHistory)
			{
				if (S.first + DelayMs <= Now) Out = S.second;
			}
			return Out;
		}

		struct EventLog : IGameEventSink
		{
			Client* C = nullptr;
			void OnGameEvent(const GameEvent& E) override { C->Events.push_back(E); }
		} Log;

		Client(World* InW, uint64_t InKey, const Balance& B);

		void OnWelcome(PlayerId Player) override;
		void OnRefused(RefuseReason Reason) override { Refusal = Reason; }
		void OnStrokeResult(const CleanResult& Result, MassG ReserveG) override;
		void OnReady() override;
		void OnReserve(MassG ReserveG) override
		{
			if (Tools) Tools->SetReserveFromHost(ReserveG);
		}
		void OnStrokeReplayed(const ReplicatedStroke& Stroke, const CleanResult& Local) override;
		void OnLedgerRecord(const TxRecord& Record) override;
		void OnTxResult(const TxRecord& Record) override { TxResults.push_back(Record); }
		void OnUnloadResult(const UnloadResultMsg& Result) override { Unloads.push_back(Result); }
		/** Couverture de la carte reçue (sim_carte_coop) ; sans effet si vide. */
		std::function<void(const std::vector<uint8_t>&)> OnMap;
		void OnMapCoverage(const std::vector<uint8_t>& Payload) override
		{
			if (OnMap) OnMap(Payload);
		}
	};

	struct World
	{
		const Balance& B;
		NetParams Net;
		Rng R;
		GameTimeMs Now = 0;
		static constexpr uint32_t kDtMs = 32;

		// Hôte
		Pan::Cleanliness::CleanlinessAuthority HostMask;
		Pan::CleaningTools::ToolHost HostTools;
		Pan::Economy::EconomyAuthority Economy;
		std::unique_ptr<Pan::Depot::Depot> Depot;
		GameEventBus HostBus;
		std::unique_ptr<HostSession> Host;
		std::vector<GameEvent> HostEvents;
		struct HostLog : IGameEventSink
		{
			World* Wd = nullptr;
			void OnGameEvent(const GameEvent& E) override { Wd->HostEvents.push_back(E); }
		} HostLogSink;

		// Joueur de l'hôte (facultatif)
		PlayerId LocalId = kNoPlayer;
		std::unique_ptr<Pan::CleaningTools::PlayerTools> LocalTools;
		Vec3d LocalFeet;
		Intent LocalDo;
		uint32_t LocalStrokeOffset = 0;

		std::vector<std::unique_ptr<Client>> Clients;

		/** État complet de la carte pour un joueur qui arrive (sim_carte_coop) ; sans effet si vide. */
		std::function<bool(std::vector<uint8_t>&)> MapExport;

		// Mesures
		std::map<uint64_t, GameTimeMs> SentAt;  // (joueur << 32 | séquence sur le réseau) -> instant d'envoi
		Latency Visible;                        // passage d'un autre joueur rejoué chez soi
		Latency Confirm;                        // résultat de son propre passage revenu de l'hôte
		bool bMeasure = false;

		static Pan::Cleanliness::CleanlinessConfig MaskConfig(bool bAuthority, const Pan::CleaningTools::ToolBalance& Tools)
		{
			Pan::Cleanliness::CleanlinessConfig C;
			C.bAuthority = bAuthority;
			// Couche entamée (brosse à dents : 1 quart par passage, décision du 6 décembre 2026),
			// la même sur toutes les machines.
			for (int T = 0; T < Pan::CleaningTools::kNumEra0Tools; ++T) C.QuartersPerPass[T + 1] = static_cast<uint8_t>(Tools.QuartersPerPass[T]);
			return C;
		}

		static Pan::Economy::EconomyOptions EcoOptions(bool bAuthority)
		{
			Pan::Economy::EconomyOptions O;
			O.bIsAuthority = bAuthority;
			return O;
		}

		World(const Balance& InB, const NetParams& InNet, uint64_t Seed, const HostConfig& Config = HostConfig())
			: B(InB), Net(InNet), R(Seed), HostMask(MaskConfig(true, InB.Tools)), HostTools(InB.Tools), Economy(InB.Catalog, EcoOptions(true))
		{
			HostMask.SetDustDensity(B.Tools.DustDensityGPerM2);
			HostTools.SyncEconomy(&Economy);
			Pan::Depot::DepotConfig D;
			D.Depot = KeyToId("depot_test");
			D.Position = CoopScenario::Ground(0.0, -20.0);
			D.PricePerKg = B.Tools.RawDustPricePerKg;
			Depot = std::make_unique<Pan::Depot::Depot>(D);
			HostCores Cores;
			Cores.Mask = &HostMask;
			Cores.Tools = &HostTools;
			Cores.Economy = &Economy;
			Cores.Depots.push_back(Depot.get());
			Cores.Events = &HostBus;
			Cores.ExportMapCoverage = [this](std::vector<uint8_t>& Out) { return MapExport && MapExport(Out); };
			Host = std::make_unique<HostSession>(Cores, Config);
			HostLogSink.Wd = this;
			HostBus.Subscribe(&HostLogSink);
			HostBus.Subscribe(&Host->EventRelay());
		}

		void AddLocalPlayer(uint64_t Key, const Vec3d& Feet)
		{
			LocalId = Host->AddLocalPlayer(Key, Now);
			LocalStrokeOffset = Host->NextStrokeSeq(LocalId) - 1;
			LocalTools = std::make_unique<Pan::CleaningTools::PlayerTools>(LocalId, B.Tools);
			LocalTools->SyncEconomy(&Economy, Now, nullptr);
			LocalFeet = Feet;
		}

		Client& AddClient(uint64_t Key, const Vec3d& Feet)
		{
			Clients.push_back(std::make_unique<Client>(this, Key, B));
			Client& C = *Clients.back();
			C.Feet = Feet;
			C.Conn = Host->OpenConnection();
			C.bConnected = true;
			C.Session->Start(Key);
			return C;
		}

		void Disconnect(Client& C)
		{
			C.Session->Leave();
			std::vector<uint8_t> Packet;
			while (C.Session->TakePacket(Packet)) Host->Receive(C.Conn, Packet.data(), Packet.size(), Now);
			Host->CloseConnection(C.Conn, Now);
			C.bConnected = false;
		}

		void StepClient(Client& C)
		{
			if (!C.bConnected) return;
			C.Down.Deliver(Now, [&](const std::vector<uint8_t>& P) { C.Session->Receive(P.data(), P.size(), Now); });
			C.Mask.UpdateResidency(std::vector<Vec3d>{ C.Feet });
			C.Session->Tick(Now);
			if (C.Tools && C.Session->IsReady())
			{
				Pan::CleaningTools::ToolHeadInput In;
				In.bAction = C.Do.bClean;
				In.Feet = C.Feet;
				In.Facing = CoopScenario::Heading(C.Feet, C.Do.FacingEast, C.Do.FacingNorth);
				C.Scratch.clear();
				C.Tools->Tick(In, kDtMs, Now, &C.Bus, C.Scratch);
				for (const CleanStroke& S : C.Scratch)
				{
					if (C.Session->SendStroke(S))
					{
						SentAt[(uint64_t(C.Session->Player()) << 32) | (S.Id.Seq + C.Session->StrokeSeqOffset())] = Now;
					}
				}
			}
			std::vector<uint8_t> Packet;
			while (C.Session->TakePacket(Packet)) C.Up.Send(std::move(Packet), Now, Net, R);
		}

		void StepHost()
		{
			for (auto& Ptr : Clients)
			{
				Client& C = *Ptr;
				if (!C.bConnected) continue;
				C.Up.Deliver(Now, [&](const std::vector<uint8_t>& P) { Host->Receive(C.Conn, P.data(), P.size(), Now); });
			}
			// Positions des pions (déplacement décidé par le client), vues avec la latence montante.
			std::vector<Vec3d> Focus;
			if (LocalId != kNoPlayer)
			{
				Host->SetPlayerPosition(LocalId, LocalFeet, Now);
				Focus.push_back(LocalFeet);
				if (LocalTools)
				{
					Pan::CleaningTools::ToolHeadInput In;
					In.bAction = LocalDo.bClean;
					In.Feet = LocalFeet;
					In.Facing = CoopScenario::Heading(LocalFeet, LocalDo.FacingEast, LocalDo.FacingNorth);
					std::vector<CleanStroke> Strokes;
					LocalTools->Tick(In, kDtMs, Now, nullptr, Strokes);
					for (CleanStroke S : Strokes)
					{
						S.Id.Seq += LocalStrokeOffset;
						SentAt[(uint64_t(LocalId) << 32) | S.Id.Seq] = Now;
						CleanResult Res = Host->SubmitLocalStroke(S, Now);
						Res.Stroke.Seq -= LocalStrokeOffset;
						LocalTools->OnStrokeResult(Res, Now, nullptr);
					}
				}
			}
			for (auto& Ptr : Clients)
			{
				Client& C = *Ptr;
				if (!C.bConnected || C.Session->Player() == kNoPlayer) continue;
				Host->SetPlayerPosition(C.Session->Player(), C.DelayedFeet(Now, Net.OneWayMs), Now);
				Focus.push_back(C.Feet);
			}
			HostMask.UpdateResidency(Focus);
			Host->Tick(Now);
			for (auto& Ptr : Clients)
			{
				Client& C = *Ptr;
				if (!C.bConnected) continue;
				std::vector<uint8_t> Packet;
				while (Host->TakePacket(C.Conn, Packet)) C.Down.Send(std::move(Packet), Now, Net, R);
			}
		}

		void Step()
		{
			for (auto& C : Clients) C->RecordFeet(Now);
			for (auto& C : Clients) StepClient(*C);
			StepHost();
			Now += kDtMs;
		}

		void RunUntil(GameTimeMs T)
		{
			while (Now < T) Step();
		}

		/** Tuiles tenues par ce joueur dont le contenu diffère de l'hôte. */
		size_t TileMismatches(const Client& C, size_t* OutCompared = nullptr) const
		{
			std::vector<MaskTileId> Tiles;
			C.Mask.TilesNear(Vec3d{ kMoonRadiusM, 0.0, 0.0 }, 1.0e7, Tiles);
			size_t Bad = 0, Compared = 0;
			for (const MaskTileId T : Tiles)
			{
				if (!C.Session->HoldsTile(T) || !HostMask.IsTileLoaded(T)) continue;
				++Compared;
				if (C.Mask.TileHash(T) != HostMask.TileHash(T)) ++Bad;
			}
			if (OutCompared) *OutCompared = Compared;
			return Bad;
		}
	};

	inline Client::Client(World* InW, uint64_t InKey, const Balance& B)
		: W(InW), Key(InKey), Mask(World::MaskConfig(false, B.Tools)), Mirror(B.Catalog, World::EcoOptions(false)), Bal(&B)
	{
		Mask.SetDustDensity(B.Tools.DustDensityGPerM2);
		Log.C = this;
		Bus.Subscribe(&Log);
		ClientCores Cores;
		Cores.Mask = &Mask;
		Cores.Economy = &Mirror;
		Cores.Events = &Bus;
		Session = std::make_unique<ClientSession>(Cores, this);
	}

	inline void Client::OnWelcome(PlayerId Player)
	{
		Tools = std::make_unique<Pan::CleaningTools::PlayerTools>(Player, Bal->Tools);
	}

	inline void Client::OnReady()
	{
		if (Tools) Tools->SyncEconomy(&Mirror, W->Now, &Bus);
	}

	inline void Client::OnStrokeResult(const CleanResult& Result, MassG ReserveG)
	{
		if (!Result.IsAccepted()) ++StrokeRefusals;
		else ++StrokesAccepted;
		if (W->bMeasure)
		{
			const auto It = W->SentAt.find((uint64_t(Session->Player()) << 32) | (Result.Stroke.Seq + Session->StrokeSeqOffset()));
			if (It != W->SentAt.end()) W->Confirm.Samples.push_back(W->Now - It->second);
		}
		if (Result.Refusal == CleanRefusal::OutOfReach) ++OutOfReach;
		if (Tools)
		{
			Tools->OnStrokeResult(Result, W->Now, &Bus);
			Tools->SetReserveFromHost(ReserveG);
		}
	}

	inline void Client::OnStrokeReplayed(const ReplicatedStroke& Stroke, const CleanResult& Local)
	{
		if (!W->bMeasure || Stroke.Stroke.Id.Player == Session->Player() || !Local.IsAccepted()) return;
		const auto It = W->SentAt.find((uint64_t(Stroke.Stroke.Id.Player) << 32) | Stroke.Stroke.Id.Seq);
		if (It != W->SentAt.end()) W->Visible.Samples.push_back(W->Now - It->second);
	}

	inline void Client::OnLedgerRecord(const TxRecord& Record)
	{
		(void)Record;
		if (Tools) Tools->SyncEconomy(&Mirror, W->Now, &Bus);
	}
}
