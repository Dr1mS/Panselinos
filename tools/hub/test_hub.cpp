// Pansélinos - tests du lot E0-22 : contrats et trésorerie du hub.
//
// Avec les vrais cœurs et les vraies données de Data/ :
//   1. le catalogue de l'économie lit les coûts des bâtiments (hub_ere0.json) ;
//   2. TxKind::Build : répétable, idempotent, rejoué à l'identique par un miroir,
//      sauvegardé ;
//   3. la trésorerie du QG (Economy/PanHqTreasury.h) sous le QG évolutif (E0-18),
//      et le relais des 11 événements du QG au contrat 6 ;
//   4. la coop (E0-10) : achat d'un bâtiment par un joueur distant, débit diffusé
//      par le registre, instantané du QG à l'arrivée et à chaque changement.
#include "Economy/PanHqTreasury.h"

#include "Coop/PanCoopClient.h"
#include "Coop/PanCoopHost.h"

#include "CleaningTools/PanPlayerTools.h"
#include "CleaningTools/PanToolBalance.h"
#include "Cleanliness/PanCleanliness.h"
#include "Depot/PanDepot.h"
#include "Economy/PanEconomyCatalog.h"
#include "Hq/PanHq.h"

#include "coop_scenario.h"

#include <cstdio>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

using namespace Pan::Contracts;

namespace
{
	int GFailures = 0;
	int GChecks = 0;

	void Check(bool bOk, const char* What, const std::string& Detail = std::string())
	{
		++GChecks;
		if (!bOk)
		{
			++GFailures;
			std::printf("ECHEC : %s %s\n", What, Detail.c_str());
		}
	}

	std::string ReadFile(const char* Path)
	{
		std::ifstream F(Path, std::ios::binary);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}

	std::string Replace(std::string Text, const std::string& From, const std::string& To)
	{
		const size_t At = Text.find(From);
		if (At == std::string::npos)
		{
			Check(false, "texte à remplacer introuvable :", From);
			return Text;
		}
		return Text.replace(At, From.size(), To);
	}

	/** Toutes les données du hub, lues une fois. */
	struct Data
	{
		std::string BalanceText;
		std::string HubText;
		Pan::CleaningTools::ToolBalance Tools;
		Pan::Economy::EconomyCatalog Plain;    // ere0.json seul
		Pan::Economy::EconomyCatalog Catalog;  // ere0.json + hub_ere0.json
		Pan::Hq::HqData Hq;
		bool bOk = false;

		Data()
		{
			BalanceText = ReadFile(PAN_BALANCE_DATA);
			HubText = ReadFile(PAN_HUB_DATA);
			std::string Error;
			std::vector<std::string> Errors;
			bOk = Pan::CleaningTools::LoadToolBalanceJson(BalanceText, Tools, Error);
			Check(bOk, "Data/Balance/ere0.json : outils", Error);
			bOk = Pan::Economy::LoadCatalogFromJson(BalanceText, Plain, Errors) && bOk;
			Check(Errors.empty(), "Data/Balance/ere0.json : économie", Errors.empty() ? std::string() : Errors[0]);
			Catalog = Plain;
			bOk = Pan::Economy::LoadBuildCostsFromJson(HubText, Catalog, Errors) && bOk;
			Check(Errors.empty(), "Data/Balance/hub_ere0.json : bâtiments", Errors.empty() ? std::string() : Errors[0]);
			bOk = Pan::Hq::LoadHqData(ReadFile(PAN_HQ_DATA), Hq, Error) && bOk;
			Check(Error.empty(), "Data/Hq/qg_ere0.json", Error);
		}
	};

	const BuildId kDepotBuild = KeyToId("depot_avance");
	const BuildId kChangingBuild = KeyToId("vestiaire");

	TxRequest BuildTx(PlayerId Player, uint32_t Seq, BuildId Build, int64_t Quantity = 1)
	{
		TxRequest R;
		R.Id = CommandId{ Player, Seq };
		R.Kind = TxKind::Build;
		R.Target = Build;
		R.Quantity = Quantity;
		R.TimeMs = 1000 * int64_t(Seq);
		return R;
	}

	/** Grammes de poussière dont la vente rapporte au moins Credits. */
	int64_t GramsFor(const Pan::Economy::EconomyCatalog& C, Amount Credits)
	{
		const Pan::Economy::ProductDef* P = C.FindProduct(ProductId::RawDust);
		const int64_t Price = P ? P->PriceCreditsPerKg : 1;
		return (Credits * 1000 + Price - 1) / Price;
	}

