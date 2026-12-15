// Pansélinos - Visière (lot E0-7) : partie de l'ère 0 rejouée sur les vrais cœurs.
//
//   visiere_scenario <Data/Balance/ere0.json> <Data/Narrative/textes_fr.csv> <Data/Heritage/textes_fr.json>
//                    [--narratif Data/Narrative/ere0.json] [--trames sortie.json]
//
// Quatre joueurs-robots nettoient, vident leur réserve au dépôt et vendent ; le
// joueur 1 achète par la visière (touche, puis « Acheter ») ce qu'elle conseille ;
// il va scanner la Base Tranquillité quand l'objectif le demande. Les cœurs sont
// ceux des lots : économie (E0-4) sur Data/Balance/ere0.json (E0-5), P.É.N.É.L.O.P.E.
// et objectifs (E0-6), patrimoine (E0-8). Ce n'est pas un outil d'équilibrage
// (voir tools/progsim/, E0-5) : les robots sont simples, les durées approchées.
//
// Vérifie à chaque seconde : aucune clé de texte manquante, l'objectif courant
// toujours affiché pendant la chaîne, une seule aide de touche, au plus 3
// messages courts ; à chaque achat : 3 actions au plus depuis la visière ;
// à la fin : autolaveuse débloquée et chaîne d'objectifs terminée.
// Avec --trames, écrit quelques trames rendues (texte et tons) pour la maquette
// (tools/ui/maquette.py).
//
// Avec --hub (lot E0-20) : la visière du hub. Boussole (regard vers où va le
// joueur 1), QG au dépôt, mur d'équipement à 3 m de la trémie : le joueur 1
// n'achète qu'au mur, quand il revient vider sa réserve (E, puis « Acheter »),
// et l'objectif doit toujours avoir un repère, texte ou boussole.
#include "visor_test_support.h"

