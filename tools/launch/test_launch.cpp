// Pansélinos - test autonome du lot E0-16 (fusée et silo du hub de l'ère 0)
//
// Vérifie, hors moteur :
// - les réglages Data/Launch/ere0.json se lisent et respectent leurs règles ;
// - la Matrice (E0-4) accepte des nœuds qui débloquent les fusées ;
// - vider au dépôt en mode silo ne vend rien : on est payé à l'arrivée de la
//   fusée sur Terre, exactement prix × masse livrée ;
// - cycle du pas de tir : préparation, remplissage à vue, compte à rebours,
//   décollage, vol, livraison ; débit maximal du plan (charge / 15 s) ;
// - joueur seul à la brosse : payé environ 5 minutes après son arrivée ;
// - équipe de 4 : une fusée part toutes les 30 s environ ; silo engorgé avec
//   une fusée trop petite, puis rattrapé après l'achat de la suivante ;
// - vente idempotente après une reprise de sauvegarde, refus sans perte ;
// - deux pas de tir sur un même silo ; masse conservée ;
// - même empreinte d'une partie simulée à chaque exécution (et entre
//   compilateurs, comparée par la CI : « EMPREINTE launch=... »).
#include "Depot/PanDepot.h"
#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanEconomyCatalog.h"
#include "Launch/PanLaunchBalance.h"
#include "Launch/PanLaunchPad.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::Launch;
using Pan::Depot::Depot;
using Pan::Depot::DepotConfig;
using Pan::Depot::UnloadRequest;
using Pan::Depot::UnloadResult;
using Pan::CleaningTools::Reserve;
using Pan::Economy::EconomyAuthority;
using Pan::Economy::EconomyCatalog;
using Pan::Economy::EconomyOptions;

namespace
{
	int Failures = 0;
	int Checks = 0;

	void Check(bool bOk, const char* What, const std::string& Detail = std::string())
	{
		++Checks;
		if (!bOk)
		{
			++Failures;
			std::printf("ÉCHEC : %s %s\n", What, Detail.c_str());
		}
	}

	std::string ReadFile(const char* Path)
	{
		std::ifstream In(Path, std::ios::binary);
		if (!In) return std::string();
		std::stringstream Ss;
		Ss << In.rdbuf();
		return Ss.str();
	}

	std::string ReplaceOnce(std::string Text, const std::string& From, const std::string& To)
	{
		const size_t At = Text.find(From);
		if (At != std::string::npos) Text.replace(At, From.size(), To);
		return Text;
	}

	struct EventLog final : IGameEventSink
	{
		std::vector<GameEvent> Events;
		void OnGameEvent(const GameEvent& E) override { Events.push_back(E); }
		int Count(GameEventType T) const
		{
			int N = 0;
			for (const GameEvent& E : Events) N += E.Type == T ? 1 : 0;
			return N;
		}
		const GameEvent* First(GameEventType T) const
		{
			for (const GameEvent& E : Events)
			{
				if (E.Type == T) return &E;
			}
			return nullptr;
		}
	};

	/** Nœuds de la Matrice qui débloquent les fusées (Proposition, coûts d'exemple :
	 *  E0-17 les fixe dans Data/Balance/). */
	const char* kRocketNodes =
		"\"matrix\": [\n"
		"    { \"key\": \"fusee_navette_cargo\", \"cost\": { \"credits\": 10 }, \"requires\": [\"balayette\"], \"effects\": [ { \"kind\": \"unlock_machine\", \"machine\": \"fusee_navette_cargo\" } ] },\n"
		"    { \"key\": \"fusee_cargo\", \"cost\": { \"credits\": 20 }, \"requires\": [\"fusee_navette_cargo\"], \"effects\": [ { \"kind\": \"unlock_machine\", \"machine\": \"fusee_cargo\" } ] },\n"
		"    { \"key\": \"fusee_gros_porteur\", \"cost\": { \"credits\": 30 }, \"requires\": [\"fusee_cargo\"], \"effects\": [ { \"kind\": \"unlock_machine\", \"machine\": \"fusee_gros_porteur\" } ] },\n";

