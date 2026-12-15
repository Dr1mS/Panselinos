// Pansélinos - test autonome du lot E0-18 (QG évolutif)
//
// Vérifie les critères du lot (plan du hub, section « Découpage en lots ») :
// - les données se lisent, tiennent dans 40 m, et chaque outil ou machine de
//   la Matrice (Data/Balance/ere0.json) a sa capsule et son module ;
// - les 4 états du QG s'enchaînent avec les achats, et seulement quand
//   l'emplacement du module est propre (« on ne bâtit que sur du propre ») ;
// - capsules : descente, aire occupée, file d'attente, outil livré à
//   l'atterrissage, améliorations immédiates sans capsule ;
// - balise de dépôt avancé : état minimal, écart, propreté, paiement,
//   commande rejouée sans double débit, dépôt ouvert à l'atterrissage ;
// - QG d'attache et casiers : 16 par QG, attente, vestiaire, agence complète ;
// - mesure de propreté sur le masque fin d'E0-1 ;
// - instantané : aller-retour identique, instantané abîmé refusé ;
// - même empreinte sous g++, clang et clang en fast-math.
#include "Hq/PanHq.h"
#include "PanHqJson.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::Hq;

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

	std::string Hex(uint64_t V)
	{
		char Buf[32];
		std::snprintf(Buf, sizeof(Buf), "%016llx", static_cast<unsigned long long>(V));
		return Buf;
	}

	/** Propreté réglable par point : chaque emplacement a la sienne. */
	struct FakeProbe final : IFootprintProbe
	{
		std::vector<std::pair<Vec3d, Permil>> Spots;
		Permil Default = 0;
		mutable int Calls = 0;

		void Set(const Vec3d& Where, Permil Value)
		{
			for (auto& S : Spots)
			{
				if (DistanceM(S.first, Where) < 0.5)
				{
					S.second = Value;
					return;
				}
			}
			Spots.emplace_back(Where, Value);
		}

		Permil CleanPermil(const Vec3d& Center, double) const override
		{
			++Calls;
			for (const auto& S : Spots) if (DistanceM(S.first, Center) < 0.5) return S.second;
			return Default;
		}
	};

	/** Trésorerie de test : Crédits seulement, idempotente sur l'identifiant. */
	struct FakeTreasury final : IHqTreasury
	{
		Amount Credits = 0;
		std::map<uint64_t, TxStatus> Seen;
		int Debits = 0;

		TxStatus Charge(const CommandId& Id, BuildKind, const CurrencyAmounts& Cost, GameTimeMs) override
		{
			const auto It = Seen.find(Id.Key());
			if (It != Seen.end()) return It->second;
			TxStatus S = TxStatus::Accepted;
			if (Credits < Cost[Currency::Credits]) S = TxStatus::InsufficientFunds;
			else
			{
				Credits -= Cost[Currency::Credits];
				++Debits;
			}
			Seen[Id.Key()] = S;
			return S;
		}
	};

	struct Recorder final : IHqEventSink
	{
		std::vector<HqEvent> Events;
		void OnHqEvent(const HqEvent& E) override { Events.push_back(E); }
		int Count(HqEventType T) const
		{
			int N = 0;
			for (const HqEvent& E : Events) N += E.Type == T ? 1 : 0;
			return N;
		}
		const HqEvent* Last(HqEventType T) const
		{
			for (size_t I = Events.size(); I-- > 0;) if (Events[I].Type == T) return &Events[I];
			return nullptr;
		}
		uint64_t Hash() const
		{
			uint64_t H = kFnvOffset;
			for (const HqEvent& E : Events)
			{
				H = HashU64(H, static_cast<uint64_t>(E.Type));
				H = HashU64(H, E.Player);
				H = HashU64(H, static_cast<uint64_t>(E.TimeMs));
				H = HashU64(H, static_cast<uint64_t>(E.Value));
				H = HashU64(H, E.Ref);
			}
			return H;
		}
	};

	/** Une tuile de masque, alignée sur le repère local d'un point. */
	struct FakeTiles final : IMaskTiles
	{
		MaskTileFrame Frame;
		std::vector<uint8_t> Texels;
		bool bLoaded = true;

		FakeTiles(const Vec3d& Center, double HalfM, double TexelM)
		{
			Vec3d E, N, U;
			LocalFrameAt(Center, E, N, U);
			Frame.Tile = 1;
			Frame.East = E;
			Frame.North = N;
			Frame.Up = U;
			Frame.TexelSizeM = TexelM;
			Frame.TexelsPerSide = static_cast<uint32_t>(std::lround(2.0 * HalfM / TexelM));
			Frame.Origin = Vec3d{ Center.X - HalfM * (E.X + N.X), Center.Y - HalfM * (E.Y + N.Y), Center.Z - HalfM * (E.Z + N.Z) };
			Texels.assign(static_cast<size_t>(Frame.TexelsPerSide) * Frame.TexelsPerSide, 0);
		}
		void Fill(uint32_t X0, uint32_t X1, uint8_t V)
		{
			for (uint32_t Y = 0; Y < Frame.TexelsPerSide; ++Y)
				for (uint32_t X = X0; X < X1 && X < Frame.TexelsPerSide; ++X) Texels[size_t(Y) * Frame.TexelsPerSide + X] = V;
		}
		void TilesNear(const Vec3d&, double, std::vector<MaskTileId>& Out) const override
		{
			Out.clear();
			if (bLoaded) Out.push_back(1);
		}
		bool GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const override
		{
			if (Tile != 1) return false;
			Out = Frame;
			return true;
		}
		uint32_t TileRevision(MaskTileId) const override { return 1; }
		bool CopyTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint8_t* Out) const override
		{
			if (Tile != 1 || X0 + W > Frame.TexelsPerSide || Y0 + H > Frame.TexelsPerSide) return false;
			for (uint32_t Y = 0; Y < H; ++Y)
				for (uint32_t X = 0; X < W; ++X) Out[Y * W + X] = Texels[size_t(Y0 + Y) * Frame.TexelsPerSide + X0 + X];
			return true;
		}
		bool ExportTile(MaskTileId, std::vector<uint8_t>&) const override { return false; }
		bool ImportTile(const std::vector<uint8_t>&) override { return false; }
	};

	const Vec3d& Apollo11()
	{
		static const Vec3d P = FromLatLonHeight(0.67416, 23.47314, 0.0);
		return P;
	}

	const SlotDef& SlotByKey(const HqData& D, const char* Key)
	{
		const SlotDef* S = D.FindSlot(KeyToId(Key));
		if (!S)
		{
			std::printf("emplacement introuvable : %s\n", Key);
			static SlotDef Empty;
			return Empty;
		}
		return *S;
	}

	const ModuleRecord& RecordOf(const HqSite& Site, const char* SlotKey)
	{
		for (const ModuleRecord& R : Site.Modules) if (R.Slot == KeyToId(SlotKey)) return R;
		static ModuleRecord Empty;
		return Empty;
	}

	/** Point à Dist mètres à l'est de l'origine du QG. */
	Vec3d EastOf(const HqAuthority& Hq, const HqSite& Site, double DistM)
	{
		return Hq.LocalToWorld(Site, static_cast<int32_t>(DistM * 100.0), 0);
	}

	// ------------------------------------------------------------------------

	void TestData(const HqData& D, const std::string& Text)
	{
		Check(D.HqKeyText == "qg_tranquillite", "clé du QG");
		Check(D.Slots.size() == 11 && D.Pads.size() == 3 && D.Capsules.size() == 4, "nombre d'emplacements, d'aires et de capsules");
		int Initial = 0;
		for (const SlotDef& S : D.Slots) Initial += S.bInitial ? 1 : 0;
		Check(Initial == 4, "4 emplacements à l'atterrissage (capsule de l'équipe, pylône, trémie, pas de tir)");
		Check(D.FindModule(KeyToId("vestiaire")) && D.FindModule(KeyToId("vestiaire"))->Lockers == 16, "le vestiaire ajoute 16 casiers");
		Check(D.LockersPerHq == 16, "16 casiers par QG (annotation d'Adrien)");

		// Chaque outil et machine de la Matrice a sa capsule, et chaque capsule un nœud existant.
		const std::string BalanceText = ReadFile(PAN_BALANCE_DATA);
		Pan::Hq::Json::Value Balance;
		std::string Err;
		Check(Pan::Hq::Json::Parse(BalanceText, Balance, Err), "lecture de Data/Balance/ere0.json", Err);
		const Pan::Hq::Json::Value* Matrix = Balance.Find("matrix");
		Check(Matrix && Matrix->IsArray(), "matrice dans ere0.json");
		std::set<std::string> NodeKeys;
		int Delivered = 0;
		if (Matrix)
		{
			for (const auto& Node : Matrix->Items)
			{
				const auto* Key = Node.Find("key");
				const auto* Effects = Node.Find("effects");
				if (!Key || !Effects) continue;
				NodeKeys.insert(Key->Text);
				bool bUnlock = false;
				for (const auto& E : Effects->Items)
				{
					const auto* Kind = E.Find("kind");
					const auto* Machine = E.Find("machine");
					// Les fusées (lot E0-17) se dressent au pas de tir : pas de capsule.
					const bool bRocket = Machine && Machine->Text.rfind("fusee_", 0) == 0;
					bUnlock = bUnlock || (Kind && (Kind->Text == "unlock_tool" || (Kind->Text == "unlock_machine" && !bRocket)));
				}
				if (bUnlock)
				{
					++Delivered;
					Check(D.FindCapsule(KeyToId(Key->Text.c_str())) != nullptr, "capsule pour l'outil ou la machine", Key->Text);
				}
			}
		}
		Check(Delivered == 4, "4 outils ou machines débloqués dans la Matrice de l'ère 0");
		for (const CapsuleDef& C : D.Capsules) Check(NodeKeys.count(C.NodeKey) == 1, "capsule d'un nœud connu", C.NodeKey);

		// Fichiers abîmés : chaque erreur est trouvée et dite en français.
		struct Bad { const char* From; const char* To; const char* Expect; };
		const Bad Cases[] = {
			{ "\"module\": \"hall\", \"est_cm\": -1500, \"nord_cm\": -500", "\"module\": \"hall\", \"est_cm\": -1500, \"nord_cm\": -1500", "chevauchent" },
			{ "\"etape_min\": 1 }", "\"etape_min\": 2 }", "dès l'atterrissage" },
			{ "{ \"noeud\": \"autolaveuse\", \"module\": \"garage\" }", "{ \"noeud\": \"balayette\", \"module\": \"garage\" }", "deux capsules" },
			{ "\"est_cm\": 2400, \"nord_cm\": -400", "\"est_cm\": 3800, \"nord_cm\": -400", "40 m" },
			{ "\"module\": \"atelier\", \"est_cm\"", "\"module\": \"cuisine\", \"est_cm\"", "module inconnu" },
			{ "\"duree_ms\": 20000", "\"duree_ms\": 20000.5", "entier" },
			{ "\"vestiaire\": { \"etape\": 1, \"casiers\": 16 }", "\"vestiaire\": { \"etape\": 1 }", "vestiaire" },
			{ "{ \"cle\": \"pylone\", \"module\": \"pylone\", \"est_cm\": 300", "{ \"cle\": \"pylone\", \"module\": \"hall\", \"est_cm\": 300", "initial" },
		};
		for (const Bad& B : Cases)
		{
			HqData Broken;
			std::string Why;
			const bool bOk = LoadHqData(Replace(Text, B.From, B.To), Broken, Why);
			Check(!bOk && Why.find(B.Expect) != std::string::npos, "fichier abîmé refusé avec la bonne raison", std::string(B.Expect) + " / " + Why);
		}
	}

	void TestProbe()
	{
		const Vec3d C = Apollo11();
		FakeTiles Tiles(C, 16.0, 0.04);
		MaskFootprintProbe Probe(Tiles);
		Check(Probe.CleanPermil(C, 5.0) == 0, "sol sale : 0 ‰");
		Tiles.Fill(0, Tiles.Frame.TexelsPerSide, 255);
		Check(Probe.CleanPermil(C, 5.0) == 1000, "sol propre : 1000 ‰");
		Tiles.Fill(0, Tiles.Frame.TexelsPerSide, 0);
		Tiles.Fill(0, Tiles.Frame.TexelsPerSide / 2, 255);  // moitié ouest propre
		const Permil Half = Probe.CleanPermil(C, 5.0);
		Check(Half > 470 && Half < 530, "moitié propre : ~500 ‰", std::to_string(Half));
		Tiles.Fill(0, Tiles.Frame.TexelsPerSide, 191);
		Check(Probe.CleanPermil(C, 5.0) == 0, "texel sous le seuil (191 < 192) : sale");
		Tiles.Fill(0, Tiles.Frame.TexelsPerSide, 192);
		Check(Probe.CleanPermil(C, 5.0) == 1000, "texel au seuil (192) : propre");
		// Disque qui déborde de la tuile : la partie sans masque compte comme sale.
		Vec3d E, N, U;
		LocalFrameAt(C, E, N, U);
		const Vec3d Edge{ C.X + 16.0 * E.X, C.Y + 16.0 * E.Y, C.Z + 16.0 * E.Z };
		const Permil Out = Probe.CleanPermil(Edge, 5.0);
		Check(Out > 470 && Out < 530, "disque à cheval sur le bord de la tuile : ~500 ‰", std::to_string(Out));
		Tiles.bLoaded = false;
		Check(Probe.CleanPermil(C, 5.0) == 0, "aucune tuile chargée : on ne bâtit pas");
	}

	struct Run
	{
		uint64_t StateHash = 0;
		uint64_t EventHash = 0;
	};

	/** Partie type de l'ère 0, du premier achat au garage, avec un dépôt avancé
	 *  et un vestiaire. Renvoie les empreintes ; vérifie en route si bChecks. */
	Run Scenario(const HqData& D, bool bChecks)
	{
		auto C = [bChecks](bool bOk, const char* What, const std::string& Detail = std::string()) {
			if (bChecks) Check(bOk, What, Detail);
		};
		Recorder Rec;
		HqAuthority Hq(D, &Rec);
		FakeProbe Probe;
		FakeTreasury Bank;
		Probe.Default = 0;

		const DepotId MainDepot = KeyToId("depot_tranquillite");
		const HqId Id = Hq.AddHq(D.HqKeyText, Apollo11(), MainDepot, 0);
		C(Id == KeyToId("qg_tranquillite"), "QG fondé");
		C(Hq.AddHq(D.HqKeyText, Apollo11(), MainDepot, 0) == 0, "même QG refusé");
		// Les QG vivent dans un vecteur : relire après chaque AddHq.
		const HqSite* SiteP = &Hq.Sites().front();
		C(SiteP->Stage == HqStage::Landing && Rec.Count(HqEventType::StageReached) == 1, "état 1, Atterrissage, annoncé");
		C(RecordOf((*SiteP), "capsule_equipe").State == ModuleState::Built && RecordOf((*SiteP), "pas_de_tir").State == ModuleState::Built, "modules de l'atterrissage posés");
		C(RecordOf((*SiteP), "hall").State == ModuleState::Planned, "hall pas encore là");
		C(!Hq.HasNightLights(*SiteP) && !Hq.HasVisibleLockers(*SiteP), "ni lumières ni casiers à l'atterrissage");

		// Quatre joueurs arrivent : un casier chacun, au QG.
		for (PlayerId P = 1; P <= 4; ++P)
		{
			const HomeResult H = Hq.OnPlayerJoined(P, 1000);
			C(H.Status == HomeStatus::Accepted && H.Hq == Id && H.Number == P, "casier attribué à l'arrivée", std::to_string(P));
		}
		C(Hq.OnPlayerJoined(2, 1500).Status == HomeStatus::AlreadyHome, "un joueur qui revient garde son casier");

		// Balise avant le milieu de l'ère : refusée.
		BeaconRequest Early{ CommandId{ 1, 1 }, EastOf(Hq, (*SiteP), 400.0), 2000 };
		C(Hq.PlaceBeacon(Early, Probe, Bank).Status == BuildStatus::Locked, "pas de dépôt avancé à l'atterrissage");

		// Achat de la balayette par le joueur 1 à 5 min : capsule.
		const MatrixNodeId Balayette = KeyToId("balayette");
		C(!Hq.IsNodeDelivered(Balayette), "balayette pas encore livrée");
		C(Hq.IsNodeDelivered(KeyToId("balayette_poils_1")), "amélioration sans capsule : immédiate");
		const uint32_t Cap1 = Hq.OnMatrixPurchase(Balayette, 1, 300000);
		C(Cap1 == 1 && Hq.OnMatrixPurchase(Balayette, 1, 300100) == 1, "une seule capsule par nœud");
		C(Hq.OnMatrixPurchase(KeyToId("balayette_poils_1"), 1, 300200) == 0, "pas de capsule pour une amélioration");
		const Capsule& K1 = Hq.Capsules()[0];
		C(K1.State == CapsuleState::Descending && K1.Pad == KeyToId("aire_1") && K1.LandMs == 320000, "capsule en descente vers l'aire 1, 20 s");
		C(RecordOf((*SiteP), "hall").State == ModuleState::Reserved, "contour fantôme du hall dès l'achat");
		C(std::fabs(Hq.CapsuleAltitudeM(K1, 300000) - 3000.0) < 1e-9 && std::fabs(Hq.CapsuleAltitudeM(K1, 310000) - 750.0) < 1e-9 && Hq.CapsuleAltitudeM(K1, 320000) == 0.0,
			"altitude : 3 000 m, puis 750 m à mi-chemin, 0 au contact");

		Hq.Tick(319999, Probe);
		C(!Hq.IsNodeDelivered(Balayette), "pas livrée avant le contact");
		// Le joueur 2 achète la suite pendant que la coque occupe l'aire 1 : la capsule attend.
		Hq.Tick(320000, Probe);
		C(Hq.IsNodeDelivered(Balayette) && Rec.Count(HqEventType::NodeDelivered) == 1, "balayette livrée au contact");
		C(K1.State == CapsuleState::Landed && Rec.Count(HqEventType::SlotNeedsCleaning) == 1, "emplacement du hall sale : la coque attend, demande de nettoyage");
		const HqEvent* Ask = Rec.Last(HqEventType::SlotNeedsCleaning);
		C(Ask && Ask->Ref == KeyToId("hall") && Ask->bHasWhere, "demande de nettoyage localisée sur le hall");
		for (GameTimeMs T = 321000; T <= 330000; T += 1000) Hq.Tick(T, Probe);
		C(Rec.Count(HqEventType::SlotNeedsCleaning) == 1, "une seule demande de nettoyage");

		const uint32_t Cap2 = Hq.OnMatrixPurchase(KeyToId("balai_brosse"), 2, 900000);
		C(Cap2 == 2 && Hq.Capsules()[1].State == CapsuleState::Queued && Rec.Count(HqEventType::CapsuleQueued) == 1, "aire occupée, autres aires pas encore bâties : capsule en attente");

		// Les joueurs nettoient l'emplacement du hall (à 74,9 % : pas encore).
		const Vec3d HallAt = Hq.SlotWorld((*SiteP), SlotByKey(D, "hall"));
		Probe.Set(HallAt, 749);
		Hq.Tick(901000, Probe);
		C(RecordOf((*SiteP), "hall").State == ModuleState::Reserved && RecordOf((*SiteP), "hall").LastCleanPermil == 749, "74,9 % : on attend 75 %");
		Probe.Set(HallAt, 750);
		Hq.Tick(902000, Probe);
		C(RecordOf((*SiteP), "hall").State == ModuleState::Built && RecordOf((*SiteP), "hall").By == 1, "hall construit, plaque au nom de l'acheteur");
		C(SiteP->Stage == HqStage::Prefab, "état 2, Préfabriqué");
		C(Hq.Capsules()[1].State == CapsuleState::Descending && Hq.Capsules()[1].Pad == KeyToId("aire_1"), "l'aire libérée, la capsule en attente part");

		// Salle du globe : emplacement déjà propre, construite au contact.
		Probe.Set(Hq.SlotWorld((*SiteP), SlotByKey(D, "salle_du_globe")), 1000);
		Hq.Tick(922000, Probe);
		C(RecordOf((*SiteP), "salle_du_globe").State == ModuleState::Built && SiteP->Stage == HqStage::Base, "état 3, Base, au contact de la capsule");
		C(Hq.HasNightLights(*SiteP) && Hq.HasVisibleLockers(*SiteP), "lumières la nuit et casiers visibles");

		// Dépôt avancé (coût : Data/Balance/hub_ere0.json, repris dans Data/Hq/, lot E0-17).
		const Amount DepotCost = D.DepotCost[Currency::Credits];
		Bank.Credits = DepotCost + 700;
		BeaconRequest TooClose{ CommandId{ 3, 1 }, EastOf(Hq, (*SiteP), 150.0), 1000000 };
		const BuildResult R1 = Hq.PlaceBeacon(TooClose, Probe, Bank);
		C(R1.Status == BuildStatus::TooClose && std::fabs(R1.NearestM - 150.0) < 0.01, "balise à 150 m du QG : trop près", std::to_string(R1.NearestM));
		const Vec3d Far = EastOf(Hq, (*SiteP), 400.0);
		BeaconRequest Dirty{ CommandId{ 3, 2 }, Far, 1001000 };
		C(Hq.PlaceBeacon(Dirty, Probe, Bank).Status == BuildStatus::NotClean && Bank.Debits == 0, "balise sur du sale : refusée sans débit");
		Probe.Set(Far, 800);
		Bank.Credits = 100;
		BeaconRequest Poor{ CommandId{ 3, 3 }, Far, 1002000 };
		const BuildResult R3 = Hq.PlaceBeacon(Poor, Probe, Bank);
		C(R3.Status == BuildStatus::Refused && R3.Tx == TxStatus::InsufficientFunds, "pas assez de Crédits : refusée");
		Bank.Credits = DepotCost + 700;
		BeaconRequest Good{ CommandId{ 3, 4 }, Far, 1003000 };
		const BuildResult R4 = Hq.PlaceBeacon(Good, Probe, Bank);
		C(R4.IsAccepted() && R4.DepotRank == 1 && R4.Depot == ForwardDepotId(1) && Bank.Credits == 700, "balise acceptée, son coût débité");
		const BuildResult R4b = Hq.PlaceBeacon(Good, Probe, Bank);
		C(R4b.bReplayed && R4b.IsAccepted() && R4b.Capsule == R4.Capsule && Bank.Credits == 700 && Hq.ForwardDepots().size() == 1, "commande rejouée : même résultat, aucun second débit");
		BeaconRequest Twin{ CommandId{ 4, 1 }, EastOf(Hq, (*SiteP), 550.0), 1003500 };
		C(Hq.PlaceBeacon(Twin, Probe, Bank).Status == BuildStatus::TooClose, "deuxième balise à 150 m du premier dépôt : trop près");
		std::vector<SalePoint> Points;
		Hq.GetSalePoints(Points);
		C(Points.size() == 1 && Points[0].bHq && Points[0].Depot == MainDepot, "dépôt avancé pas encore ouvert pendant la descente");
		Hq.Tick(1023000, Probe);
		Hq.GetSalePoints(Points);
		C(Points.size() == 2 && !Points[1].bHq && Points[1].Depot == ForwardDepotId(1) && Hq.ForwardDepots()[0].bOpen, "dépôt avancé ouvert au contact");
		C(Hq.ForwardDepots()[0].FoundedBy == 3 && Rec.Count(HqEventType::ForwardDepotOpened) == 1, "dépôt fondé par le joueur 3");

		// Casiers : 16 places, le 17e attend, un vestiaire les accueille.
		for (PlayerId P = 5; P <= 16; ++P) Hq.OnPlayerJoined(P, 1100000);
		C(Hq.LockersUsed(Id) == 16 && Hq.LockerCapacity(Id) == 16, "16 casiers pleins");
		const HomeResult Late = Hq.OnPlayerJoined(17, 1100000);
		C(Late.Status == HomeStatus::Full && Hq.WaitingPlayers().size() == 1, "17e joueur : « Votre agence est complète. »");
		C(Hq.ChooseHome(17, Id, 1100500).Status == HomeStatus::Full && Hq.ChooseHome(17, Id, 1100500).Suggested == 0, "aucun autre QG à proposer");
		Bank.Credits = D.ChangingCost[Currency::Credits] + 500;
		const BuildResult V = Hq.BuyChanging(ChangingRequest{ CommandId{ 1, 2 }, Id, 1101000 }, Bank);
		C(V.IsAccepted() && Bank.Credits == 500, "vestiaire acheté, son coût débité");
		C(Hq.BuyChanging(ChangingRequest{ CommandId{ 1, 3 }, KeyToId("qg_inconnu"), 1101000 }, Bank).Status == BuildStatus::UnknownHq, "vestiaire pour un QG inconnu");
		Probe.Set(Hq.SlotWorld((*SiteP), SlotByKey(D, "vestiaire_1")), 900);
		Hq.Tick(1121000, Probe);
		C(RecordOf((*SiteP), "vestiaire_1").State == ModuleState::Built && Hq.LockerCapacity(Id) == 32, "vestiaire construit : 32 casiers");
		C(Hq.WaitingPlayers().empty() && Hq.LockerOf(17) && Hq.LockerOf(17)->Number == 17, "le joueur en attente reçoit le casier 17");
		C(SiteP->Stage == HqStage::Base, "le vestiaire ne change pas l'état du QG");

		// Second QG (ère 1 : un dépôt bien desservi peut le devenir), pour le choix d'attache.
		const Vec3d Second = EastOf(Hq, (*SiteP), 3000.0);
		const HqId Id2 = Hq.AddHq("qg_second", Second, KeyToId("depot_second"), 1200000);
		SiteP = Hq.FindHq(Id);
		const HomeResult Move = Hq.ChooseHome(5, Id2, 1200100);
		C(Move.Status == HomeStatus::Accepted && Move.Number == 1 && Hq.LockersUsed(Id) == 16, "le joueur 5 change d'agence, son ancien casier se libère");
		C(Hq.ChooseHome(5, Id2, 1200200).Status == HomeStatus::AlreadyHome, "déjà dans cette agence");
		C(Hq.ChooseHome(5, KeyToId("qg_inconnu"), 1200200).Status == HomeStatus::UnknownHq, "agence inconnue");

		// Fin de l'ère 0 : aspirateur (atelier), puis autolaveuse (garage, état 4).
		Probe.Set(Hq.SlotWorld((*SiteP), SlotByKey(D, "atelier")), 1000);
		Hq.OnMatrixPurchase(KeyToId("aspirateur_dorsal"), 4, 2000000);
		const uint32_t Last = Hq.OnMatrixPurchase(KeyToId("autolaveuse"), 2, 2000500);
		C(Hq.Capsules()[Last - 1].Pad == KeyToId("aire_2"), "aires 2 et 3 ouvertes en Base : pas d'attente");
		Hq.Tick(2021000, Probe);
		C(RecordOf((*SiteP), "atelier").State == ModuleState::Built, "atelier construit");
		C(RecordOf((*SiteP), "garage").State == ModuleState::Reserved && SiteP->Stage == HqStage::Base, "garage sale : l'autolaveuse est livrée, sa coque attend");
		C(Hq.IsNodeDelivered(KeyToId("autolaveuse")), "autolaveuse livrée au contact");
		Probe.Set(Hq.SlotWorld((*SiteP), SlotByKey(D, "garage")), 1000);
		Hq.Tick(2100000, Probe);
		C(SiteP->Stage == HqStage::Headquarters && Rec.Last(HqEventType::StageReached)->Value == 4, "état 4, QG");
		C(Hq.TeamStage() == HqStage::Headquarters, "état de l'équipe");

		Run Out;
		Out.StateHash = Hq.StateHash();
		Out.EventHash = Rec.Hash();

		// Instantané : un client qui l'applique a le même état.
		std::vector<uint8_t> Snap;
		Hq.WriteSnapshot(Snap);
		HqAuthority Client(D, nullptr);
		C(Client.ApplySnapshot(Snap) && Client.StateHash() == Out.StateHash, "instantané appliqué : même empreinte");
		C(Client.Sites().size() == 2 && Client.LockerOf(17) && Client.IsNodeDelivered(KeyToId("autolaveuse")) && Client.ForwardDepots().size() == 1,
			"le client voit QG, casiers, livraisons et dépôts");
		std::vector<uint8_t> Cut(Snap.begin(), Snap.end() - 3);
		std::vector<uint8_t> Bad = Snap;
		Bad[8] = 0xFF;  // nombre de QG absurde
		HqAuthority Fresh(D, nullptr);
		C(!Fresh.ApplySnapshot(Cut) && !Fresh.ApplySnapshot(Bad) && Fresh.Sites().empty(), "instantané abîmé refusé, état inchangé");
		C(!Client.ApplySnapshot(Cut) && Client.StateHash() == Out.StateHash, "un instantané refusé ne touche pas à l'état");
		return Out;
	}

	void TestToolOnPurchase(const HqData& D)
	{
		HqData Instant = D;
		Instant.bToolOnLanding = false;
		HqAuthority Hq(Instant, nullptr);
		Hq.AddHq(Instant.HqKeyText, Apollo11(), 1, 0);
		Hq.OnMatrixPurchase(KeyToId("balayette"), 1, 1000);
		Check(Hq.IsNodeDelivered(KeyToId("balayette")), "réglage « outil à l'achat » : utilisable tout de suite");
		Check(Hq.Capsules().size() == 1, "la capsule descend quand même (spectacle)");
	}

	void TestEventNames()
	{
		std::set<std::string> Names;
		for (int I = 1; I <= kNumHqEventTypes; ++I)
		{
			const char* N = HqEventName(static_cast<HqEventType>(I));
			Check(N != nullptr, "nom d'événement");
			if (N) Names.insert(N);
		}
		Check(Names.size() == size_t(kNumHqEventTypes), "noms d'événements uniques");
		// Contrat 6, v1.2 (lot E0-22) : chaque événement du QG y est, au rang 89 + type,
		// sous le même nom, et aucun autre événement du contrat ne porte un de ces noms.
		for (int I = 1; I <= kNumHqEventTypes; ++I)
		{
			const HqEventType T = static_cast<HqEventType>(I);
			const GameEventInfo* Info = FindGameEventInfo(static_cast<GameEventType>(89 + I));
			Check(Info != nullptr && HqEventName(T) && std::string(Info->Name) == HqEventName(T), "événement du QG au contrat 6", HqEventName(T));
			Check(Info != nullptr && Info->Scope == EventScope::Host, "événement du QG de portée hôte", HqEventName(T));
			HqEvent E;
			E.Type = T;
			E.Player = 3;
			E.TimeMs = 1234;
			E.Value = -7;
			E.Ref = 0xABCDEFull;
			const GameEvent G = HqEventToGameEvent(E);
			Check(Info != nullptr && G.Type == Info->Type && G.Player == 3 && G.TimeMs == 1234 && G.Value == -7 && G.Ref == 0xABCDEFull, "relais d'un événement du QG");
		}
		for (const GameEventInfo& Info : kGameEventInfos)
		{
			const int V = static_cast<int>(Info.Type);
			Check(Names.count(Info.Name) == 0 || (V >= 90 && V <= 89 + kNumHqEventTypes), "aucun autre événement du contrat 6 ne prend un nom du QG", Info.Name);
		}
		Check(HqEventToGameEvent(HqEvent()).Type == GameEventType::None, "événement inconnu non relayé");
		// Contrat 5, v1.2 : les bâtiments du QG sont ceux de kEra0BuildKeys.
		Check(kNumEra0Builds == 2 && std::string(BuildKindKey(BuildKind::ForwardDepot)) == kEra0BuildKeys[0]
			&& std::string(BuildKindKey(BuildKind::Changing)) == kEra0BuildKeys[1], "clés des bâtiments = kEra0BuildKeys");
		Check(ForwardDepotId(1) != ForwardDepotId(2) && ForwardDepotId(1) == KeyToId("depot_avance_1"), "identifiants des dépôts avancés");
	}
}