#include "Heritage/PanHeritageCatalog.h"
#include "Narrative/PanNarrativeData.h"
#include "Narrative/PanNarrativeDirector.h"
#include "UI/PanVisorNarrative.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{
	namespace Ct = Pan::Contracts;
	namespace Vz = Pan::Visor;
	namespace Nr = Pan::Narrative;
	using namespace VisorTest;

	int Failures = 0;

	void Fail(const std::string& What)
	{
		if (Failures < 30) std::printf("ÉCHEC : %s\n", What.c_str());
		++Failures;
	}

	std::string Clock(Ct::GameTimeMs Ms)
	{
		char Buf[32];
		const long long S = Ms / 1000;
		std::snprintf(Buf, sizeof(Buf), "%lld:%02lld:%02lld", S / 3600, (S / 60) % 60, S % 60);
		return Buf;
	}

	Ct::Vec3d Offset(const Ct::Vec3d& From, double EastM, double NorthM)
	{
		Ct::Vec3d E, N, U;
		Ct::LocalFrameAt(From, E, N, U);
		return { From.X + EastM * E.X + NorthM * N.X, From.Y + EastM * E.Y + NorthM * N.Y, From.Z + EastM * E.Z + NorthM * N.Z };
	}

	/** Enregistre les événements publiés pendant qu'on itère (le bus est synchrone). */
	struct Recorder final : Ct::IGameEventSink
	{
		std::vector<Ct::GameEvent> Events;
		void OnGameEvent(const Ct::GameEvent& E) override { Events.push_back(E); }
	};

	struct Bot
	{
		Ct::PlayerId Player = 0;
		Ct::MassG ReserveG = 0;
		int64_t DustMilliG = 0;      // reste de poussière en mg
		Ct::AreaCm2 CleanedCm2 = 0;
		int64_t AreaRemainderMm2 = 0;
		int TravelS = 0;             // > 0 : en route vers le dépôt et retour
		Ct::ToolId Tool = Ct::ToolId::Toothbrush;
	};

	// --- Écriture des trames (JSON) ---------------------------------------------

	std::string Escape(const std::string& S)
	{
		std::string O = "\"";
		for (char C : S)
		{
			if (C == '"' || C == '\\') { O += '\\'; O += C; }
			else if (C == '\n') O += "\\n";
			else O += C;
		}
		return O + "\"";
	}

	const char* ToneName(Vz::Tone T)
	{
		switch (T)
		{
		case Vz::Tone::Dim: return "dim";
		case Vz::Tone::Good: return "bon";
		case Vz::Tone::Warning: return "alerte";
		case Vz::Tone::Heritage: return "patrimoine";
		case Vz::Tone::Accent: return "accent";
		default: return "normal";
		}
	}

	std::string FrameJson(const std::string& Name, const Vz::VisorFrame& F, const TableResolver& R)
	{
		const Vz::UiStrings& S = Vz::UiStrings::French();
		auto T = [&](const Vz::VisorText& X) { return Escape(Vz::Render(X, S, &R)); };
		std::string J = "{\"nom\":" + Escape(Name) + ",\"temps\":" + Escape(Clock(F.NowMs));
		J += ",\"objectif\":{\"visible\":" + std::string(F.Objective.bVisible ? "true" : "false") + ",\"etiquette\":" + T(F.Objective.Label)
			+ ",\"titre\":" + T(F.Objective.Title) + ",\"progression\":" + T(F.Objective.Progress)
			+ ",\"barre\":" + std::to_string(F.Objective.bProgressBar ? F.Objective.ProgressPermil : -1)
			+ ",\"repere\":" + T(F.Objective.Marker) + ",\"ton_repere\":\"" + ToneName(F.Objective.MarkerTone) + "\""
			+ ",\"repere_monde\":" + std::string(F.Objective.bWorldMarker ? "true" : "false") + ",\"distance\":" + T(F.Objective.MarkerDistance) + "}";
		J += ",\"equipe\":{\"visible\":" + std::string(F.Team.bVisible ? "true" : "false") + ",\"etiquette\":" + T(F.Team.Label)
			+ ",\"debit\":" + T(F.Team.TeamRate) + ",\"vous\":" + T(F.Team.OwnRate) + ",\"total\":" + T(F.Team.TeamTotal)
			+ ",\"cellule\":" + T(F.Team.Cell) + "}";
		J += ",\"outil\":{\"visible\":" + std::string(F.ToolPanel.bVisible ? "true" : "false") + ",\"nom\":" + T(F.ToolPanel.ToolName)
			+ ",\"etiquette\":" + T(F.ToolPanel.Label) + ",\"reserve\":" + T(F.ToolPanel.Reserve)
			+ ",\"barre\":" + std::to_string(F.ToolPanel.ReservePermil) + ",\"ton\":\"" + ToneName(F.ToolPanel.ReserveTone) + "\""
			+ ",\"consigne\":" + T(F.ToolPanel.Hint) + "}";
		J += ",\"portefeuille\":{\"visible\":" + std::string(F.Wallet.bVisible ? "true" : "false") + ",\"credits\":" + T(F.Wallet.Credits)
			+ ",\"autres\":" + T(F.Wallet.Others) + ",\"prochain\":" + T(F.Wallet.NextPurchase) + ",\"ton\":\"" + ToneName(F.Wallet.NextTone) + "\"}";
		J += ",\"bandeau_patrimoine\":" + (F.HeritageBanner.bVisible ? T(F.HeritageBanner.Text) : std::string("\"\""));
		J += ",\"bandeau_fin\":" + (F.EndBanner.bVisible ? T(F.EndBanner.Text) : std::string("\"\""));
		J += ",\"sous_titre\":{\"visible\":" + std::string(F.Line.bVisible ? "true" : "false") + ",\"qui\":" + T(F.Line.Speaker) + ",\"texte\":" + T(F.Line.Text) + "}";
		J += ",\"messages\":[";
		for (size_t I = 0; I < F.Toasts.size(); ++I)
		{
			if (I) J += ",";
			J += "{\"texte\":" + T(F.Toasts[I].Text) + ",\"ton\":\"" + ToneName(F.Toasts[I].ToastTone) + "\"}";
		}
		J += "]";
		J += ",\"codex\":{\"visible\":" + std::string(F.Codex.bVisible ? "true" : "false") + ",\"etiquette\":" + T(F.Codex.Label)
			+ ",\"titre\":" + T(F.Codex.Title) + ",\"texte\":" + T(F.Codex.Body) + "}";
		J += ",\"aide\":" + T(F.KeyHint);
		const Vz::MatrixScreen& M = F.Matrix;
		J += ",\"matrice\":{\"ouverte\":" + std::string(M.bOpen ? "true" : "false") + ",\"titre\":" + T(M.Title) + ",\"solde\":" + T(M.Balance)
			+ ",\"legende\":" + T(M.Legend) + ",\"etiquette_outils\":" + T(M.ToolsLabel) + ",\"acheter\":" + T(M.BuyLabel) + ",\"etat_choix\":" + T(M.SelectedStatus)
			+ ",\"achat_possible\":" + std::string(M.bCanBuySelected ? "true" : "false") + ",\"fermer\":" + T(M.CloseHint) + ",\"outils\":[";
		for (size_t I = 0; I < M.Tools.size(); ++I)
		{
			if (I) J += ",";
			J += "{\"nom\":" + T(M.Tools[I].Name) + ",\"debit\":" + T(M.Tools[I].Rate) + ",\"debloque\":" + (M.Tools[I].bUnlocked ? "true" : "false")
				+ ",\"equipe\":" + (M.Tools[I].bEquipped ? "true" : "false") + ",\"action\":" + T(M.Tools[I].Action) + "}";
		}
		J += "],\"lignes\":[";
		for (size_t I = 0; I < M.Rows.size(); ++I)
		{
			const Vz::MatrixRow& Row = M.Rows[I];
			if (I) J += ",";
			J += "{\"nom\":" + T(Row.Name) + ",\"effet\":" + T(Row.Effect) + ",\"cout\":" + T(Row.Cost) + ",\"etat\":" + T(Row.Status)
				+ ",\"ton\":\"" + ToneName(Row.StatusTone) + "\",\"etat_noeud\":" + std::to_string(static_cast<int>(Row.State))
				+ ",\"payable\":" + (Row.bAffordable ? "true" : "false") + ",\"conseille\":" + (Row.bHighlighted ? "true" : "false")
				+ ",\"choisi\":" + (Row.bSelected ? "true" : "false") + "}";
		}
		J += "]}}";
		return J;
	}
}