	bool LoadCatalog(EconomyCatalog& Out, bool bWithRockets)
	{
		std::string Text = ReadFile(PAN_BALANCE_DATA);
		if (Text.empty()) return false;
		if (bWithRockets) Text = ReplaceOnce(Text, "\"matrix\": [\n", kRocketNodes);
		std::vector<std::string> Errors;
		const bool bOk = Pan::Economy::LoadCatalogFromJson(Text, Out, Errors);
		for (const std::string& E : Errors) std::printf("  catalogue : %s\n", E.c_str());
		return bOk;
	}

	LaunchBalance LoadLaunch()
	{
		LaunchBalance B;
		std::string Error;
		const bool bOk = ParseLaunchBalance(ReadFile(PAN_LAUNCH_DATA), B, Error);
		Check(bOk, "Data/Launch/ere0.json se lit", Error);
		return B;
	}

	DepotConfig SiloConfig(const EconomyCatalog& Cat)
	{
		DepotConfig Dc;
		Dc.Depot = KeyToId("depot_tranquillite");
		Dc.Position = Vec3d{ kMoonRadiusM, 0.0, 0.0 };
		Dc.InteractRadiusM = 4.0;
		Dc.PricePerKg = Cat.Products.empty() ? 100 : Cat.Products[0].PriceCreditsPerKg;
		Dc.bSellOnUnload = false;
		return Dc;
	}

	PadConfig Pad(uint32_t Channel)
	{
		PadConfig P;
		P.Pad = KeyToId(Channel == 0 ? "pas_de_tir_tranquillite" : "pas_de_tir_tranquillite_2");
		P.Channel = Channel;
		P.Position = Vec3d{ kMoonRadiusM, 12.0, 0.0 };
		return P;
	}

	Amount Credits(const IEconomyAuthority& E) { return E.GetWallet().Balances[Currency::Credits]; }

	// ------------------------------------------------------------------------

	void TestBalance()
	{
		const LaunchBalance B = LoadLaunch();
		Check(B.Rockets.size() == 4, "4 fusées");
		if (B.Rockets.size() != 4) return;
		Check(B.Rockets[0].Key == "fusee_colis" && B.Rockets[0].Machine == MachineId::None && B.Rockets[0].PayloadG == 25, "Colis 25 g, sans nœud");
		Check(B.Rockets[1].Machine == MachineId::RocketShuttle && B.Rockets[1].PayloadG == 500, "Navette-cargo 500 g");
		Check(B.Rockets[2].Machine == MachineId::RocketCargo && B.Rockets[2].PayloadG == 4000, "Cargo 4 kg");
		Check(B.Rockets[3].Machine == MachineId::RocketHeavy && B.Rockets[3].PayloadG == 10000, "Gros-porteur 10 kg");
		Check(B.MinCycleMs() == 15000 && B.FlightMs == 90000, "cycle de 15 s, vol de 90 s (plan du hub)");
		// Débits maximaux du plan : 1,7 / 33 / 270 / 670 g/s.
		Check(B.MaxThroughputGPerHour(B.Rockets[0]) == 6000, "Colis : 1,7 g/s");
		Check(B.MaxThroughputGPerHour(B.Rockets[1]) == 120000, "Navette-cargo : 33 g/s");
		Check(B.MaxThroughputGPerHour(B.Rockets[2]) == 960000, "Cargo : 270 g/s");
		Check(B.MaxThroughputGPerHour(B.Rockets[3]) == 2400000, "Gros-porteur : 670 g/s");

		const std::string Good = ReadFile(PAN_LAUNCH_DATA);
		struct Bad { const char* From; const char* To; const char* Why; };
		const Bad Cases[] = {
			{ "\"product_id\": 1", "\"product_id\": 1, \"inconnu\": 2", "champ inconnu refusé" },
			{ "\"contracts_version\": 1", "\"contracts_version\": 7", "version des contrats vérifiée" },
			{ "{ \"key\": \"fusee_colis\", \"payload_g\": 25 }", "{ \"key\": \"fusee_colis\", \"machine\": \"fusee_cargo\", \"payload_g\": 25 }", "première fusée sans nœud" },
			{ "\"payload_g\": 4000", "\"payload_g\": 400", "charges croissantes" },
			{ "\"machine\": \"fusee_cargo\"", "\"machine\": \"autolaveuse\"", "seules les machines de fusée" },
			{ "\"machine\": \"fusee_cargo\"", "\"machine\": \"fusee_navette_cargo\"", "une machine par fusée" },
			{ "\"flight_ms\": 90000", "\"flight_ms\": 0", "vol de durée nulle refusé" },
			{ "\"payload_g\": 25", "\"payload_g\": 2.5", "charge entière" },
		};
		for (const Bad& C : Cases)
		{
			LaunchBalance Tmp;
			std::string Error;
			const std::string Text = ReplaceOnce(Good, C.From, C.To);
			Check(Text != Good, C.Why, "(motif introuvable)");
			Check(!ParseLaunchBalance(Text, Tmp, Error) && !Error.empty(), C.Why, Error);
		}
	}

