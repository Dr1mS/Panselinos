// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Tests unitaires du cœur, hors moteur. Voir aussi rejoue_journal (session de 2 h).
#include "Narrative/PanNarrativeDirector.h"
#include "PanNarrativeJson.h"

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace Ct = Pan::Contracts;
namespace Nr = Pan::Narrative;

namespace
{
	int GFailures = 0;
	int GChecks = 0;

#define EXPECT(Cond)                                                                    \
	do                                                                                  \
	{                                                                                   \
		++GChecks;                                                                      \
		if (!(Cond))                                                                    \
		{                                                                               \
			++GFailures;                                                                \
			std::fprintf(stderr, "%s:%d : échec : %s\n", __FILE__, __LINE__, #Cond);   \
		}                                                                               \
	} while (0)

	std::string ReadFile(const char* Path)
	{
		std::ifstream In(Path, std::ios::binary);
		std::ostringstream S;
		S << In.rdbuf();
		return S.str();
	}

	class Recorder final : public Ct::IGameEventSink
	{
	public:
		std::vector<Ct::GameEvent> Events;
		void OnGameEvent(const Ct::GameEvent& Event) override { Events.push_back(Event); }
		size_t Count(Ct::GameEventType Type) const
		{
			size_t N = 0;
			for (const Ct::GameEvent& E : Events) N += E.Type == Type ? 1 : 0;
			return N;
		}
	};

	Ct::GameEvent Ev(Ct::GameEventType Type, Ct::GameTimeMs T, Ct::PlayerId Player = 1, int64_t Value = 0, uint64_t Ref = 0)
	{
		Ct::GameEvent E;
		E.Type = Type;
		E.TimeMs = T;
		E.Player = Player;
		E.Value = Value;
		E.Ref = Ref;
		return E;
	}

	/** Banc : un directeur branché sur un bus, avec un enregistreur. */
	struct Bench
	{
		Nr::NarrativeData Data;
		Ct::GameEventBus Bus;
		Recorder Log;
		Nr::NarrativeDirector* Director = nullptr;
		Ct::GameTimeMs Clock = 0;

		explicit Bench(const std::string& Json, Nr::DirectorRole Role = Nr::DirectorRole::Authority)
		{
			std::string Error;
			if (!Nr::LoadNarrativeData(Json, Data, Error)) std::fprintf(stderr, "données de test invalides : %s\n", Error.c_str());
			Director = new Nr::NarrativeDirector(Data, Role, 1);
			Director->SetOutput(&Bus);
			Bus.Subscribe(Director);
			Bus.Subscribe(&Log);
		}
		~Bench() { delete Director; }
		Bench(const Bench&) = delete;
		Bench& operator=(const Bench&) = delete;

		void Publish(const Ct::GameEvent& E)
		{
			RunTo(E.TimeMs);
			Bus.Publish(E);
			Director->Tick(Clock);
		}
		void RunTo(Ct::GameTimeMs T)
		{
			while (Clock < T)
			{
				Clock = std::min(T, Clock + 100);
				Director->Tick(Clock);
			}
		}
		std::vector<std::string> Said() const
		{
			std::vector<std::string> Out;
			for (const Nr::PlayedLine& P : Director->GetHistory()) Out.push_back(Data.FindLine(P.Line)->Key);
			return Out;
		}
	};

	// Données minimales : un en-tête commun et des lignes au choix.
	std::string MiniData(const std::string& Objectives, const std::string& Lines, const std::string& Settings = "")
	{
		return std::string("{ \"format\": 1, \"reglages\": { \"ms_par_caractere\": 10, \"duree_min_ms\": 3000, \"radio_ms\": 0") + Settings
			+ " }, \"objectifs\": [" + Objectives + "], \"lignes\": [" + Lines + "] }";
	}

	const char* kOneObjective =
		"{ \"cle\": \"obj_a\", \"statut\": \"proposition\", \"titre\": \"A\", \"condition\": { \"type\": \"evenement\", \"evenement\": \"vente\" },"
		" \"marqueur\": { \"ancre\": \"depot\" }, \"relance\": { \"delai_s\": 60, \"max\": 2 } }";
	const char* kAnnounceA =
		"{ \"cle\": \"pen_obj_a\", \"statut\": \"proposition\", \"ton\": \"sobre\", \"priorite\": \"objectif\","
		" \"quand\": [ { \"evenement\": \"objectif_debut\", \"ref\": \"obj_a\" } ], \"texte\": \"Objectif A.\" }";

	std::string Line(const std::string& Key, const std::string& Tone, const std::string& Priority, const std::string& When, const std::string& Extra = "")
	{
		return "{ \"cle\": \"" + Key + "\", \"statut\": \"proposition\", \"ton\": \"" + Tone + "\", \"priorite\": \"" + Priority + "\", \"quand\": [ " + When
			+ " ], \"texte\": \"Texte de " + Key + ".\"" + Extra + " }";
	}

	// ------------------------------------------------------------------------

	void TestJson()
	{
		namespace J = Nr::Json;
		J::Value V;
		std::string Error;
		EXPECT(J::Parse("{ \"a\": [1, -2, 3.5, true, false, null], \"b\": \"x\\u00e9\\ud83d\\ude00\\n\" }", V, Error));
		EXPECT(V.IsObject());
		const J::Value* A = V.Find("a");
		EXPECT(A && A->Items.size() == 6 && A->Items[0].IsInteger() && A->Items[0].Integer == 1 && A->Items[1].Integer == -2);
		EXPECT(A && !A->Items[2].IsInteger() && A->Items[2].Number > 3.49 && A->Items[2].Number < 3.51);
		EXPECT(A && A->Items[3].IsBool() && A->Items[3].Bool && A->Items[5].IsNull());
		const J::Value* B = V.Find("b");
		EXPECT(B && B->String == "x\xC3\xA9\xF0\x9F\x98\x80\n");
		EXPECT(J::Parse("9007199254740993", V, Error) && V.IsInteger() && V.Integer == 9007199254740993LL);
		EXPECT(J::Parse("\xEF\xBB\xBF{}", V, Error) && V.IsObject());
		EXPECT(!J::Parse("{ \"a\": 1, }", V, Error));
		EXPECT(!J::Parse("{ \"a\": 1, \"a\": 2 }", V, Error));
		EXPECT(!J::Parse("[1, 2", V, Error));
		EXPECT(!J::Parse("\"abc", V, Error));
		EXPECT(!J::Parse("01", V, Error));
		EXPECT(!J::Parse("{} x", V, Error));
		EXPECT(!J::Parse("\"\\ud83d\"", V, Error));
		EXPECT(J::Parse("[\n 1,\n x ]", V, Error) == false && Error.find("ligne 3") != std::string::npos);
	}

	void TestRealData()
	{
		Nr::NarrativeData Data;
		std::string Error;
		const std::string Json = ReadFile(PAN_NARRATIVE_DATA);
		EXPECT(!Json.empty());
		EXPECT(Nr::LoadNarrativeData(Json, Data, Error));
		if (!Error.empty()) std::fprintf(stderr, "%s\n", Error.c_str());
		EXPECT(Data.Objectives.size() >= 5);
		EXPECT(Data.Settings.MinGapMs >= 20000);
		// Exemples du GDD §1.4 repris tels quels.
		const Nr::LineDef* Welcome = Data.FindLine(std::string("pen_accueil"));
		const Nr::LineDef* First = Data.FindLine(std::string("pen_premier_m2"));
		const Nr::LineDef* Apollo = Data.FindLine(std::string("pen_apollo11_approche"));
		EXPECT(Welcome && Welcome->bFromGdd && Welcome->Text.find("Sa perte sera retenue sur un salaire") != std::string::npos);
		EXPECT(First && First->bFromGdd && First->Text.find("37 899 999 999 999") != std::string::npos);
		EXPECT(Apollo && Apollo->bFromGdd && Apollo->Text.find("Ne nettoyez PAS les empreintes") != std::string::npos);
		// La ligne humoristique d'Apollo 11 se déclenche hors du rayon calme + marge.
		EXPECT(Apollo && Apollo->Triggers[0].Kind == Nr::TriggerKind::SiteApproach && Apollo->Triggers[0].RadiusM > 50.0 + Data.Settings.HumorBufferM);
		// Le dernier objectif est le déblocage de l'autolaveuse (fin de la slice).
		EXPECT(Data.Objectives.back().Event == Ct::GameEventType::MachineUnlocked && Data.Objectives.back().Ref == 1);
		// Aucune marque réelle (liste indicative de marques de nettoyage et de grandes marques).
		const char* Brands[] = { "Kärcher", "Karcher", "Dyson", "Nilfisk", "Vileda", "Hoover", "Tennant", "Rowenta", "Vorwerk", "Swiffer",
			"Amazon", "Google", "Apple", "Tesla", "SpaceX", "Blue Origin", "Coca", "Nike", "Ikea", "IKEA" };
		for (const Nr::LineDef& L : Data.Lines)
		{
			for (const char* Brand : Brands)
			{
				EXPECT(L.Text.find(Brand) == std::string::npos && L.SpokenText.find(Brand) == std::string::npos);
			}
			// Une ligne dure au plus 20 s, pour tenir dans l'écart de 20 s.
			EXPECT(Nr::EstimateLineDurationMs(L, Data.Settings) < 20000);
			// Hub (lot E0-23) : plus de vente au dépôt ni d'achat « sur votre visière ».
			EXPECT(L.Text.find(" au dépôt") == std::string::npos);
			EXPECT(L.Text.find("sur votre visière. Elle") == std::string::npos);
		}
		// Hub (lot E0-23) : objectifs 2 et 3 réécrits pour la trémie et le mur.
		EXPECT(Data.Objectives.size() >= 3 && Data.Objectives[1].Title.find("trémie") != std::string::npos);
		EXPECT(Data.Objectives.size() >= 3 && Data.Objectives[2].Title.find("mur d'équipement") != std::string::npos);
		// Décollage : la ligne de nuit et les lignes de jour s'excluent par le drapeau.
		const Nr::LineDef* Night = Data.FindLine(std::string("pen_fusee_decolle_nuit"));
		const Nr::LineDef* Day = Data.FindLine(std::string("pen_fusee_decolle"));
		EXPECT(Night && Night->RequiredFlagKeys == std::vector<std::string>{ "nuit_pas_de_tir" });
		EXPECT(Day && Day->ExcludedFlagKeys == std::vector<std::string>{ "nuit_pas_de_tir" });
		const Nr::LineDef* Halo = Data.FindLine(std::string("pen_amb_aureole"));
		EXPECT(Halo && Halo->bHasAfter && Halo->AfterEvent == Ct::GameEventType::RocketLaunched && Halo->AfterCount == 3);
	}

	void TestFlagsAndAfter()
	{
		// Lot E0-23 : « si » / « sauf » (drapeaux de la colle) et « apres » (N événements reçus).
		const std::string Lines = std::string(kAnnounceA)
			+ "," + Line("pen_jour", "humour", "commentaire", "{ \"evenement\": \"fusee_decolle\" }", ", \"sauf\": \"nuit_pas_de_tir\", \"rearmement_s\": 60")
			+ "," + Line("pen_nuit", "sobre", "commentaire", "{ \"evenement\": \"fusee_decolle\" }", ", \"si\": [ \"nuit_pas_de_tir\" ], \"rearmement_s\": 60")
			+ "," + Line("pen_halo", "humour", "ambiance", "{ \"silence\": true }", ", \"une_fois\": true, \"apres\": { \"evenement\": \"fusee_decolle\", \"nombre\": 2 }");
		Bench B(MiniData(kOneObjective, Lines, ", \"silence_ms\": 60000"));
		B.Publish(Ev(Ct::GameEventType::SessionStarted, 0, 0));
		B.Publish(Ev(Ct::GameEventType::RocketLaunched, 30000, 0));  // de jour
		B.RunTo(100000);
		B.Director->SetFlag("nuit_pas_de_tir", true);
		EXPECT(B.Director->IsFlagSet("nuit_pas_de_tir"));
		B.Publish(Ev(Ct::GameEventType::RocketLaunched, 100000, 0));  // de nuit
		B.RunTo(140000);
		// Une seule fusée comptée avant la radio muette : pas encore l'auréole.
		B.Director->SetFlag("nuit_pas_de_tir", false);
		EXPECT(!B.Director->IsFlagSet("nuit_pas_de_tir"));
		EXPECT((B.Said() == std::vector<std::string>{ "pen_obj_a", "pen_jour", "pen_nuit" }));
		B.RunTo(400000);
		EXPECT((B.Said() == std::vector<std::string>{ "pen_obj_a", "pen_jour", "pen_nuit", "pen_halo" }));

		// Sans fusée, l'ambiance « apres » ne passe jamais.
		Bench C(MiniData(kOneObjective, Lines, ", \"silence_ms\": 60000"));
		C.Publish(Ev(Ct::GameEventType::SessionStarted, 0, 0));
		C.RunTo(600000);
		EXPECT((C.Said() == std::vector<std::string>{ "pen_obj_a" }));

		// Refus du chargeur.
		Nr::NarrativeData Data;
		std::string Error;
		auto Rejects = [&](const std::string& Extra, const char* Needle)
		{
			const std::string Json = MiniData(kOneObjective, std::string(kAnnounceA) + "," + Line("pen_x", "humour", "commentaire", "{ \"evenement\": \"vente\" }", Extra));
			const bool bOk = Nr::LoadNarrativeData(Json, Data, Error);
			EXPECT(!bOk && Error.find(Needle) != std::string::npos);
			if (bOk || Error.find(Needle) == std::string::npos) std::fprintf(stderr, "  attendu « %s », reçu « %s »\n", Needle, Error.c_str());
		};
		Rejects(", \"si\": \"Nuit\"", "clé de drapeau");
		Rejects(", \"si\": 3", "clé de drapeau");
		Rejects(", \"si\": \"a\", \"sauf\": [ \"a\" ]", "« si » et « sauf »");
		Rejects(", \"apres\": { \"evenement\": \"fusee_inconnue\" }", "événement inconnu");
		Rejects(", \"apres\": { \"evenement\": \"vente\", \"nombre\": 0 }", "doit être positif");
		Rejects(", \"apres\": { \"evenement\": \"vente\", \"fois\": 2 }", "champ inconnu");
	}

	void TestLoaderRejects()
	{
		Nr::NarrativeData Data;
		std::string Error;
		auto Rejects = [&](const std::string& Json, const char* Needle)
		{
			const bool bOk = Nr::LoadNarrativeData(Json, Data, Error);
			const bool bGood = !bOk && Error.find(Needle) != std::string::npos;
			if (!bGood) std::fprintf(stderr, "  attendu « %s », obtenu « %s »\n", Needle, Error.c_str());
			return bGood;
		};
		EXPECT(Nr::LoadNarrativeData(MiniData(kOneObjective, kAnnounceA), Data, Error));
		// Une ligne humoristique liée à un site.
		EXPECT(Rejects(MiniData(kOneObjective, std::string(kAnnounceA) + "," + Line("pen_x", "humour", "aide", "{ \"evenement\": \"site_proche\" }")),
			"doit être sobre"));
		EXPECT(Rejects(MiniData(kOneObjective, std::string(kAnnounceA) + "," + Line("pen_x", "humour", "aide", "{ \"evenement\": \"scan\" }")),
			"doit être sobre"));
		EXPECT(Rejects(MiniData(kOneObjective,
						   std::string(kAnnounceA) + "," + Line("pen_x", "humour", "aide", "{ \"approche_site\": \"s\", \"rayon_m\": 60 }")),
			"doit être sobre"));
		// Champ inconnu, événement inconnu, clé en double, préfixe.
		EXPECT(Rejects(MiniData(kOneObjective, std::string(kAnnounceA) + "," + Line("pen_x", "sobre", "aide", "{ \"evenement\": \"vente\" }", ", \"txte\": 1")),
			"champ inconnu"));
		EXPECT(Rejects(MiniData(kOneObjective, std::string(kAnnounceA) + "," + Line("pen_x", "sobre", "aide", "{ \"evenement\": \"vent\" }")),
			"événement inconnu"));
		EXPECT(Rejects(MiniData(kOneObjective, std::string(kAnnounceA) + "," + kAnnounceA), "en double"));
		EXPECT(Rejects(MiniData(kOneObjective, std::string(kAnnounceA) + "," + Line("x_pen", "sobre", "aide", "{ \"evenement\": \"vente\" }")),
			"doit commencer par"));
		// Objectif sur un événement local, sans marqueur, non annoncé.
		EXPECT(Rejects(MiniData("{ \"cle\": \"obj_a\", \"statut\": \"gdd\", \"titre\": \"A\", \"condition\": { \"type\": \"evenement\", \"evenement\": "
								"\"outil_equipe\" }, \"marqueur\": { \"ancre\": \"d\" } }",
						   kAnnounceA),
			"émis en local"));
		EXPECT(Rejects(MiniData("{ \"cle\": \"obj_a\", \"statut\": \"gdd\", \"titre\": \"A\", \"condition\": { \"type\": \"evenement\", \"evenement\": "
								"\"vente\" } }",
						   kAnnounceA),
			"marqueur"));
		EXPECT(Rejects(MiniData(kOneObjective, Line("pen_x", "sobre", "aide", "{ \"evenement\": \"vente\" }")), "aucune ligne ne l'annonce"));
		// L'écart minimal ne descend pas sous 20 s.
		EXPECT(Rejects(MiniData(kOneObjective, kAnnounceA, ", \"ecart_min_ms\": 5000"), "20 000"));
		// Relance d'un objectif inconnu, référence d'outil inconnue.
		EXPECT(Rejects(MiniData(kOneObjective, std::string(kAnnounceA) + "," + Line("pen_x", "sobre", "aide", "{ \"relance\": [\"obj_z\"] }")),
			"objectif inconnu"));
		EXPECT(Rejects(MiniData(kOneObjective,
						   std::string(kAnnounceA) + "," + Line("pen_x", "sobre", "aide", "{ \"evenement\": \"outil_debloque\", \"ref\": \"pelle\" }")),
			"outil inconnu"));
	}

	void TestGapAndPriority()
	{
		// Cinq lignes déclenchées en même temps : une seule à la fois, 20 s entre deux débuts,
		// priorité d'abord, puis ordre d'arrivée ; une ligne trop vieille est abandonnée.
		const std::string Lines = std::string(kAnnounceA) + "," + Line("pen_c1", "humour", "commentaire", "{ \"evenement\": \"achat\" }") + ","
			+ Line("pen_c2", "humour", "commentaire", "{ \"evenement\": \"achat\" }") + ","
			+ Line("pen_h", "sobre", "aide", "{ \"evenement\": \"achat\" }") + ","
			+ Line("pen_c3", "humour", "commentaire", "{ \"evenement\": \"achat\" }", ", \"duree_file_s\": 30");
		Bench B(MiniData(kOneObjective, Lines, ", \"duree_file_commentaire_ms\": 70000"));
		B.Publish(Ev(Ct::GameEventType::SessionStarted, 0, 0));
		B.Publish(Ev(Ct::GameEventType::PurchaseCompleted, 100, 2));
		B.RunTo(200000);
		const std::vector<std::string> Said = B.Said();
		EXPECT((Said == std::vector<std::string>{ "pen_obj_a", "pen_h", "pen_c1", "pen_c2" }));  // pen_c3 périmée à 30 s
		const auto& H = B.Director->GetHistory();
		for (size_t I = 1; I < H.size(); ++I)
		{
			EXPECT(H[I].StartMs >= H[I - 1].StartMs + 20000);
			EXPECT(H[I].StartMs >= H[I - 1].EndMs);
		}
		// Radio : bip d'ouverture et ligne au même instant, bip de fermeture à la fin prévue.
		EXPECT(B.Log.Count(Ct::GameEventType::PenelopeLine) == 4);
		EXPECT(B.Log.Count(Ct::GameEventType::RadioBeep) == 8);
		for (size_t I = 0; I + 1 < B.Log.Events.size(); ++I)
		{
			const Ct::GameEvent& E = B.Log.Events[I];
			if (E.Type == Ct::GameEventType::RadioBeep && E.Ref == 1)
			{
				const Ct::GameEvent& Next = B.Log.Events[I + 1];
				EXPECT(Next.Type == Ct::GameEventType::PenelopeLine && Next.TimeMs == E.TimeMs && Next.Value > 0);
			}
		}
		for (const Nr::PlayedLine& P : H) EXPECT(!P.bCut && P.EndMs == P.StartMs + P.DurationMs);
	}

	void TestOnceCooldownAudience()
	{
		const std::string Lines = std::string(kAnnounceA) + ","
			+ Line("pen_once", "sobre", "commentaire", "{ \"evenement\": \"depot_vide\", \"qui\": \"moi\" }", ", \"une_fois\": true") + ","
			+ Line("pen_cd", "sobre", "commentaire", "{ \"evenement\": \"reserve_pleine\", \"qui\": \"moi\" }", ", \"rearmement_s\": 100") + ","
			+ Line("pen_other", "sobre", "commentaire", "{ \"evenement\": \"joueur_arrive\", \"qui\": \"autres\" }");
		Bench B(MiniData(kOneObjective, Lines));
		B.Publish(Ev(Ct::GameEventType::DepotUnloaded, 1000, 2));     // pas moi
		B.Publish(Ev(Ct::GameEventType::DepotUnloaded, 2000, 1));     // moi
		B.Publish(Ev(Ct::GameEventType::DepotUnloaded, 30000, 1));    // déjà dite
		B.Publish(Ev(Ct::GameEventType::ReserveFull, 60000, 1));
		B.Publish(Ev(Ct::GameEventType::ReserveFull, 100000, 1));     // réarmement : non
		B.Publish(Ev(Ct::GameEventType::ReserveFull, 170000, 1));     // réarmée
		B.Publish(Ev(Ct::GameEventType::PlayerJoined, 200000, 1));    // moi : non
		B.Publish(Ev(Ct::GameEventType::PlayerJoined, 230000, 3));    // un autre
		B.RunTo(300000);
		EXPECT((B.Said() == std::vector<std::string>{ "pen_once", "pen_cd", "pen_cd", "pen_other" }));
	}

	// Site à lat 0, lon 0 ; positions à l'est, en mètres.
	Ct::Vec3d EastOfOrigin(double Meters) { return Ct::FromLatLonHeight(0.0, Meters / (Ct::kMoonRadiusM * 3.14159265358979323846 / 180.0), 1.7); }

	void TestQuietZone()
	{
		const std::string Lines = std::string(kAnnounceA) + "," + Line("pen_fun", "humour", "commentaire", "{ \"evenement\": \"vente\" }", ", \"duree_file_s\": 600")
			+ "," + Line("pen_info", "sobre", "commentaire", "{ \"evenement\": \"achat\" }") + ","
			+ Line("pen_long", "humour", "commentaire", "{ \"evenement\": \"palier_surface\" }");
		Bench B(MiniData(kOneObjective, Lines, ", \"marge_humour_m\": 30"));
		Ct::HeritageSite Site;
		Site.Site = Ct::KeyToId("site");
		Site.Key = "site";
		Site.Center = Ct::FromLatLonHeight(0.0, 0.0, 0.0);
		Site.QuietRadiusM = 50.0;
		B.Director->SetSites({ Site });

		// À 70 m (dans la marge de 30 m) : l'humour attend, le sobre passe.
		B.Director->SetLocalPlayerPosition(EastOfOrigin(70.0));
		EXPECT(!B.Director->IsInQuietZone() && B.Director->IsHumorBlocked());
		B.Publish(Ev(Ct::GameEventType::SaleCompleted, 1000, 2));
		B.Publish(Ev(Ct::GameEventType::PurchaseCompleted, 1000, 2));
		B.RunTo(100000);
		EXPECT((B.Said() == std::vector<std::string>{ "pen_info" }));
		// Dans le rayon calme, par événement de E0-8 sans position : toujours rien d'humoristique.
		B.Publish(Ev(Ct::GameEventType::SiteApproached, 100000, 1, 0, Site.Site));
		B.Director->SetLocalPlayerPosition(EastOfOrigin(500.0));
		B.RunTo(150000);
		EXPECT(B.Said().size() == 1);
		B.Publish(Ev(Ct::GameEventType::SiteLeft, 160000, 1, 0, Site.Site));
		B.RunTo(200000);
		EXPECT((B.Said() == std::vector<std::string>{ "pen_info", "pen_fun" }));  // dite une fois sorti, encore valable

		// Une ligne humoristique commencée loin est coupée si le joueur entre dans les 50 m.
		B.Director->SetLocalPlayerPosition(EastOfOrigin(90.0));
		B.Publish(Ev(Ct::GameEventType::CleanedAreaMilestone, 250000, 0, 100000, 10));
		B.RunTo(250500);
		Ct::PenelopeLineView Active;
		EXPECT(B.Director->GetActiveLine(Active) && Active.bHumorous && Active.TextKey == "pen_long");
		B.Director->SetLocalPlayerPosition(EastOfOrigin(49.0));
		B.RunTo(251000);
		EXPECT(!B.Director->GetActiveLine(Active));
		const Nr::PlayedLine& Cut = B.Director->GetHistory().back();
		EXPECT(Cut.bCut && Cut.EndMs < Cut.StartMs + Cut.DurationMs);
		const Ct::GameEvent& Last = B.Log.Events.back();
		EXPECT(Last.Type == Ct::GameEventType::RadioBeep && Last.Ref == 2 && Last.TimeMs == Cut.EndMs);
	}

	const char* kChain =
		"{ \"cle\": \"obj_m2\", \"statut\": \"proposition\", \"titre\": \"1 m²\", \"condition\": { \"type\": \"surface_equipe\", \"m2\": 1 },"
		"  \"marqueur\": { \"ancre\": \"chantier\" }, \"relance\": { \"delai_s\": 60, \"max\": 2 } },"
		"{ \"cle\": \"obj_depot\", \"statut\": \"proposition\", \"titre\": \"Dépôt\", \"condition\": { \"type\": \"evenement\", \"evenement\": \"depot_vide\", "
		"\"nombre\": 2 }, \"marqueur\": { \"ancre\": \"depot\" } },"
		"{ \"cle\": \"obj_outil\", \"statut\": \"proposition\", \"titre\": \"Balayette\", \"condition\": { \"type\": \"evenement\", \"evenement\": "
		"\"outil_debloque\", \"ref\": \"balayette\" }, \"marqueur\": { \"ecran\": \"matrice\" } }";

	std::string ChainLines()
	{
		return Line("pen_a1", "sobre", "objectif", "{ \"evenement\": \"objectif_debut\", \"ref\": \"obj_m2\" }") + ","
			+ Line("pen_a2", "sobre", "objectif", "{ \"evenement\": \"objectif_debut\", \"ref\": \"obj_depot\" }") + ","
			+ Line("pen_a3", "sobre", "objectif", "{ \"evenement\": \"objectif_debut\", \"ref\": \"obj_outil\" }") + ","
			+ Line("pen_r", "sobre", "aide", "{ \"relance\": [\"obj_m2\"] }");
	}

	void TestChainAuthorityAndMirror()
	{
		Bench Host(MiniData(kChain, ChainLines()));
		Bench Client(MiniData(kChain, ChainLines()), Nr::DirectorRole::Mirror);
		Host.Director->SetAnchor("chantier", Ct::FromLatLonHeight(0.0, 0.1, 0.0));
		auto Both = [&](const Ct::GameEvent& E)
		{
			const size_t Before = Host.Log.Events.size();
			Host.Publish(E);
			std::vector<Ct::GameEvent> Emitted(Host.Log.Events.begin() + static_cast<std::ptrdiff_t>(Before), Host.Log.Events.end());
			Client.Publish(E);
			for (const Ct::GameEvent& X : Emitted)
			{
				if (X.Type == Ct::GameEventType::ObjectiveStarted || X.Type == Ct::GameEventType::ObjectiveCompleted) Client.Publish(X);
			}
		};
		Both(Ev(Ct::GameEventType::SessionStarted, 0, 0));
		Ct::ObjectiveView View;
		EXPECT(Host.Director->GetCurrentObjective(View) && View.TitleKey == "obj_m2" && View.Target == 10000 && View.bHasMarker);
		EXPECT(Client.Director->GetCurrentObjective(View) && View.TitleKey == "obj_m2");

		// Pas de progrès : deux relances au plus, à 60 s d'écart.
		Host.RunTo(200000);
		std::vector<std::string> Said = Host.Said();
		EXPECT((Said == std::vector<std::string>{ "pen_a1", "pen_r", "pen_r" }));
		EXPECT(Host.Director->GetHistory()[1].StartMs == 60000 && Host.Director->GetHistory()[2].StartMs == 120000);

		// Surface par le compteur (vue de E0-1) : fin du premier objectif au Tick.
		Host.Director->SetTeamCleanedCm2(5000);
		Client.Director->SetTeamCleanedCm2(5000);
		Host.RunTo(201000);
		EXPECT(Host.Director->GetCurrentObjective(View) && View.Progress == 5000);
		Host.Director->SetTeamCleanedCm2(10000);
		const size_t Before = Host.Log.Events.size();
		Host.RunTo(202000);
		for (size_t I = Before; I < Host.Log.Events.size(); ++I)
		{
			const Ct::GameEvent& X = Host.Log.Events[I];
			if (X.Type == Ct::GameEventType::ObjectiveStarted || X.Type == Ct::GameEventType::ObjectiveCompleted) Client.Publish(X);
		}
		EXPECT(Host.Director->GetCurrentObjective(View) && View.TitleKey == "obj_depot" && View.Target == 2);
		EXPECT(Client.Director->GetCurrentObjective(View) && View.TitleKey == "obj_depot");

		// La balayette achetée en avance : l'objectif 3 sera passé en cascade.
		Both(Ev(Ct::GameEventType::ToolUnlocked, 210000, 0, 0, static_cast<uint64_t>(Ct::ToolId::HandBroom)));
		Both(Ev(Ct::GameEventType::DepotUnloaded, 215000, 2, 100));
		EXPECT(Host.Director->GetCurrentObjective(View) && View.Progress == 1);
		Both(Ev(Ct::GameEventType::DepotUnloaded, 216000, 3, 100));
		EXPECT(Host.Director->IsChainFinished() && !Host.Director->GetCurrentObjective(View));
		EXPECT(Client.Director->IsChainFinished());
		Host.RunTo(400000);
		Client.RunTo(400000);
		Said = Host.Said();
		// pen_a3 n'est pas dite : son objectif est fini dans la même milliseconde.
		EXPECT(std::find(Said.begin(), Said.end(), "pen_a3") == Said.end());
		EXPECT(std::find(Said.begin(), Said.end(), "pen_a2") != Said.end());
		EXPECT(Host.Log.Count(Ct::GameEventType::ObjectiveCompleted) == 3);

		// Sauvegarde et reprise : un hôte neuf reprend au même point.
		const Nr::ChainSave Save = Host.Director->SaveChain();
		Bench Reloaded(MiniData(kChain, ChainLines()));
		Reloaded.Director->LoadChain(Save, 500000);
		EXPECT(Reloaded.Director->IsChainFinished());
		Nr::ChainSave Mid;
		Mid.CurrentIndex = 1;
		Mid.Counts = Save.Counts;  // deux dépôts déjà comptés
		Bench Resumed(MiniData(kChain, ChainLines()));
		Resumed.Director->LoadChain(Mid, 0);
		EXPECT(Resumed.Director->IsChainFinished());
	}

	void TestSilenceAndVoice()
	{
		const std::string Lines = std::string(kAnnounceA) + "," + Line("pen_amb1", "humour", "ambiance", "{ \"silence\": true }", ", \"une_fois\": true")
			+ "," + Line("pen_amb2", "humour", "ambiance", "{ \"silence\": true }", ", \"une_fois\": true");
		Bench B(MiniData(kOneObjective, Lines, ", \"silence_ms\": 60000"));
		B.Director->SetVoiceDurations({ Nr::VoiceDuration{ Ct::KeyToId("pen_obj_a"), 7777 } });
		B.Publish(Ev(Ct::GameEventType::SessionStarted, 0, 0));
		B.RunTo(400000);
		EXPECT((B.Said() == std::vector<std::string>{ "pen_obj_a", "pen_amb1", "pen_amb2" }));
		const auto& H = B.Director->GetHistory();
		EXPECT(H[0].DurationMs == 7777);
		EXPECT(H[1].StartMs >= H[0].EndMs + 60000 && H[1].StartMs < H[0].EndMs + 60100);
		std::string Error;
		std::vector<Nr::VoiceDuration> Durations;
		EXPECT(Nr::LoadVoiceDurations("{ \"lignes\": { \"pen_x\": { \"id\": 1, \"duree_ms\": 4200, \"fichier\": \"voix/pen_x.wav\" } } }", Durations, Error));
		EXPECT(Durations.size() == 1 && Durations[0].Line == Ct::KeyToId("pen_x") && Durations[0].DurationMs == 4200);
		EXPECT(!Nr::LoadVoiceDurations("{ \"lignes\": { \"pen_x\": { \"duree_ms\": -1 } } }", Durations, Error));
	}
}

int main()
{
	TestJson();
	TestRealData();
	TestLoaderRejects();
	TestGapAndPriority();
	TestOnceCooldownAudience();
	TestQuietZone();
	TestChainAuthorityAndMirror();
	TestSilenceAndVoice();
	TestFlagsAndAfter();
	std::printf("%d vérifications, %d échec(s)\n", GChecks, GFailures);
	return GFailures == 0 ? 0 : 1;
}