int main(int Argc, char** Argv)
{
	if (Argc < 4)
	{
		std::fprintf(stderr, "usage : visiere_scenario <ere0.json équilibrage> <textes_fr.csv récit> <textes_fr.json patrimoine> [--narratif ere0.json] [--trames sortie.json]\n");
		return 2;
	}
	std::string NarrativePath;
	std::string FramesPath;
	bool bHub = false;
	for (int I = 4; I < Argc; ++I)
	{
		if (std::strcmp(Argv[I], "--hub") == 0) bHub = true;
		else if (I + 1 < Argc && std::strcmp(Argv[I], "--narratif") == 0) NarrativePath = Argv[++I];
		else if (I + 1 < Argc && std::strcmp(Argv[I], "--trames") == 0) FramesPath = Argv[++I];
	}
	if (NarrativePath.empty())
	{
		// Data/Narrative/ere0.json à côté de la table du récit.
		NarrativePath = Argv[2];
		const size_t Slash = NarrativePath.find_last_of("/\\");
		NarrativePath = (Slash == std::string::npos ? std::string() : NarrativePath.substr(0, Slash + 1)) + "ere0.json";
	}

	// --- Données des lots ---------------------------------------------------
	Pan::Economy::EconomyCatalog Catalog;
	std::string Error;
	if (!LoadEconomy(Argv[1], Catalog, Error))
	{
		std::fprintf(stderr, "équilibrage : %s\n", Error.c_str());
		return 2;
	}
	TableResolver Resolver;
	std::string Text;
	if (!ReadFile(Argv[2], Text) || !ParseStringTableCsv(Text, Resolver.Narrative))
	{
		std::fprintf(stderr, "table du récit illisible : %s\n", Argv[2]);
		return 2;
	}
	if (!ReadFile(Argv[3], Text) || !ParseHeritageTexts(Text, Resolver.Heritage))
	{
		std::fprintf(stderr, "textes du patrimoine illisibles : %s\n", Argv[3]);
		return 2;
	}
	Nr::NarrativeData Narrative;
	if (!ReadFile(NarrativePath, Text) || !Nr::LoadNarrativeData(Text, Narrative, Error))
	{
		std::fprintf(stderr, "récit illisible : %s (%s)\n", NarrativePath.c_str(), Error.c_str());
		return 2;
	}
	const Pan::Heritage::HeritageCatalog Heritage = Pan::Heritage::HeritageCatalog::LoadBuiltIn();
	std::vector<Ct::ForbiddenZone> Zones;
	std::vector<Ct::HeritageSite> Sites;
	std::vector<Ct::HeritageObject> Objects;
	Heritage.GetForbiddenZones(Zones);
	Heritage.GetSites(Sites);
	Heritage.GetObjects(Objects);
	if (Sites.empty() || Zones.empty() || Objects.empty())
	{
		std::fprintf(stderr, "catalogue patrimonial vide\n");
		return 2;
	}
	const Ct::HeritageObject* Lm = &Objects[0];
	for (const Ct::HeritageObject& O : Objects) if (O.Key == "etage_descente") Lm = &O;

	// Lieux (Proposition du scénario) : dépôt à 150 m à l'est du module (comme
	// le propose E0-3), chantier à 300 m à l'ouest.
	const Ct::Vec3d Site = Sites[0].Center;
	const Ct::Vec3d Depot = Offset(Site, 150.0, 0.0);
	const Ct::Vec3d Worksite = Offset(Site, -300.0, 20.0);
	const Ct::Vec3d ScanSpot = Offset(Lm->Where, 0.0, -Zones[0].RadiusM - 4.0);
	const Ct::Vec3d HubWall = Offset(Site, 150.0, 3.0);  // hub : mur d'équipement à 3 m de la trémie

	// --- Partie -------------------------------------------------------------
	Ct::GameEventBus Bus;
	Recorder Log;
	Pan::Economy::EconomyAuthority Economy(Catalog);
	Economy.SetEventSink(&Bus);
	Nr::NarrativeDirector Director(Narrative, Nr::DirectorRole::Authority, 1);
	Director.SetOutput(&Bus);
	Director.SetSites(Sites);
	Director.SetAnchor("depot", Depot);
	Director.SetAnchor("chantier", Worksite);
	Vz::VisorModel Visor(1);
	Visor.SetHeritage(Zones, Sites, Objects);
	Bus.Subscribe(&Director);
	Bus.Subscribe(&Visor);
	Bus.Subscribe(&Log);

	const int64_t DustGPerM2 = 100;   // Data/Balance/ere0.json : surface_density_g_per_m2
	const int64_t EfficiencyPermil = 800;  // part du temps où la tête nettoie vraiment (robots)
	const int DepotTripS = 90;        // aller-retour au dépôt, vidage compris
	std::vector<Bot> Bots(4);
	for (size_t I = 0; I < Bots.size(); ++I) Bots[I].Player = static_cast<Ct::PlayerId>(I + 1);

	uint32_t HostSeq = 1;
	std::map<Ct::PlayerId, uint32_t> TxSeq;
	auto NextSeq = [&TxSeq](Ct::PlayerId P) { return ++TxSeq[P]; };
	auto Publish = [&Bus](Ct::GameEventType Type, Ct::PlayerId P, Ct::GameTimeMs T, int64_t Value, uint64_t Ref)
	{
		Ct::GameEvent E;
		E.Type = Type;
		E.Player = P;
		E.TimeMs = T;
		E.Value = Value;
		E.Ref = Ref;
		Bus.Publish(E);
	};
	(void)HostSeq;

	Publish(Ct::GameEventType::SessionStarted, Ct::kNoPlayer, 0, 0, 42);
	Director.StartChain(0);

	Ct::AreaCm2 TeamCm2 = 0;
	Ct::AreaCm2 CertifiedCm2 = 0;
	const int64_t Milestones[] = { 10, 100, 1000, 10000 };
	size_t NextMilestone = 0;
	bool bFirstM2 = false;
	bool bScanTrip = false;
	int ScanTripS = 0;
	bool bScanned = false;
	int Purchases = 0;
	int MaxActions = 0;
	Ct::GameTimeMs EndMs = -1;
	std::map<std::string, std::string> Frames;
	std::vector<std::string> FrameOrder;
	auto Capture = [&](const std::string& Name)
	{
		if (Frames.count(Name)) return;
		Frames[Name] = FrameJson(Name, Visor.Frame(), Resolver);
		FrameOrder.push_back(Name);
	};

	const Ct::GameTimeMs Limit = 4LL * 3600 * 1000;
	for (Ct::GameTimeMs Now = 1000; Now <= Limit; Now += 1000)
	{
		// --- Robots : nettoyer, remplir, aller au dépôt, vendre ---------------
		for (Bot& B : Bots)
		{
			if (B.Player == 1 && bScanTrip) continue;
			// Arrivées échelonnées (les robots ne vont pas tous au dépôt en même temps).
			if (Now < 5000 + static_cast<Ct::GameTimeMs>(B.Player - 1) * 7000) continue;
			// Meilleur outil débloqué (E0-3 équipe tout seul le nouvel outil).
			Ct::ToolId Best = Ct::ToolId::Toothbrush;
			int64_t BestRate = 0;
			for (Ct::ToolId T : Ct::kEra0Tools)
			{
				if (!Economy.IsToolUnlocked(T)) continue;
				const int64_t R = Economy.GetEffectiveToolSpec(T).ThroughputMm2PerS();
				if (R >= BestRate) { Best = T; BestRate = R; }
			}
			if (Best != B.Tool)
			{
				B.Tool = Best;
				Publish(Ct::GameEventType::ToolEquipped, B.Player, Now, 0, static_cast<uint64_t>(Best));
			}
			const Ct::ToolSpec Spec = Economy.GetEffectiveToolSpec(B.Tool);
			if (B.TravelS > 0)
			{
				if (--B.TravelS == DepotTripS / 2)
				{
					// Au dépôt : vidage et vente (E0-3 puis E0-4).
					Publish(Ct::GameEventType::DepotUnloaded, B.Player, Now, B.ReserveG, 0);
					Ct::TxRequest Sale;
					Sale.Id.Player = B.Player;
					Sale.Id.Seq = NextSeq(B.Player);
					Sale.Kind = Ct::TxKind::Sale;
					Sale.Target = static_cast<uint32_t>(Ct::ProductId::RawDust);
					Sale.Quantity = B.ReserveG;
					Sale.TimeMs = Now;
					if (!Economy.Submit(Sale).IsAccepted()) Fail(Clock(Now) + " : vente refusée");
					B.ReserveG = 0;
				}
				continue;
			}
			const int64_t Mm2 = Spec.ThroughputMm2PerS() * EfficiencyPermil / 1000 + B.AreaRemainderMm2;
			const Ct::AreaCm2 Cm2 = Mm2 / 100;
			B.AreaRemainderMm2 = Mm2 % 100;
			B.CleanedCm2 += Cm2;
			TeamCm2 += Cm2;
			B.DustMilliG += Cm2 * DustGPerM2 * 1000 / Ct::kCm2PerM2;
			B.ReserveG = std::min<Ct::MassG>(Spec.ReserveCapacityG, B.ReserveG + B.DustMilliG / 1000);
			B.DustMilliG %= 1000;
			if (B.ReserveG >= Spec.ReserveCapacityG)
			{
				Publish(Ct::GameEventType::ReserveFull, B.Player, Now, B.ReserveG, static_cast<uint64_t>(B.Tool));
				B.TravelS = DepotTripS;
			}
		}

		// --- Surface et certification (E0-1, hôte) ------------------------------
		if (!bFirstM2 && TeamCm2 >= Ct::kCm2PerM2)
		{
			bFirstM2 = true;
			Publish(Ct::GameEventType::FirstSquareMeter, Ct::kNoPlayer, Now, TeamCm2, 0);
		}
		while (NextMilestone < 4 && TeamCm2 >= Milestones[NextMilestone] * Ct::kCm2PerM2)
		{
			Publish(Ct::GameEventType::CleanedAreaMilestone, Ct::kNoPlayer, Now, TeamCm2, static_cast<uint64_t>(Milestones[NextMilestone]));
			++NextMilestone;
		}
		if (Now % 10000 == 0 && TeamCm2 > CertifiedCm2)
		{
			Economy.CertifyCleanedArea(TeamCm2 - CertifiedCm2, Now);
			CertifiedCm2 = TeamCm2;
		}

		// --- Le joueur 1 va scanner quand l'objectif le demande (E0-8) ----------
		Vz::ObjectiveInput Obj;
		Vz::ObjectiveFromNarrative(Director, Obj);
		if (!bScanned && !bScanTrip && Obj.bValid && Obj.View.TitleKey == "obj_scan_base" && Bots[0].TravelS == 0)
		{
			bScanTrip = true;
			ScanTripS = 150;
		}
		if (bScanTrip && --ScanTripS == 30)
		{
			Ct::TxRequest Scan;
			Scan.Id.Player = 1;
			Scan.Id.Seq = NextSeq(1);
			Scan.Kind = Ct::TxKind::Scan;
			Scan.Target = Lm->Object;
			Scan.Quantity = 1;
			Scan.TimeMs = Now;
			const Ct::TxRecord R = Economy.Submit(Scan);
			if (!R.IsAccepted()) Fail(Clock(Now) + " : scan refusé");
			Publish(Ct::GameEventType::HeritageScanned, 1, Now, R.Delta[Ct::Currency::Heritage], Lm->Object);
			bScanned = true;
		}
		if (bScanTrip && ScanTripS <= 0) bScanTrip = false;

		// --- Position du joueur 1 ------------------------------------------------
		Ct::Vec3d P1 = Worksite;
		if (bScanTrip && ScanTripS <= 60) P1 = ScanSpot;
		else if (bScanTrip) P1 = Offset(Site, -150.0, 0.0);
		else if (Bots[0].TravelS > 0) P1 = Bots[0].TravelS > DepotTripS / 2 + 15 ? Offset(Site, -150.0, 150.0) : Depot;

		// --- Récit (E0-6) -------------------------------------------------------
		Director.SetTeamCleanedCm2(TeamCm2);
		Director.SetLocalPlayerPosition(P1);
		Director.Tick(Now);

		// --- Visière ------------------------------------------------------------
		Vz::VisorInputs In;
		In.NowMs = Now;
		In.bHasPosition = true;
		In.Position = P1;
		Vz::ObjectiveFromNarrative(Director, In.Objective);
		In.bHasLine = Director.GetActiveLine(In.Line);
		In.bHasTool = true;
		const Ct::ToolSpec Spec1 = Economy.GetEffectiveToolSpec(Bots[0].Tool);
		In.Tool.Equipped = Bots[0].Tool;
		In.Tool.ReserveG = Bots[0].ReserveG;
		In.Tool.ReserveCapacityG = Spec1.ReserveCapacityG;
		In.Tool.PlayerCleanedCm2 = Bots[0].CleanedCm2;
		In.bHasTeam = true;
		In.TeamCleanedCm2 = TeamCm2;
		In.NumPlayers = 4;
		In.bHasDepot = true;
		In.Depot = Depot;
		In.bDepotInReach = Ct::DistanceM(P1, Depot) < 4.0;
		FillFromEconomy(Economy, In);
		if (bHub)
		{
			// Le regard suit le chemin : vers le dépôt à l'aller, vers le chantier sinon.
			const Ct::Vec3d Toward = (Bots[0].TravelS > DepotTripS / 2) ? Depot : Worksite;
			In.bHasHeading = true;
			In.HeadingDeg = Ct::DistanceM(P1, Toward) > 1.0 ? Vz::BearingDeg(P1, Toward) : 90.0;
			Vz::CompassMarkerInput HqMark;
			HqMark.Kind = Vz::CompassKind::Hq;
			HqMark.Id = 1;
			HqMark.Where = Depot;
			In.Markers.push_back(HqMark);
			In.bHasWall = true;
			In.Wall = HubWall;
		}
		Visor.Update(In);

		// --- Achats par la visière : touche, « Acheter », touche ----------------
		if (bHub && Ct::DistanceM(P1, Depot) < 1.0 && !Visor.IsMatrixOpen())
		{
			// Hub : au retour à la trémie, un pas vers le mur, E, « Acheter » (tant qu'il y a de quoi).
			for (int Guard = 0; Guard < 4; ++Guard)
			{
				const int Next = Vz::PickNextPurchase(In.Matrix, In.Wallet, In.Objective.bValid ? In.Objective.TargetTool : Ct::ToolId::None,
					In.Objective.bValid ? In.Objective.TargetMachine : Ct::MachineId::None);
				if (Next < 0 || !Vz::IsZero(Vz::Missing(In.Matrix[size_t(Next)].Cost, In.Wallet))) break;
				if (!Visor.OpenAtWall())
				{
					Fail(Clock(Now) + " : mur d'équipement hors de portée depuis la trémie");
					break;
				}
				Visor.Update(In);
				if (Purchases == 0) Capture("matrice_premier_achat");
				Ct::TxRequest Req;
				const uint32_t Seq = NextSeq(1);
				if (!Visor.ConfirmPurchase(Seq, Req))
				{
					Fail(Clock(Now) + " : achat conseillé impossible au mur");
					break;
				}
				MaxActions = std::max(MaxActions, Visor.ActionsSinceOpen());
				if (!Economy.Submit(Req).IsAccepted()) Fail(Clock(Now) + " : achat refusé par l'économie");
				++Purchases;
				FillFromEconomy(Economy, In);
				Visor.CloseMatrix();
				Visor.Update(In);
			}
		}
		if (!bHub && Now % 5000 == 0 && !Visor.IsMatrixOpen())
		{
			const int Next = Vz::PickNextPurchase(In.Matrix, In.Wallet, In.Objective.bValid ? In.Objective.TargetTool : Ct::ToolId::None,
				In.Objective.bValid ? In.Objective.TargetMachine : Ct::MachineId::None);
			if (Next >= 0 && Vz::IsZero(Vz::Missing(In.Matrix[size_t(Next)].Cost, In.Wallet)))
			{
				Visor.ToggleMatrix();
				Visor.Update(In);
				if (Purchases == 0) Capture("matrice_premier_achat");
				Ct::TxRequest Req;
				const uint32_t Seq = NextSeq(1);
				if (!Visor.ConfirmPurchase(Seq, Req))
				{
					Fail(Clock(Now) + " : achat conseillé impossible depuis la visière");
				}
				else
				{
					MaxActions = std::max(MaxActions, Visor.ActionsSinceOpen());
					if (!Economy.Submit(Req).IsAccepted()) Fail(Clock(Now) + " : achat refusé par l'économie");
					++Purchases;
				}
				FillFromEconomy(Economy, In);
				Visor.Update(In);
				Visor.ToggleMatrix();
				Visor.Update(In);
			}
		}

		// --- Contrôles de la trame ----------------------------------------------
		const Vz::VisorFrame& F = Visor.Frame();
		std::vector<const Vz::VisorText*> Texts;
		CollectTexts(F, Texts);
		for (const Vz::VisorText* T : Texts)
		{
			if (Vz::HasMissingKey(*T, Vz::UiStrings::French(), &Resolver))
				Fail(Clock(Now) + " : clé manquante dans « " + Vz::Render(*T, Vz::UiStrings::French(), &Resolver) + " »");
		}
		if (!Director.IsChainFinished() && Director.GetCurrentObjectiveIndex() >= 0 && !F.Objective.bVisible)
			Fail(Clock(Now) + " : objectif courant absent de la visière");
		if (F.Toasts.size() > 3) Fail(Clock(Now) + " : plus de 3 messages courts");
		bool bCompassObjective = false;
		for (const Vz::CompassMark& M : F.Compass.Marks) bCompassObjective = bCompassObjective || M.Kind == Vz::CompassKind::Objective;
		if (F.Objective.bVisible && F.Objective.Marker.IsEmpty() && !bCompassObjective) Fail(Clock(Now) + " : objectif sans repère");
		if (bHub && !F.Compass.bVisible) Fail(Clock(Now) + " : boussole absente");
		if (bHub)
		{
			bool bHq = false;
			for (const Vz::CompassMark& M : F.Compass.Marks) bHq = bHq || M.Kind == Vz::CompassKind::Hq;
			if (!bHq) Fail(Clock(Now) + " : le QG a quitté la boussole");
		}

		// --- Trames pour la maquette --------------------------------------------
		if (Now == 3000) Capture("debut");
		if (Bots[0].ReserveG >= Spec1.ReserveCapacityG && Bots[0].TravelS > DepotTripS / 2 + 30 && TeamCm2 > 50 * Ct::kCm2PerM2) Capture("reserve_pleine");
		if (Now == 40LL * 60 * 1000) Capture("milieu");
		if (bScanned && F.Codex.bVisible && F.HeritageBanner.bVisible) Capture("patrimoine");
		if (EndMs < 0 && Economy.IsMachineUnlocked(Ct::MachineId::RideOnScrubber)) EndMs = Now;
		if (EndMs >= 0 && Now == EndMs + 3000) Capture("fin");
		if (EndMs >= 0 && Now > EndMs + 60000) break;
	}

	// --- Bilan ------------------------------------------------------------------
	std::printf("Partie simulée%s : %d achats par la visière, %d actions au plus par achat\n", bHub ? " (hub, achat au mur)" : "", Purchases, MaxActions);
	std::printf("Autolaveuse débloquée à %s, %lld m² nettoyés par l'équipe\n", EndMs >= 0 ? Clock(EndMs).c_str() : "jamais",
		static_cast<long long>(TeamCm2 / Ct::kCm2PerM2));
	if (EndMs < 0) Fail("autolaveuse jamais débloquée en 4 h simulées");
	if (!Director.IsChainFinished()) Fail("chaîne d'objectifs non terminée");
	if (MaxActions > 3) Fail("un achat a demandé plus de 3 actions depuis la visière");
	if (Purchases < 5) Fail("trop peu d'achats");
	if (!bScanned) Fail("scan jamais fait");
	for (const char* Name : { "debut", "reserve_pleine", "matrice_premier_achat", "milieu", "patrimoine", "fin" })
	{
		if (!Frames.count(Name)) Fail(std::string("trame « ") + Name + " » jamais capturée");
	}

	if (!FramesPath.empty())
	{
		FILE* Out = std::fopen(FramesPath.c_str(), "wb");
		if (!Out)
		{
			std::fprintf(stderr, "écriture impossible : %s\n", FramesPath.c_str());
			return 2;
		}
		std::fprintf(Out, "[\n");
		for (size_t I = 0; I < FrameOrder.size(); ++I) std::fprintf(Out, "%s%s\n", Frames[FrameOrder[I]].c_str(), I + 1 < FrameOrder.size() ? "," : "");
		std::fprintf(Out, "]\n");
		std::fclose(Out);
		std::printf("Trames écrites dans %s\n", FramesPath.c_str());
	}
	std::printf("%d échecs\n", Failures);
	return Failures == 0 ? 0 : 1;
}