	void TestCatalogAcceptsRockets()
	{
		EconomyCatalog Cat;
		Check(LoadCatalog(Cat, true), "la Matrice accepte les nœuds « unlock_machine » des fusées (E0-4, contrats v1.1)");
		EconomyAuthority Eco(Cat);
		Check(!Eco.IsMachineUnlocked(MachineId::RocketShuttle), "Navette-cargo verrouillée au départ");
		int Rockets = 0;
		std::vector<MatrixNodeView> Nodes;
		Eco.GetMatrix(Nodes);
		for (const MatrixNodeView& N : Nodes)
		{
			for (const MatrixEffect& E : N.Effects) Rockets += IsRocketMachine(E.Machine) ? 1 : 0;
		}
		Check(Rockets == 3, "3 nœuds de fusée dans la Matrice");
	}

	void TestSiloDepot()
	{
		EconomyCatalog Cat;
		if (!LoadCatalog(Cat, false)) { Check(false, "catalogue"); return; }
		EconomyAuthority Eco(Cat);
		EventLog Log;
		Depot Silo(SiloConfig(Cat));
		Reserve R;
		R.SetCapacity(500);
		R.Add(333);
		const UnloadResult U = Silo.Unload(UnloadRequest{ CommandId{ 4, 1 }, Silo.Config().Depot, 1000 }, Silo.Config().Position, R, Eco, &Log);
		Check(U.IsAccepted() && U.DepositedG == 333 && !U.bHasSale && U.SoldG == 0 && U.ExpectedCredits == 0, "mode silo : vider ne vend rien");
		Check(Silo.StockG() == 333 && R.AmountG() == 0 && Credits(Eco) == 0, "toute la réserve attend au silo, pas un Crédit");
		Check(Log.Count(GameEventType::DepotUnloaded) == 1 && Log.Count(GameEventType::SaleCompleted) == 0, "« depot_vide » sans « vente »");
		Check(Silo.TakeStock(100) == 100 && Silo.TakeStock(1000) == 233 && Silo.StockG() == 0 && Silo.TotalTakenG() == 333, "la fusée puise au silo");
		Silo.ReturnStock(50);
		Check(Silo.StockG() == 50 && Silo.TotalTakenG() == 283, "une charge refusée revient au silo");
	}