int main()
{
	const std::string Text = ReadFile(PAN_HQ_DATA);
	Check(!Text.empty(), "lecture de " PAN_HQ_DATA);
	HqData D;
	std::string Err;
	const bool bLoaded = LoadHqData(Text, D, Err);
	Check(bLoaded, "chargement des données du QG", Err);
	if (!bLoaded)
	{
		std::printf("%d vérifications, %d échecs\n", Checks, Failures);
		return 1;
	}

	TestData(D, Text);
	TestProbe();
	TestToolOnPurchase(D);
	TestEventNames();
	const Run A = Scenario(D, true);
	const Run B = Scenario(D, false);
	Check(A.StateHash == B.StateHash && A.EventHash == B.EventHash, "deux parties identiques : mêmes empreintes");

	std::printf("EMPREINTE etat=%s\n", Hex(A.StateHash).c_str());
	std::printf("EMPREINTE evenements=%s\n", Hex(A.EventHash).c_str());
#ifndef PAN_SKIP_REFERENCE_HASH
	// Références mesurées sous g++ 13 et clang 18 (voir tools/hq/empreintes_reference.json).
	const char* const kStateRef = "d5a3c6b300039807";
	const char* const kEventRef = "6e15e176fb7f5b38";
	Check(Hex(A.StateHash) == kStateRef, "empreinte de l'état = référence", Hex(A.StateHash));
	Check(Hex(A.EventHash) == kEventRef, "empreinte des événements = référence", Hex(A.EventHash));
#endif
	std::printf("%d vérifications, %d échecs\n", Checks, Failures);
	if (Failures == 0) std::printf("OK\n");
	return Failures == 0 ? 0 : 1;
}