	/** Sol propre partout (les tests du QG lui-même vérifient la mesure). */
	struct AllClean final : Pan::Hq::IFootprintProbe
	{
		Permil Value = 1000;
		Permil CleanPermil(const Vec3d&, double) const override { return Value; }
	};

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
		const GameEvent* Last(GameEventType T) const
		{
			for (size_t I = Events.size(); I-- > 0;) if (Events[I].Type == T) return &Events[I];
			return nullptr;
		}
	};

	/** Le QG passe à l'état Base : hall (balayette) puis salle du globe (balai-brosse). */
	GameTimeMs GrowToBase(Pan::Hq::HqAuthority& Hq, const Pan::Hq::IFootprintProbe& Probe, GameTimeMs Now)
	{
		Hq.OnMatrixPurchase(KeyToId("balayette"), 1, Now);
		for (int I = 0; I < 40; ++I) Hq.Tick(Now += 1000, Probe);
		Hq.OnMatrixPurchase(KeyToId("balai_brosse"), 1, Now);
		for (int I = 0; I < 40; ++I) Hq.Tick(Now += 1000, Probe);
		return Now;
	}

	// ------------------------------------------------------------------------
	// 1. Catalogue.
	// ------------------------------------------------------------------------

	void TestCatalog(const Data& D)
	{
		using namespace Pan::Economy;
		Check(D.Plain.Builds.empty(), "sans hub_ere0.json : aucun bâtiment");
		Check(D.Catalog.Builds.size() == size_t(kNumEra0Builds), "deux bâtiments lus");
		const BuildDef* Depot = D.Catalog.FindBuild(kDepotBuild);
		const BuildDef* Changing = D.Catalog.FindBuild(kChangingBuild);
		Check(Depot && Depot->Key == "depot_avance" && Depot->Cost[Currency::Credits] > 0, "dépôt avancé au catalogue");
		Check(Changing && Changing->Key == "vestiaire" && Changing->Cost[Currency::Credits] > 0, "vestiaire au catalogue");
		// Le QG lit encore ses coûts dans Data/Hq/ : ils doivent être ceux de la Vérité.
		Check(Depot && Depot->Cost[Currency::Credits] == D.Hq.DepotCost[Currency::Credits], "coût du dépôt avancé : Data/Hq = Data/Balance");
		Check(Changing && Changing->Cost[Currency::Credits] == D.Hq.ChangingCost[Currency::Credits], "coût du vestiaire : Data/Hq = Data/Balance");
		Check(D.Catalog.FindBuild(0) == nullptr && D.Catalog.FindBuild(KeyToId("balayette")) == nullptr, "pas de bâtiment fantôme");

		// L'empreinte du catalogue change avec les bâtiments, pas sans eux.
		Check(D.Catalog.Fingerprint != D.Plain.Fingerprint, "empreinte avec les bâtiments");
		EconomyCatalog Again;
		std::vector<std::string> Errors;
		Check(LoadCatalogFromJson(D.BalanceText, Again, Errors) && Again.Fingerprint == D.Plain.Fingerprint, "empreinte d'avant gardée sans hub_ere0.json");

		// Fichiers refusés (InOut inchangé).
		struct Bad
		{
			const char* From;
			const char* To;
			const char* Why;
		};
		const Bad Cases[] = {
			{ "\"contracts_version\": 1", "\"contracts_version\": 9", "version des contrats" },
			{ "\"vestiaire\": { \"cout\": { \"credits\": 1500 } }", "\"vestiaire\": { \"cout\": { \"credits\": 0 } }", "bâtiment gratuit" },
			{ "\"vestiaire\": { \"cout\": { \"credits\": 1500 } }", "\"vestiaire\": { \"cout\": { \"cristaux\": 3 } }", "monnaie inconnue" },
			{ "\"vestiaire\": { \"cout\": { \"credits\": 1500 } }", "\"vestiaire\": { \"prix\": 1500 }", "coût manquant" },
			{ "\"depot_avance\": { \"cout\": { \"credits\": 2000 } }", "\"depot_avance\": { \"cout\": { \"credits\": -5 } }", "coût négatif" },
			{ "\"depot_avance\": { \"cout\": { \"credits\": 2000 } }", "\"depot_avancé\": { \"cout\": { \"credits\": 2000 } }", "bâtiment absent" },
		};
		for (const Bad& B : Cases)
		{
			EconomyCatalog C = D.Plain;
			const uint64_t Before = C.Fingerprint;
			const bool bLoaded = LoadBuildCostsFromJson(Replace(D.HubText, B.From, B.To), C, Errors);
			Check(!bLoaded && !Errors.empty() && C.Builds.empty() && C.Fingerprint == Before, "fichier de bâtiments refusé :", B.Why);
		}
		EconomyCatalog C = D.Plain;
		Check(!LoadBuildCostsFromJson("{ pas du json", C, Errors) && !Errors.empty(), "JSON mal formé refusé");
	}

	// ------------------------------------------------------------------------
	// 2. TxKind::Build dans la Vérité.
	// ------------------------------------------------------------------------

	void TestBuildTx(const Data& D)
	{
		using namespace Pan::Economy;
		EconomyAuthority Eco(D.Catalog);
		EventLog Log;
		Eco.SetEventSink(&Log);
		const Amount DepotCost = D.Catalog.FindBuild(kDepotBuild)->Cost[Currency::Credits];
		const Amount ChangingCost = D.Catalog.FindBuild(kChangingBuild)->Cost[Currency::Credits];

		Check(Eco.Submit(BuildTx(1, 1, kDepotBuild)).Status == TxStatus::InsufficientFunds, "sans fonds : refusé");
		const TxRecord Sale = Eco.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), GramsFor(D.Catalog, 2 * DepotCost + ChangingCost), 5000);
		Check(Sale.IsAccepted(), "vente de l'hôte");
		const Amount Start = Eco.GetWallet().Balances[Currency::Credits];
		const size_t EventsBefore = Log.Events.size();

		const TxRecord First = Eco.Submit(BuildTx(1, 2, kDepotBuild));
		Check(First.IsAccepted() && First.LedgerIndex == 2 && First.Delta[Currency::Credits] == -DepotCost, "dépôt avancé payé");
		const TxRecord Replay = Eco.Submit(BuildTx(1, 2, kDepotBuild));
		Check(Replay.LedgerIndex == First.LedgerIndex && Eco.GetWallet().Balances[Currency::Credits] == Start - DepotCost, "commande rejouée : même issue, aucun second débit");
		const TxRecord Second = Eco.Submit(BuildTx(2, 1, kDepotBuild));
		Check(Second.IsAccepted() && Second.LedgerIndex == 3, "répétable : un second dépôt avancé se paie aussi");
		const TxRecord Locker = Eco.Submit(BuildTx(2, 2, kChangingBuild));
		Check(Locker.IsAccepted() && Locker.Delta[Currency::Credits] == -ChangingCost, "vestiaire payé");
		Check(Eco.GetWallet().Balances[Currency::Credits] == Start - 2 * DepotCost - ChangingCost, "solde après trois bâtiments");
		Check(Log.Events.size() == EventsBefore, "un bâtiment n'émet aucun événement d'économie (le QG s'en charge)");

		const uint64_t Hash = Eco.StateHash();
		Check(Eco.Submit(BuildTx(3, 1, KeyToId("garage"))).Status == TxStatus::UnknownTarget, "bâtiment inconnu");
		Check(Eco.Submit(BuildTx(3, 2, 0)).Status == TxStatus::UnknownTarget, "bâtiment nul");
		Check(Eco.Submit(BuildTx(3, 3, kDepotBuild, 2)).Status == TxStatus::InvalidQuantity, "quantité 2 refusée");
		Check(Eco.Submit(BuildTx(3, 4, kDepotBuild, 0)).Status == TxStatus::InvalidQuantity, "quantité 0 refusée");
		Check(Eco.Submit(BuildTx(3, 5, kDepotBuild)).Status == TxStatus::InsufficientFunds, "fonds épuisés");
		Check(Eco.StateHash() == Hash, "les refus ne changent rien");

		// Un catalogue sans hub_ere0.json refuse toute construction.
		EconomyAuthority Bare(D.Plain);
		Bare.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), GramsFor(D.Plain, DepotCost), 1);
		Check(Bare.Submit(BuildTx(1, 1, kDepotBuild)).Status == TxStatus::UnknownTarget, "sans bâtiments au catalogue : UnknownTarget");

		// Miroir client : rejoue le registre à l'identique.
		EconomyOptions MirrorOptions;
		MirrorOptions.bIsAuthority = false;
		EconomyAuthority Mirror(D.Catalog, MirrorOptions);
		bool bAll = true;
		for (const TxRecord& R : Eco.GetLedger()) bAll = Mirror.ApplyReplicated(R) && bAll;
		Check(bAll && Mirror.StateHash() == Eco.StateHash(), "miroir : même état après les bâtiments");
		Check(Mirror.Submit(BuildTx(1, 9, kDepotBuild)).Status == TxStatus::NotAuthority, "un miroir ne débite pas");
		TxRecord Forged = Second;
		Forged.LedgerIndex = Mirror.GetLedger().size() + 1;
		Forged.Delta[Currency::Credits] = -1;
		Check(!Mirror.ApplyReplicated(Forged), "miroir : un débit falsifié est refusé");

		// Rejeu complet et sauvegarde.
		EconomyAuthority Replayed(D.Catalog);
		std::string Error;
		Check(EconomyAuthority::ReplayLedger(D.Catalog, Eco.GetLedger(), Replayed, Error) && Replayed.StateHash() == Eco.StateHash(), "rejeu du registre", Error);
		EconomyAuthority Loaded(D.Catalog);
		const LoadReport Report = Loaded.Load(Eco.Save());
		Check(Report.bOk && !Report.bCatalogChanged && Loaded.StateHash() == Eco.StateHash(), "sauvegarde : même état", Report.Error);
		Check(Loaded.Submit(BuildTx(1, 2, kDepotBuild)).LedgerIndex == First.LedgerIndex && Loaded.StateHash() == Eco.StateHash(), "après chargement, la commande rejouée ne débite pas");
		// Une sauvegarde d'avant les bâtiments se charge (catalogue changé, soldes gardés).
		EconomyAuthority Old(D.Plain);
		Old.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), 5000, 1);
		EconomyAuthority Upgraded(D.Catalog);
		const LoadReport Up = Upgraded.Load(Old.Save());
		Check(Up.bOk && Up.bCatalogChanged && Upgraded.GetWallet().Balances[Currency::Credits] == Old.GetWallet().Balances[Currency::Credits], "sauvegarde d'avant le hub : chargée, soldes gardés", Up.Error);
	}

	// ------------------------------------------------------------------------
	// 3. Trésorerie du QG et événements.
	// ------------------------------------------------------------------------

	void TestTreasury(const Data& D)
	{
		using namespace Pan::Economy;
		using namespace Pan::Hq;
		Check(BuildIdOf(BuildKind::ForwardDepot) == kDepotBuild && BuildIdOf(BuildKind::Changing) == kChangingBuild && BuildIdOf(BuildKind::None) == 0, "BuildIdOf");

		EconomyAuthority Eco(D.Catalog);
		HqTreasury Bank(Eco);
		GameEventBus Bus;
		EventLog Log;
		Bus.Subscribe(&Log);
		HqEventRelay Relay(&Bus);
		HqAuthority Hq(D.Hq, &Relay);
		AllClean Probe;
		const HqId Id = Hq.AddHq(D.Hq.HqKeyText, CoopScenario::Ground(0.0, -20.0), KeyToId("depot_tranquillite"), 0);
		Check(Id != 0 && Log.Count(GameEventType::HqStageReached) == 1, "QG fondé, qg_etape relayé au bus");
		GameTimeMs Now = GrowToBase(Hq, Probe, 1000);
		Check(Hq.Sites().front().Stage == HqStage::Base, "QG à l'état Base");
		Check(Log.Count(GameEventType::CapsuleDescending) == 2 && Log.Count(GameEventType::ModuleBuilt) >= 2 && Log.Count(GameEventType::NodeDelivered) == 2,
			"capsule_descend, module_construit, livraison relayés");
		const GameEvent* Down = Log.Last(GameEventType::CapsuleDescending);
		Check(Down && Down->Player == 1 && Down->Ref == 2, "capsule_descend : acheteur et n° de capsule");

		const Amount DepotCost = D.Catalog.FindBuild(kDepotBuild)->Cost[Currency::Credits];
		const Amount ChangingCost = D.Catalog.FindBuild(kChangingBuild)->Cost[Currency::Credits];
		const Vec3d Far = Hq.LocalToWorld(Hq.Sites().front(), 40000, 0);  // 400 m à l'est

		// Fonds insuffisants : refus de la trésorerie, rien ne se construit.
		const BuildResult Poor = Hq.PlaceBeacon(BeaconRequest{ CommandId{ 3, 1 }, Far, Now }, Probe, Bank);
		Check(Poor.Status == BuildStatus::Refused && Poor.Tx == TxStatus::InsufficientFunds && Hq.ForwardDepots().empty(), "balise sans fonds : refusée par la Vérité");
		Check(Bank.LastRecord().Status == TxStatus::InsufficientFunds && Eco.GetLedger().empty(), "aucun débit au registre");

		Eco.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), GramsFor(D.Catalog, DepotCost + ChangingCost), Now);
		const Amount Start = Eco.GetWallet().Balances[Currency::Credits];
		const BuildResult Ok = Hq.PlaceBeacon(BeaconRequest{ CommandId{ 3, 2 }, Far, Now + 1000 }, Probe, Bank);
		Check(Ok.IsAccepted() && Ok.DepotRank == 1 && Hq.ForwardDepots().size() == 1, "balise payée et posée");
		Check(Eco.GetWallet().Balances[Currency::Credits] == Start - DepotCost, "coût du catalogue débité");
		const TxRecord& Debit = Eco.GetLedger().back();
		Check(Debit.Request.Kind == TxKind::Build && Debit.Request.Target == kDepotBuild && Debit.Request.Id == (CommandId{ 3, 2 }) && Debit.Request.Quantity == 1,
			"débit au registre : TxKind::Build, même CommandId");
		const GameEvent* Beacon = Log.Last(GameEventType::BeaconPlaced);
		Check(Beacon && Beacon->Player == 3 && Beacon->Ref == ForwardDepotId(1) && Beacon->Value == 1, "balise_posee relayée (Ref = DepotId)");

		const size_t Ledger = Eco.GetLedger().size();
		const BuildResult Again = Hq.PlaceBeacon(BeaconRequest{ CommandId{ 3, 2 }, Far, Now + 2000 }, Probe, Bank);
		Check(Again.bReplayed && Eco.GetLedger().size() == Ledger && Hq.ForwardDepots().size() == 1, "balise rejouée : ni second débit ni second dépôt");
		// Le QG a perdu son journal (reprise) mais l'économie non : la commande rejouée ne redébite pas.
		HqTreasury Fresh(Eco);
		Check(Fresh.Charge(CommandId{ 3, 2 }, BuildKind::ForwardDepot, D.Hq.DepotCost, Now + 3000) == TxStatus::Accepted && Eco.GetLedger().size() == Ledger,
			"trésorerie idempotente sur le CommandId, même sans le journal du QG");

		const BuildResult Locker = Hq.BuyChanging(ChangingRequest{ CommandId{ 4, 1 }, Id, Now + 4000 }, Bank);
		Check(Locker.IsAccepted() && Eco.GetWallet().Balances[Currency::Credits] == Start - DepotCost - ChangingCost, "vestiaire payé");
		Check(Bank.CostMismatches() == 0 && Fresh.CostMismatches() == 0, "coûts du QG = coûts de la Vérité");

		// Un coût annoncé différent est compté, mais la Vérité débite le sien.
		Eco.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), GramsFor(D.Catalog, ChangingCost), Now + 5000);
		CurrencyAmounts Cheap;
		Cheap[Currency::Credits] = 1;
		const Amount Before = Eco.GetWallet().Balances[Currency::Credits];
		Check(Fresh.Charge(CommandId{ 5, 1 }, BuildKind::Changing, Cheap, Now + 6000) == TxStatus::Accepted && Fresh.CostMismatches() == 1, "écart de coût compté");
		Check(Eco.GetWallet().Balances[Currency::Credits] == Before - ChangingCost, "la Vérité débite son propre coût");

		// Miroir : rejoue les débits du hub.
		EconomyOptions MirrorOptions;
		MirrorOptions.bIsAuthority = false;
		EconomyAuthority Mirror(D.Catalog, MirrorOptions);
		HqTreasury MirrorBank(Mirror);
		Check(MirrorBank.Charge(CommandId{ 6, 1 }, BuildKind::Changing, D.Hq.ChangingCost, Now) == TxStatus::NotAuthority, "trésorerie d'un miroir : NotAuthority");
	}

	// ------------------------------------------------------------------------
	// 4. Coop : l'hôte et ses joueurs.
	// ------------------------------------------------------------------------

	Pan::Cleanliness::CleanlinessConfig MaskConfig(bool bAuthority, const Pan::CleaningTools::ToolBalance& Tools)
	{
		Pan::Cleanliness::CleanlinessConfig C;
		C.bAuthority = bAuthority;
		for (int T = 0; T < Pan::CleaningTools::kNumEra0Tools; ++T) C.QuartersPerPass[T + 1] = static_cast<uint8_t>(Tools.QuartersPerPass[T]);
		return C;
	}

	Pan::Economy::EconomyOptions EcoOptions(bool bAuthority)
	{
		Pan::Economy::EconomyOptions O;
		O.bIsAuthority = bAuthority;
		return O;
	}

	struct Player : Pan::Coop::IClientListener
	{
		Pan::Cleanliness::CleanlinessAuthority Mask;
		Pan::Economy::EconomyAuthority Mirror;
		Pan::Hq::HqAuthority Hq;
		GameEventBus Bus;
		EventLog Log;
		std::unique_ptr<Pan::Coop::ClientSession> Session;
		Pan::Coop::ConnectionId Conn = Pan::Coop::kNoConnection;
		std::vector<Pan::Coop::BuildResultMsg> Builds;
		int Snapshots = 0;
		int SnapshotsBeforeReady = 0;
		bool bReady = false;

		Player(const Data& D)
			: Mask(MaskConfig(false, D.Tools)), Mirror(D.Catalog, EcoOptions(false)), Hq(D.Hq, nullptr)
		{
			Mask.SetDustDensity(D.Tools.DustDensityGPerM2);
			Bus.Subscribe(&Log);
			Pan::Coop::ClientCores Cores;
			Cores.Mask = &Mask;
			Cores.Economy = &Mirror;
			Cores.Events = &Bus;
			Cores.Hq = &Hq;
			Session = std::make_unique<Pan::Coop::ClientSession>(Cores, this);
		}

		void OnReady() override { bReady = true; }
		void OnBuildResult(const Pan::Coop::BuildResultMsg& R) override { Builds.push_back(R); }
		void OnHqSnapshot(const std::vector<uint8_t>& Bytes, bool bApplied) override
		{
			Check(bApplied && !Bytes.empty(), "instantané du QG appliqué chez le joueur");
			++Snapshots;
			if (!bReady) ++SnapshotsBeforeReady;
		}
	};

	struct Host
	{
		Pan::Cleanliness::CleanlinessAuthority Mask;
		Pan::CleaningTools::ToolHost Tools;
		Pan::Economy::EconomyAuthority Economy;
		std::unique_ptr<Pan::Depot::Depot> Depot;
		GameEventBus Bus;
		EventLog Log;
		Pan::Hq::HqEventRelay Relay;
		Pan::Hq::HqAuthority Hq;
		AllClean Probe;
		std::unique_ptr<Pan::Coop::HostSession> Session;
		std::vector<std::unique_ptr<Player>> Players;
		GameTimeMs Now = 0;

		Host(const Data& D, bool bWithHq)
			: Mask(MaskConfig(true, D.Tools)), Tools(D.Tools), Economy(D.Catalog, EcoOptions(true)), Relay(&Bus), Hq(D.Hq, &Relay)
		{
			Mask.SetDustDensity(D.Tools.DustDensityGPerM2);
			Tools.SyncEconomy(&Economy);
			Pan::Depot::DepotConfig DC;
			DC.Depot = KeyToId("depot_tranquillite");
			DC.Position = CoopScenario::Ground(0.0, -20.0);
			DC.PricePerKg = D.Tools.RawDustPricePerKg;
			Depot = std::make_unique<Pan::Depot::Depot>(DC);
			Hq.AddHq(D.Hq.HqKeyText, DC.Position, DC.Depot, 0);
			Pan::Coop::HostCores Cores;
			Cores.Mask = &Mask;
			Cores.Tools = &Tools;
			Cores.Economy = &Economy;
			Cores.Depots.push_back(Depot.get());
			Cores.Events = &Bus;
			if (bWithHq)
			{
				Cores.Hq = &Hq;
				Cores.HqProbe = &Probe;
			}
			Session = std::make_unique<Pan::Coop::HostSession>(Cores);
			Bus.Subscribe(&Log);
			Bus.Subscribe(&Session->EventRelay());
		}

		Player& Join(const Data& D, uint64_t Key)
		{
			Players.push_back(std::make_unique<Player>(D));
			Player& P = *Players.back();
			P.Conn = Session->OpenConnection();
			P.Session->Start(Key);
			Pump();
			return P;
		}

		/** Échange les paquets jusqu'au calme (réseau parfait, sans latence). */
		void Pump()
		{
			for (int Round = 0; Round < 64; ++Round)
			{
				bool bAny = false;
				std::vector<uint8_t> Packet;
				for (auto& Ptr : Players)
				{
					Player& P = *Ptr;
					while (P.Session->TakePacket(Packet))
					{
						bAny = true;
						Session->Receive(P.Conn, Packet.data(), Packet.size(), Now);
					}
				}
				Session->Tick(Now);
				for (auto& Ptr : Players)
				{
					Player& P = *Ptr;
					while (Session->TakePacket(P.Conn, Packet))
					{
						bAny = true;
						P.Session->Receive(Packet.data(), Packet.size(), Now);
					}
				}
				if (!bAny) return;
			}
		}

		/** Fait avancer le QG de l'hôte (la colle le fait à chaque image). */
		void Advance(GameTimeMs Ms)
		{
			const GameTimeMs End = Now + Ms;
			while (Now < End)
			{
				Now += 250;
				Hq.Tick(Now, Probe);
				Pump();
			}
		}
	};

	Pan::Coop::BuildMsg BeaconMsg(const Player& P, uint32_t Seq, const Vec3d& Where, GameTimeMs Now)
	{
		Pan::Coop::BuildMsg M;
		M.Id = CommandId{ P.Session->Player(), Seq };
		M.Kind = static_cast<uint8_t>(Pan::Hq::BuildKind::ForwardDepot);
		M.Where = Where;
		M.TimeMs = Now;
		return M;
	}

	void TestProtocol()
	{
		using namespace Pan::Coop;
		BuildMsg B;
		B.Id = CommandId{ 7, 42 };
		B.Kind = 1;
		B.Where = Vec3d{ 1737400.5, -0.25, 1e-9 };
		B.Hq = 0xDEADBEEFu;
		B.TimeMs = 123456789;
		std::vector<uint8_t> Bytes;
		ByteWriter W(Bytes);
		Encode(W, B);
		BuildMsg B2;
		Check(DecodePayload(Bytes, B2) && B2.Id == B.Id && B2.Kind == 1 && B2.Where.X == B.Where.X && B2.Where.Y == B.Where.Y && B2.Where.Z == B.Where.Z
			&& B2.Hq == B.Hq && B2.TimeMs == B.TimeMs, "BuildMsg : aller-retour exact");
		Bytes.pop_back();
		Check(!DecodePayload(Bytes, B2), "BuildMsg tronqué refusé");

		BuildResultMsg R;
		R.Id = CommandId{ 7, 42 };
		R.Kind = 2;
		R.Status = BuildStatusWire::OutOfReach;
		R.Tx = 2;
		R.bReplayed = true;
		R.Capsule = 9;
		R.DepotRank = 3;
		R.Depot = KeyToId("depot_avance_3");
		R.MeasuredPermil = -1;
		R.NearestM = 213.25;
		R.LedgerIndex = 77;
		Bytes.clear();
		ByteWriter W2(Bytes);
		Encode(W2, R);
		BuildResultMsg R2;
		Check(DecodePayload(Bytes, R2) && R2.Id == R.Id && R2.Kind == 2 && R2.Status == BuildStatusWire::OutOfReach && R2.Tx == 2 && R2.bReplayed && R2.Capsule == 9
			&& R2.DepotRank == 3 && R2.Depot == R.Depot && R2.MeasuredPermil == -1 && R2.NearestM == 213.25 && R2.LedgerIndex == 77, "BuildResultMsg : aller-retour exact");
		Check(std::string(MsgTypeName(MsgType::Build)) == "construction" && std::string(MsgTypeName(MsgType::HqSnapshot)) == "instantane_qg"
			&& std::string(MsgTypeName(MsgType::BuildResult)) == "resultat_construction", "noms des messages");
		Check(int(MsgType::Build) == 10 && int(MsgType::BuildResult) == 83 && int(MsgType::HqSnapshot) == 84, "numéros des messages (9, 81 et 82 laissés à la PR 20)");
	}

	void TestCoop(const Data& D)
	{
		using namespace Pan::Coop;
		const Amount DepotCost = D.Catalog.FindBuild(kDepotBuild)->Cost[Currency::Credits];
		const Amount ChangingCost = D.Catalog.FindBuild(kChangingBuild)->Cost[Currency::Credits];

		Host H(D, true);
		const PlayerId Local = H.Session->AddLocalPlayer(1000, H.Now);
		Player& A = H.Join(D, 1001);
		Check(A.bReady && A.SnapshotsBeforeReady == 1 && A.Hq.StateHash() == H.Hq.StateHash(), "arrivée : instantané du QG avant « prêt », même QG");
		Check(A.Hq.Sites().size() == 1 && A.Hq.Sites().front().Stage == Pan::Hq::HqStage::Landing, "le joueur voit le QG à l'atterrissage");

		// Le QG grandit chez l'hôte : les joueurs suivent par instantanés.
		H.Hq.OnMatrixPurchase(KeyToId("balayette"), A.Session->Player(), H.Now);
		H.Advance(40000);
		H.Hq.OnMatrixPurchase(KeyToId("balai_brosse"), A.Session->Player(), H.Now);
		H.Advance(40000);
		Check(H.Hq.Sites().front().Stage == Pan::Hq::HqStage::Base, "QG de l'hôte à l'état Base");
		Check(A.Hq.StateHash() == H.Hq.StateHash() && A.Hq.Sites().front().Stage == Pan::Hq::HqStage::Base, "copie du joueur à jour");
		const uint64_t SnapshotsSoFar = H.Session->Stats().HqSnapshotsSent;
		Check(SnapshotsSoFar >= 3 && SnapshotsSoFar < 40, "instantanés seulement quand le QG change", std::to_string(SnapshotsSoFar));
		H.Advance(5000);
		Check(H.Session->Stats().HqSnapshotsSent == SnapshotsSoFar, "QG immobile : aucun instantané");
		Check(A.Log.Count(GameEventType::ModuleBuilt) >= 2 && A.Log.Count(GameEventType::CapsuleDescending) == 2, "événements du QG reçus par le joueur");

		// Fonds de l'équipe (vente de l'hôte), diffusés par le registre.
		H.Economy.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), GramsFor(D.Catalog, 2 * DepotCost + 2 * ChangingCost), H.Now);
		H.Pump();
		const Amount Start = H.Economy.GetWallet().Balances[Currency::Credits];
		Check(A.Mirror.GetWallet().Balances[Currency::Credits] == Start, "portefeuille du joueur à jour");

		// Balise à 400 m du QG, aux pieds du joueur A.
		const Vec3d Far = H.Hq.LocalToWorld(H.Hq.Sites().front(), 40000, 0);
		H.Session->SetPlayerPosition(A.Session->Player(), Far, H.Now);
		const uint32_t Seq = A.Session->AllocateTxSeq();
		Check(A.Session->SendBuild(BeaconMsg(A, Seq, Far, H.Now)), "balise envoyée");
		H.Pump();
		Check(A.Builds.size() == 1 && A.Builds[0].Status == BuildStatusWire::Accepted && A.Builds[0].DepotRank == 1 && A.Builds[0].LedgerIndex > 0,
			"balise acceptée par l'hôte, débit au registre");
		Check(H.Economy.GetWallet().Balances[Currency::Credits] == Start - DepotCost, "équipe débitée chez l'hôte");
		Check(A.Mirror.StateHash() == H.Economy.StateHash(), "le débit arrive au miroir par le registre");
		Check(A.Hq.StateHash() == H.Hq.StateHash() && A.Hq.ForwardDepots().size() == 1, "le joueur voit la capsule de son dépôt avancé");
		Check(A.Log.Count(GameEventType::BeaconPlaced) == 1, "balise_posee reçue");
		Check(H.Session->Stats().BuildsReceived == 1 && H.Session->Stats().BuildsAccepted == 1, "compteurs de l'hôte");

		// La même commande renvoyée (perte de la réponse) : rejouée, aucun second débit.
		A.Session->SendBuild(BeaconMsg(A, Seq, Far, H.Now));
		H.Pump();
		Check(A.Builds.size() == 2 && A.Builds[1].bReplayed && A.Builds[1].Status == BuildStatusWire::Accepted && A.Builds[1].LedgerIndex == A.Builds[0].LedgerIndex,
			"commande rejouée : même issue");
		Check(H.Economy.GetWallet().Balances[Currency::Credits] == Start - DepotCost && H.Hq.ForwardDepots().size() == 1, "aucun second débit, aucun second dépôt");

		// Balise loin des pieds : refusée par l'hôte sans débit.
		const Vec3d TooFar = H.Hq.LocalToWorld(H.Hq.Sites().front(), -60000, 0);
		A.Session->SendBuild(BeaconMsg(A, A.Session->AllocateTxSeq(), TooFar, H.Now));
		H.Pump();
		Check(A.Builds.size() == 3 && A.Builds[2].Status == BuildStatusWire::OutOfReach && A.Builds[2].LedgerIndex == 0, "balise hors de portée refusée");
		// Nature inconnue.
		BuildMsg Odd = BeaconMsg(A, A.Session->AllocateTxSeq(), Far, H.Now);
		Odd.Kind = 9;
		A.Session->SendBuild(Odd);
		H.Pump();
		Check(A.Builds.size() == 4 && A.Builds[3].Status == BuildStatusWire::NoHq, "bâtiment inconnu refusé");
		Check(H.Economy.GetWallet().Balances[Currency::Credits] == Start - DepotCost, "refus : aucun débit");

		// Vestiaire acheté par le joueur de l'hôte (même chemin que les joueurs distants).
		BuildMsg Changing;
		Changing.Id = CommandId{ Local, H.Session->NextTxSeq(Local) };
		Changing.Kind = static_cast<uint8_t>(Pan::Hq::BuildKind::Changing);
		Changing.Hq = H.Hq.Sites().front().Id;
		Changing.TimeMs = H.Now;
		const BuildResultMsg Mine = H.Session->SubmitLocalBuild(Changing, H.Now);
		H.Pump();
		Check(Mine.Status == BuildStatusWire::Accepted && Mine.LedgerIndex > 0, "vestiaire du joueur de l'hôte accepté");
		Check(A.Mirror.StateHash() == H.Economy.StateHash() && A.Hq.StateHash() == H.Hq.StateHash(), "le joueur distant voit le vestiaire et son débit");
		BuildMsg Spoof = Changing;
		Spoof.Id.Player = A.Session->Player();
		Check(H.Session->SubmitLocalBuild(Spoof, H.Now).Status == BuildStatusWire::Malformed, "joueur de l'hôte : commande au nom d'un autre refusée");

		// Vestiaires jusqu'au refus (fonds ou place) : jamais de solde négatif, le QG et le
		// portefeuille restent les mêmes partout.
		BuildResultMsg Last;
		int Bought = 0;
		for (int I = 0; I < 12; ++I)
		{
			BuildMsg More = Changing;
			More.Id.Seq = H.Session->NextTxSeq(Local);
			Last = H.Session->SubmitLocalBuild(More, H.Now);
			if (Last.Status != BuildStatusWire::Accepted) break;
			++Bought;
		}
		H.Pump();
		Check(Last.Status == BuildStatusWire::Refused || Last.Status == BuildStatusWire::NoSlot, "vestiaire de trop refusé",
			std::to_string(int(Last.Status)) + " tx " + std::to_string(int(Last.Tx)));
		Check(Last.Status != BuildStatusWire::Refused || Last.Tx == uint8_t(TxStatus::InsufficientFunds), "refus de la Vérité : fonds insuffisants");
		Check(H.Economy.GetWallet().Balances[Currency::Credits] >= 0 && Bought >= 1, "solde jamais négatif", std::to_string(Bought));
		Check(A.Mirror.StateHash() == H.Economy.StateHash() && A.Hq.StateHash() == H.Hq.StateHash(), "tous à jour après les vestiaires");

		// Un joueur qui arrive plus tard reçoit le QG tel qu'il est.
		H.Advance(30000);
		Player& B = H.Join(D, 1002);
		Check(B.bReady && B.SnapshotsBeforeReady == 1 && B.Hq.StateHash() == H.Hq.StateHash(), "arrivée tardive : même QG que l'hôte");
		Check(B.Hq.ForwardDepots().size() == 1 && B.Hq.ForwardDepots()[0].bOpen, "dépôt avancé ouvert, vu par le nouveau joueur");
		Check(B.Mirror.StateHash() == H.Economy.StateHash() && A.Hq.StateHash() == H.Hq.StateHash(), "tous à jour");

		// Sans QG chez l'hôte : refus propre, aucun instantané.
		Host NoHq(D, false);
		Player& C = NoHq.Join(D, 2001);
		NoHq.Session->SetPlayerPosition(C.Session->Player(), Far, NoHq.Now);
		C.Session->SendBuild(BeaconMsg(C, C.Session->AllocateTxSeq(), Far, NoHq.Now));
		NoHq.Pump();
		Check(C.bReady && C.Snapshots == 0 && C.Builds.size() == 1 && C.Builds[0].Status == BuildStatusWire::NoHq, "hôte sans QG : NoHq, aucun instantané");
	}
}

int main()
{
	std::printf("Lot E0-22 : contrats et trésorerie du hub (contrats v%u)\n", kVersion);
	const Data D;
	if (!D.bOk)
	{
		std::printf("Données illisibles : %d échec(s)\n", GFailures);
		return 1;
	}
	TestCatalog(D);
	TestBuildTx(D);
	TestTreasury(D);
	TestProtocol();
	TestCoop(D);
	std::printf("%d vérifications, %d échec(s)\n", GChecks, GFailures);
	if (GFailures == 0) std::printf("OK\n");
	return GFailures == 0 ? 0 : 1;
}