	void TestCycle()
	{
		EconomyCatalog Cat;
		if (!LoadCatalog(Cat, true)) { Check(false, "catalogue"); return; }
		EconomyAuthority Eco(Cat);
		EventLog Log;
		Eco.SetEventSink(&Log);
		const LaunchBalance B = LoadLaunch();
		Depot Silo(SiloConfig(Cat));
		LaunchPad P(Pad(0), B);

		P.Tick(0, Silo, Eco, &Log);
		PadView V = P.View(0, Silo);
		Check(V.Phase == PadPhase::Loading && V.Rocket == KeyToId("fusee_colis") && V.PayloadG == 25 && V.LoadedG == 0, "au départ : un Colis vide, prêt à remplir");

		Reserve R;
		R.SetCapacity(40);
		R.Add(40);
		Silo.Unload(UnloadRequest{ CommandId{ 1, 1 }, Silo.Config().Depot, 1000 }, Silo.Config().Position, R, Eco, &Log);
		GameTimeMs Now = 1000;
		P.Tick(Now, Silo, Eco, &Log);  // horloge de remplissage : 1 s depuis le départ
		V = P.View(Now, Silo);
		Check(V.LoadedG > 0 && V.LoadedG < 25, "la jauge monte à vue (pas d'un coup)", std::to_string(V.LoadedG));
		GameTimeMs FullAt = -1, LaunchAt = -1;
		for (; Now <= 200000; Now += 100)
		{
			P.Tick(Now, Silo, Eco, &Log);
			if (FullAt < 0 && Log.Count(GameEventType::RocketFull) > 0) FullAt = Log.First(GameEventType::RocketFull)->TimeMs;
			if (LaunchAt < 0 && Log.Count(GameEventType::RocketLaunched) > 0)
			{
				LaunchAt = Log.First(GameEventType::RocketLaunched)->TimeMs;
				Check(Credits(Eco) == 0, "pas payé au décollage");
				V = P.View(Now, Silo);
				Check(V.Phase == PadPhase::Preparing && V.InFlight.size() == 1 && V.InFlight[0].PayloadG == 25, "décollé : le pas de tir prépare la suivante");
			}
			if (Log.Count(GameEventType::RocketDelivered) > 0) break;
		}
		Check(FullAt >= 3000 && FullAt <= 3100, "remplissage en 3 s au moins", std::to_string(FullAt));
		Check(LaunchAt == FullAt + 3000, "compte à rebours de 3 s");
		const GameEvent* D = Log.First(GameEventType::RocketDelivered);
		Check(D && D->TimeMs == LaunchAt + 90000, "livrée 90 s après le décollage");
		// 25 g à 100 CA/kg = 2,5 CA : 2 Crédits, le demi-Crédit reste à la Vérité.
		Check(D && D->Value == 2 && D->Ref == 25 && Credits(Eco) == 2, "payé à l'arrivée : prix × masse", D ? std::to_string(D->Value) : "");
		Check(D && D->Player == kNoPlayer && D->bHasWhere, "événement d'équipe, au pas de tir");
		const GameEvent* Sale = Log.First(GameEventType::SaleCompleted);
		Check(Sale && Sale->Player == MachineChannel(0) && IsMachineChannel(Sale->Player), "la vente passe par le canal du pas de tir");
		Check(Silo.StockG() + P.View(Now, Silo).LoadedG == 15, "les 15 g restants attendent la fusée suivante");

		// Deuxième Colis : 15 g ne suffisent pas, la fusée attend sans partir.
		for (Now += 100; Now <= 400000; Now += 1000) P.Tick(Now, Silo, Eco, &Log);
		Check(Log.Count(GameEventType::RocketLaunched) == 1 && P.View(Now, Silo).LoadedG == 15, "une fusée ne part que pleine");
	}

	/** Joue une équipe qui nettoie à Rate g/s chacun et vide sa réserve dès qu'elle est pleine. */
	struct Team
	{
		std::vector<Reserve> Reserves;
		int64_t RateMgPerS = 0;  // milligrammes par seconde, par joueur
		std::vector<int64_t> CarryMg;
		uint32_t Seq = 0;
		MassG Collected = 0;

		Team(int Players, MassG Capacity, int64_t InRateMgPerS) : Reserves(size_t(Players)), RateMgPerS(InRateMgPerS), CarryMg(size_t(Players), 0)
		{
			// Joueurs décalés : chacun commence avec une part différente de sa réserve.
			for (size_t I = 0; I < Reserves.size(); ++I)
			{
				Reserves[I].SetCapacity(Capacity);
				Collected += Reserves[I].Add(Capacity * MassG(I) / MassG(Players));
			}
		}

		void Step(GameTimeMs Now, GameTimeMs DtMs, Depot& Silo, IEconomyAuthority& Eco, IGameEventSink* Events)
		{
			for (size_t I = 0; I < Reserves.size(); ++I)
			{
				CarryMg[I] += RateMgPerS * DtMs / 1000;
				const MassG G = CarryMg[I] / 1000;
				CarryMg[I] %= 1000;
				Collected += Reserves[I].Add(G);
				if (Reserves[I].IsFull())
				{
					const PlayerId Who = PlayerId(I + 1);
					Silo.Unload(UnloadRequest{ CommandId{ Who, ++Seq }, Silo.Config().Depot, Now }, Silo.Config().Position, Reserves[I], Eco, Events);
				}
			}
		}
	};

	void TestSolo()
	{
		// Joueur seul, brosse à dents (0,2 g/s, réserve 40 g, main avant la PR 22).
		EconomyCatalog Cat;
		if (!LoadCatalog(Cat, true)) { Check(false, "catalogue"); return; }
		EconomyAuthority Eco(Cat);
		EventLog Log;
		Depot Silo(SiloConfig(Cat));
		LaunchPad P(Pad(0), LoadLaunch());
		Team Solo(1, 40, 200);
		GameTimeMs Paid = -1;
		for (GameTimeMs Now = 0; Now <= 900000 && Paid < 0; Now += 100)
		{
			Solo.Step(Now, 100, Silo, Eco, &Log);
			P.Tick(Now, Silo, Eco, &Log);
			if (Credits(Eco) > 0) Paid = Now;
		}
		Check(Paid >= 270000 && Paid <= 330000, "joueur seul : payé environ 5 min après son arrivée (réponse n° 4 du plan)", std::to_string(Paid / 1000) + " s");
		std::printf("  joueur seul à la brosse : premiers Crédits à %lld s\n", static_cast<long long>(Paid / 1000));
	}

	void TestTeamAndBacklog()
	{
		EconomyCatalog Cat;
		if (!LoadCatalog(Cat, true)) { Check(false, "catalogue"); return; }
		EconomyAuthority Eco(Cat);
		EventLog Log;
		Eco.SetEventSink(&Log);
		const LaunchBalance B = LoadLaunch();
		Depot Silo(SiloConfig(Cat));
		LaunchPad P(Pad(0), B);
		// 4 joueurs à la balayette (5 g/s chacun, réserve 500 g), encore avec le Colis.
		Team Four(4, 500, 5000);
		GameTimeMs Now = 0;
		for (; Now <= 600000; Now += 100)
		{
			Four.Step(Now, 100, Silo, Eco, &Log);
			P.Tick(Now, Silo, Eco, &Log);
		}
		Check(Log.Count(GameEventType::SiloBacklog) == 1, "le Colis ne suit pas 4 balayettes : « silo_engorge », une seule fois");
		const int ColisLaunches = Log.Count(GameEventType::RocketLaunched);
		// Premier vidage à 25 s (réserve décalée), puis une fusée toutes les 15 s : ~38.
		Check(ColisLaunches >= 36 && ColisLaunches <= 39, "le pas de tir tourne à son débit maximal (une fusée toutes les 15 s)", std::to_string(ColisLaunches));

		// L'équipe achète la balayette puis la Navette-cargo dans la Matrice.
		uint32_t Tx = 1000;
		TxRequest Buy;
		Buy.Kind = TxKind::Purchase;
		Buy.Quantity = 1;
		Buy.TimeMs = Now;
		Buy.Id = CommandId{ 1, ++Tx };
		Buy.Target = KeyToId("balayette");
		Eco.Submit(Buy);
		Buy.Id = CommandId{ 1, ++Tx };
		Buy.Target = KeyToId("fusee_navette_cargo");
		const TxRecord Bought = Eco.Submit(Buy);
		Check(Bought.IsAccepted() && Eco.IsMachineUnlocked(MachineId::RocketShuttle), "Navette-cargo achetée", std::to_string(int(Bought.Status)));
		const uint32_t RocketAtPurchase = P.View(Now, Silo).Rocket;
		Check(RocketAtPurchase == KeyToId("fusee_colis"), "la fusée en cours reste un Colis");

		const size_t EventsBefore = Log.Events.size();
		GameTimeMs FirstShuttle = -1, PrevLaunch = -1, MaxGap = 0, SumGap = 0;
		int Gaps = 0;
		GameTimeMs CaughtUpAt = -1;
		for (const GameTimeMs End = Now + 1800000; Now <= End; Now += 100)
		{
			Four.Step(Now, 100, Silo, Eco, &Log);
			P.Tick(Now, Silo, Eco, &Log);
			if (CaughtUpAt < 0 && Silo.StockG() < 500 && P.View(Now, Silo).Rocket == KeyToId("fusee_navette_cargo")) CaughtUpAt = Now;
		}
		for (size_t I = EventsBefore; I < Log.Events.size(); ++I)
		{
			const GameEvent& E = Log.Events[I];
			if (E.Type != GameEventType::RocketLaunched || E.Ref != KeyToId("fusee_navette_cargo")) continue;
			if (FirstShuttle < 0) FirstShuttle = E.TimeMs;
			// Écarts mesurés une fois le silo rattrapé.
			if (PrevLaunch >= 0 && CaughtUpAt >= 0 && PrevLaunch > CaughtUpAt)
			{
				const GameTimeMs Gap = E.TimeMs - PrevLaunch;
				MaxGap = Gap > MaxGap ? Gap : MaxGap;
				SumGap += Gap;
				++Gaps;
			}
			PrevLaunch = E.TimeMs;
		}
		Check(FirstShuttle > 0, "la Navette-cargo part après le Colis en cours");
		Check(CaughtUpAt > 0 && Gaps >= 20, "le silo engorgé est rattrapé", std::to_string(CaughtUpAt));
		const GameTimeMs MeanGap = Gaps > 0 ? SumGap / Gaps : 0;
		// 4 × 5 g/s = 20 g/s ; 500 g toutes les 25 s : « une fusée toutes les 30 s environ » (plan).
		Check(MeanGap >= 23000 && MeanGap <= 30000, "à 4, une Navette-cargo toutes les 25 à 30 s", std::to_string(MeanGap));
		std::printf("  4 balayettes + Navette-cargo : une fusée toutes les %.1f s en moyenne (écart max %.1f s)\n",
			double(MeanGap) / 1000.0, double(MaxGap) / 1000.0);

		// Conservation : tout ce qui a été ramassé est en réserve, au silo, à bord, en vol ou livré.
		MassG InReserves = 0;
		for (const Reserve& R : Four.Reserves) InReserves += R.AmountG();
		const PadView V = P.View(Now, Silo);
		MassG InFlight = 0;
		for (const Flight& F : V.InFlight) InFlight += F.PayloadG;
		Check(Four.Collected == InReserves + Silo.StockG() + V.LoadedG + InFlight + V.DeliveredG, "rien n'est perdu");
		// Achats : balayette 15 CA (Data/Balance/ere0.json) + Navette-cargo 10 CA (nœud d'exemple).
		Check(V.CreditsEarned == Credits(Eco) + 25, "les Crédits viennent des livraisons (moins les 2 achats)",
			std::to_string(V.CreditsEarned) + " / " + std::to_string(Credits(Eco)));
	}

	/** Économie qui refuse toutes les ventes, ou qui n'est pas l'autorité. */
	struct RefusingEconomy final : IEconomyAuthority
	{
		TxStatus Answer = TxStatus::UnknownTarget;
		int Calls = 0;
		TxRecord Submit(const TxRequest& Request) override
		{
			++Calls;
			TxRecord R;
			R.Request = Request;
			R.Status = Answer;
			return R;
		}
		WalletView GetWallet() const override { return WalletView(); }
		void GetMatrix(std::vector<MatrixNodeView>& Out) const override { Out.clear(); }
		ToolModifiers GetToolModifiers(ToolId) const override { return ToolModifiers(); }
		bool IsToolUnlocked(ToolId) const override { return true; }
		bool IsMachineUnlocked(MachineId) const override { return false; }
		uint64_t StateHash() const override { return 0; }
	};

	void FillAndFly(LaunchPad& P, Depot& Silo, IEconomyAuthority& Eco, EventLog& Log, GameTimeMs Until)
	{
		Reserve R;
		R.SetCapacity(25);
		R.Add(25);
		Silo.Unload(UnloadRequest{ CommandId{ 1, 1 }, Silo.Config().Depot, 0 }, Silo.Config().Position, R, Eco, &Log);
		for (GameTimeMs Now = 0; Now <= Until; Now += 100) P.Tick(Now, Silo, Eco, &Log);
	}

	void TestIdempotenceAndRefusal()
	{
		EconomyCatalog Cat;
		if (!LoadCatalog(Cat, true)) { Check(false, "catalogue"); return; }
		const LaunchBalance B = LoadLaunch();

		// Reprise : on sauve juste avant l'arrivée, la vente part, on reprend la sauvegarde.
		EconomyAuthority Eco(Cat);
		EventLog Log;
		Depot Silo(SiloConfig(Cat));
		LaunchPad P(Pad(0), B);
		FillAndFly(P, Silo, Eco, Log, 50000);
		Check(P.View(50000, Silo).InFlight.size() == 1, "en vol");
		const PadSnapshot Saved = P.Save();
		const uint64_t HashSaved = P.StateHash();
		P.Tick(200000, Silo, Eco, &Log);
		const Amount After = Credits(Eco);
		const uint64_t LedgerAfter = Eco.GetWallet().LedgerSize;
		Check(After == 2 && P.View(200000, Silo).FlightsPaid == 1, "livrée et payée");
		Check(P.Restore(Saved) && P.StateHash() == HashSaved, "reprise de la sauvegarde");
		P.Tick(200000, Silo, Eco, &Log);
		Check(Credits(Eco) == After && Eco.GetWallet().LedgerSize == LedgerAfter, "livraison rejouée : la Vérité renvoie la vente d'origine, rien n'est payé deux fois");
		Check(P.RecentDeliveries().size() == 1 && P.RecentDeliveries()[0].bPaid && P.RecentDeliveries()[0].Credits == 2, "le rejeu donne la même issue");
		Check(P.RecentDeliveries()[0].Sale.Request.Id == (CommandId{ MachineChannel(0), 1 }), "CommandId { canal du pas de tir, n° du vol }");

		PadSnapshot Broken = Saved;
		Broken.Rocket = KeyToId("fusee_inconnue");
		Check(!P.Restore(Broken), "sauvegarde incohérente refusée");

		// Refus de la Vérité : la charge revient au silo.
		RefusingEconomy No;
		EventLog Log2;
		Depot Silo2(SiloConfig(Cat));
		LaunchPad P2(Pad(0), B);
		FillAndFly(P2, Silo2, No, Log2, 100000);
		Check(Log2.Count(GameEventType::RocketLaunched) == 1 && Log2.Count(GameEventType::RocketDelivered) == 0, "refusée : pas de « fusee_livree »");
		Check(P2.View(100000, Silo2).InFlight.empty() && Silo2.StockG() + P2.View(100000, Silo2).LoadedG == 25, "refusée : les 25 g reviennent au silo");

		// Cette machine ne tient pas l'économie : la fusée reste en vol, on réessaie.
		RefusingEconomy Mirror;
		Mirror.Answer = TxStatus::NotAuthority;
		EventLog Log3;
		Depot Silo3(SiloConfig(Cat));
		LaunchPad P3(Pad(0), B);
		FillAndFly(P3, Silo3, Mirror, Log3, 100000);
		const int Calls = Mirror.Calls;
		P3.Tick(100100, Silo3, Mirror, &Log3);
		Check(P3.View(100100, Silo3).InFlight.size() == 1 && Mirror.Calls == Calls + 1, "sans autorité : en vol, réessayée au pas suivant");
	}

	void TestTwoPadsAndJump()
	{
		EconomyCatalog Cat;
		if (!LoadCatalog(Cat, true)) { Check(false, "catalogue"); return; }
		EconomyAuthority Eco(Cat);
		EventLog Log;
		Eco.SetEventSink(&Log);
		const LaunchBalance B = LoadLaunch();
		Depot Silo(SiloConfig(Cat));
		LaunchPad A(Pad(0), B), Bp(Pad(1), B);
		Team Four(4, 500, 5000);
		GameTimeMs Now = 0;
		for (; Now <= 300000; Now += 100)
		{
			Four.Step(Now, 100, Silo, Eco, &Log);
			A.Tick(Now, Silo, Eco, &Log);
			Bp.Tick(Now, Silo, Eco, &Log);
		}
		const PadView Va = A.View(Now, Silo), Vb = Bp.View(Now, Silo);
		Check(Va.FlightsLaunched > 0 && Vb.FlightsLaunched > 0 && Va.FlightsLaunched + Vb.FlightsLaunched >= 2 * 17, "deux pas de tir doublent le débit (2 × une fusée / 15 s)",
			std::to_string(Va.FlightsLaunched) + " + " + std::to_string(Vb.FlightsLaunched));
		Check(Va.CreditsEarned + Vb.CreditsEarned == Credits(Eco), "deux canaux, aucune vente confondue");

		// Saut d'horloge (image très longue) : tout reste cohérent.
		Reserve R;
		R.SetCapacity(100000);
		R.Add(100000);
		Silo.Unload(UnloadRequest{ CommandId{ 9, 1 }, Silo.Config().Depot, Now }, Silo.Config().Position, R, Eco, &Log);
		const MassG Before = Silo.StockG() + Va.LoadedG + Vb.LoadedG;
		MassG FlyingBefore = 0;
		for (const Flight& F : Va.InFlight) FlyingBefore += F.PayloadG;
		for (const Flight& F : Vb.InFlight) FlyingBefore += F.PayloadG;
		const MassG DeliveredBefore = Va.DeliveredG + Vb.DeliveredG;
		A.Tick(Now + 3600000, Silo, Eco, &Log);
		Bp.Tick(Now + 3600000, Silo, Eco, &Log);
		A.Tick(Now - 5000, Silo, Eco, &Log);  // l'heure qui recule est ignorée
		const PadView Ja = A.View(Now + 3600000, Silo), Jb = Bp.View(Now + 3600000, Silo);
		MassG FlyingAfter = 0;
		for (const Flight& F : Ja.InFlight) FlyingAfter += F.PayloadG;
		for (const Flight& F : Jb.InFlight) FlyingAfter += F.PayloadG;
		Check(Before + FlyingBefore + DeliveredBefore == Silo.StockG() + Ja.LoadedG + Jb.LoadedG + FlyingAfter + Ja.DeliveredG + Jb.DeliveredG,
			"saut d'une heure : masse conservée");
	}

	uint64_t Fingerprint()
	{
		EconomyCatalog Cat;
		if (!LoadCatalog(Cat, true)) return 0;
		EconomyAuthority Eco(Cat);
		EventLog Log;
		Eco.SetEventSink(&Log);
		Depot Silo(SiloConfig(Cat));
		LaunchPad P(Pad(0), LoadLaunch());
		Team Three(3, 40, 213);
		uint64_t H = kFnvOffset;
		for (GameTimeMs Now = 0; Now <= 1800000; Now += 33)
		{
			Three.Step(Now, 33, Silo, Eco, &Log);
			P.Tick(Now, Silo, Eco, &Log);
			if (Now % 60000 < 33) H = HashU64(HashU64(H, P.StateHash()), Silo.StateHash());
		}
		H = HashU64(H, Eco.StateHash());
		for (const GameEvent& E : Log.Events)
		{
			H = HashU64(H, uint64_t(E.Type));
			H = HashU64(H, uint64_t(E.TimeMs));
			H = HashU64(H, uint64_t(E.Value));
			H = HashU64(H, E.Ref);
		}
		return H;
	}

	void TestEventsDeclared()
	{
		for (GameEventType T : { GameEventType::RocketFull, GameEventType::RocketLaunched, GameEventType::RocketDelivered, GameEventType::SiloBacklog })
		{
			const GameEventInfo* Info = FindGameEventInfo(T);
			Check(Info && std::string(Info->Emitter) == "E0-16" && Info->Scope == EventScope::Host, "événement de la fusée déclaré au contrat 6");
		}
	}
}

int main()
{
	TestBalance();
	TestCatalogAcceptsRockets();
	TestSiloDepot();
	TestCycle();
	TestSolo();
	TestTeamAndBacklog();
	TestIdempotenceAndRefusal();
	TestTwoPadsAndJump();
	TestEventsDeclared();

	const uint64_t H1 = Fingerprint();
	const uint64_t H2 = Fingerprint();
	Check(H1 != 0 && H1 == H2, "même partie, même empreinte");
	std::printf("EMPREINTE launch=%016llx\n", static_cast<unsigned long long>(H1));
#ifdef PAN_LAUNCH_REFERENCE
	Check(H1 == PAN_LAUNCH_REFERENCE, "empreinte de référence (g++ 13, clang 18)");
#endif

	std::printf("%d vérifications, %d échecs\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
