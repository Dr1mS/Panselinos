// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Rejoue un journal de session hors moteur et vérifie les critères du lot.
//
//   rejoue_journal <ere0.json> <journal> [--attendu <fichier>] [--ecrire <fichier>] [--voix <voix_penelope.json>]
//
// Deux directeurs écoutent le même bus : l'hôte (Authority, joueur 1) et un
// client (Mirror, même joueur local). Le client ne voit les objectifs qu'à
// travers les objectif_debut / objectif_fin de l'hôte. Vérifie :
//  1. jamais deux lignes à moins de 20 s (début à début), jamais deux à la fois ;
//  2. aucune ligne humoristique pendant que le joueur est dans le rayon calme
//     de 50 m d'un site (distance recalculée ici, indépendamment du directeur),
//     ni commencée à moins de 50 m + la marge ;
//  3. la chaîne d'objectifs se termine, dans l'ordre ;
//  4. chaque objectif commencé est annoncé, sauf s'il est fini dans la même milliseconde ;
//  5. l'hôte et le client disent exactement les mêmes lignes ;
//  6. la suite obtenue est identique au fichier attendu (--attendu).
#include "Narrative/PanNarrativeDirector.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstddef>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace Ct = Pan::Contracts;
namespace Nr = Pan::Narrative;

namespace
{
	bool ReadFile(const std::string& Path, std::string& Out)
	{
		std::ifstream In(Path, std::ios::binary);
		if (!In) return false;
		std::ostringstream S;
		S << In.rdbuf();
		Out = S.str();
		return true;
	}

	struct Record
	{
		Ct::GameTimeMs TimeMs = 0;
		std::string Type;
		std::vector<std::string> Args;
		int LineNo = 0;
	};

	bool ParseJournal(const std::string& Text, std::vector<Record>& Out, std::string& Error)
	{
		std::istringstream In(Text);
		std::string Line;
		int LineNo = 0;
		Ct::GameTimeMs Last = 0;
		while (std::getline(In, Line))
		{
			++LineNo;
			if (Line.empty() || Line[0] == '#') continue;
			std::istringstream L(Line);
			Record R;
			R.LineNo = LineNo;
			long long T = 0;
			if (!(L >> T >> R.Type))
			{
				Error = "journal, ligne " + std::to_string(LineNo) + " : illisible";
				return false;
			}
			R.TimeMs = T;
			if (R.TimeMs < Last)
			{
				Error = "journal, ligne " + std::to_string(LineNo) + " : temps décroissant";
				return false;
			}
			Last = R.TimeMs;
			std::string A;
			while (L >> A) R.Args.push_back(A);
			Out.push_back(R);
		}
		return true;
	}

	uint64_t ParseRef(const std::string& S)
	{
		if (!S.empty() && S[0] == '@') return Ct::KeyToId(S.c_str() + 1);
		return std::strtoull(S.c_str(), nullptr, 10);
	}

	std::string FormatTime(Ct::GameTimeMs Ms)
	{
		char Buf[32];
		const long long S = Ms / 1000;
		std::snprintf(Buf, sizeof(Buf), "%02lld:%02lld:%02lld.%03lld", S / 3600, (S / 60) % 60, S % 60, static_cast<long long>(Ms % 1000));
		return Buf;
	}

	/** Enregistre ce qui passe sur le bus. */
	class Recorder final : public Ct::IGameEventSink
	{
	public:
		std::vector<Ct::GameEvent> Events;
		void OnGameEvent(const Ct::GameEvent& Event) override { Events.push_back(Event); }
	};

	/** Sortie du client : ses lignes restent locales (elles ne repartent pas sur le bus de l'hôte). */
	class NullSink final : public Ct::IGameEventSink
	{
	public:
		void OnGameEvent(const Ct::GameEvent&) override {}
	};

	double DistanceToQuietEdge(const std::vector<Ct::HeritageSite>& Sites, bool bHasPos, const Ct::Vec3d& Pos)
	{
		double Best = 1e300;
		if (!bHasPos) return Best;
		for (const Ct::HeritageSite& Site : Sites)
		{
			const Ct::Vec3d A = Site.Center;
			const double La = std::sqrt(A.X * A.X + A.Y * A.Y + A.Z * A.Z);
			const double Lb = std::sqrt(Pos.X * Pos.X + Pos.Y * Pos.Y + Pos.Z * Pos.Z);
			// Arc sur la sphère de référence : indépendant de ToLocalXY utilisé par le directeur.
			double C = (A.X * Pos.X + A.Y * Pos.Y + A.Z * Pos.Z) / (La * Lb);
			C = C > 1.0 ? 1.0 : (C < -1.0 ? -1.0 : C);
			const double D = std::acos(C) * Ct::kMoonRadiusM;
			Best = std::min(Best, D - Site.QuietRadiusM);
		}
		return Best;
	}
}

int main(int Argc, char** Argv)
{
	if (Argc < 3)
	{
		std::fprintf(stderr, "usage : rejoue_journal <ere0.json> <journal> [--attendu f] [--ecrire f] [--voix f]\n");
		return 2;
	}
	std::string Expected;
	std::string WritePath;
	std::string VoicePath;
	for (int I = 3; I + 1 < Argc; I += 2)
	{
		const std::string Opt = Argv[I];
		if (Opt == "--attendu") Expected = Argv[I + 1];
		else if (Opt == "--ecrire") WritePath = Argv[I + 1];
		else if (Opt == "--voix") VoicePath = Argv[I + 1];
		else
		{
			std::fprintf(stderr, "option inconnue : %s\n", Opt.c_str());
			return 2;
		}
	}

	std::string Text;
	std::string Error;
	if (!ReadFile(Argv[1], Text))
	{
		std::fprintf(stderr, "lecture impossible : %s\n", Argv[1]);
		return 2;
	}
	Nr::NarrativeData Data;
	if (!Nr::LoadNarrativeData(Text, Data, Error))
	{
		std::fprintf(stderr, "%s\n", Error.c_str());
		return 1;
	}
	std::string JournalText;
	std::vector<Record> Records;
	if (!ReadFile(Argv[2], JournalText) || !ParseJournal(JournalText, Records, Error))
	{
		std::fprintf(stderr, "%s\n", Error.empty() ? "journal illisible" : Error.c_str());
		return 2;
	}

	const Ct::PlayerId Local = 1;
	Ct::GameEventBus Bus;
	Recorder Log;
	NullSink ClientOut;
	Nr::NarrativeDirector Host(Data, Nr::DirectorRole::Authority, Local);
	Nr::NarrativeDirector Client(Data, Nr::DirectorRole::Mirror, Local);
	Host.SetOutput(&Bus);
	Client.SetOutput(&ClientOut);
	Bus.Subscribe(&Host);
	Bus.Subscribe(&Log);
	// Le client n'est pas abonné au bus de l'hôte : comme sur le réseau (E0-10), il reçoit
	// chaque événement, puis les objectif_debut / objectif_fin que l'hôte a émis en le traitant.
	size_t Forwarded = 0;
	auto ForwardObjectives = [&]()
	{
		for (; Forwarded < Log.Events.size(); ++Forwarded)
		{
			const Ct::GameEvent& E = Log.Events[Forwarded];
			if (E.Type == Ct::GameEventType::ObjectiveStarted || E.Type == Ct::GameEventType::ObjectiveCompleted) Client.OnGameEvent(E);
		}
	};

	if (!VoicePath.empty())
	{
		std::string VoiceText;
		std::vector<Nr::VoiceDuration> Durations;
		if (!ReadFile(VoicePath, VoiceText) || !Nr::LoadVoiceDurations(VoiceText, Durations, Error))
		{
			std::fprintf(stderr, "%s\n", Error.empty() ? "voix illisible" : Error.c_str());
			return 2;
		}
		Host.SetVoiceDurations(Durations);
		Client.SetVoiceDurations(Durations);
	}

	std::vector<Ct::HeritageSite> Sites;
	bool bHasPos = false;
	Ct::Vec3d Pos;
	int Failures = 0;
	auto Fail = [&Failures](const std::string& What)
	{
		if (Failures < 20) std::fprintf(stderr, "ÉCHEC : %s\n", What.c_str());
		++Failures;
	};

	const Ct::GameTimeMs Step = 250;
	Ct::GameTimeMs Clock = 0;
	auto TickBoth = [&](Ct::GameTimeMs T)
	{
		Host.Tick(T);
		ForwardObjectives();
		Client.Tick(T);
		Ct::PenelopeLineView Line;
		if (Host.GetActiveLine(Line) && Line.bHumorous && DistanceToQuietEdge(Sites, bHasPos, Pos) <= 0.0)
		{
			Fail(FormatTime(T) + " : ligne humoristique « " + Line.TextKey + " » dans le rayon calme");
		}
	};

	for (const Record& R : Records)
	{
		while (Clock + Step < R.TimeMs)
		{
			Clock += Step;
			TickBoth(Clock);
		}
		const std::vector<std::string>& A = R.Args;
		if (R.Type == "_site" && A.size() == 4)
		{
			Ct::HeritageSite Site;
			Site.Key = A[0];
			Site.Site = Ct::KeyToId(A[0].c_str());
			Site.Center = Ct::FromLatLonHeight(std::atof(A[1].c_str()), std::atof(A[2].c_str()), 0.0);
			Site.QuietRadiusM = std::atof(A[3].c_str());
			Sites.push_back(Site);
			Host.SetSites(Sites);
			Client.SetSites(Sites);
		}
		else if (R.Type == "_ancre" && A.size() == 3)
		{
			const Ct::Vec3d P = Ct::FromLatLonHeight(std::atof(A[1].c_str()), std::atof(A[2].c_str()), 0.0);
			Host.SetAnchor(A[0], P);
			Client.SetAnchor(A[0], P);
		}
		else if (R.Type == "_pos" && A.size() == 2)
		{
			Pos = Ct::FromLatLonHeight(std::atof(A[0].c_str()), std::atof(A[1].c_str()), 1.7);
			bHasPos = true;
			Host.SetLocalPlayerPosition(Pos);
			Client.SetLocalPlayerPosition(Pos);
		}
		else if (R.Type == "_cm2" && A.size() == 1)
		{
			const Ct::AreaCm2 Cm2 = std::atoll(A[0].c_str());
			Host.SetTeamCleanedCm2(Cm2);
			Client.SetTeamCleanedCm2(Cm2);
		}
		else if (A.size() == 3)
		{
			const Ct::GameEventInfo* Info = Ct::FindGameEventInfo(R.Type.c_str());
			if (!Info)
			{
				std::fprintf(stderr, "journal, ligne %d : événement inconnu %s\n", R.LineNo, R.Type.c_str());
				return 2;
			}
			Ct::GameEvent E;
			E.Type = Info->Type;
			E.Player = static_cast<Ct::PlayerId>(std::strtoul(A[0].c_str(), nullptr, 10));
			E.TimeMs = R.TimeMs;
			E.Value = std::atoll(A[1].c_str());
			E.Ref = ParseRef(A[2]);
			const size_t Before = Log.Events.size();
			Bus.Publish(E);
			// Ce que l'hôte a émis pendant la publication arrive au client après l'événement.
			std::vector<Ct::GameEvent> Emitted(Log.Events.begin() + static_cast<std::ptrdiff_t>(Before), Log.Events.end());
			Forwarded = Log.Events.size();
			Client.OnGameEvent(E);
			for (const Ct::GameEvent& X : Emitted)
			{
				if (X.Type == Ct::GameEventType::ObjectiveStarted || X.Type == Ct::GameEventType::ObjectiveCompleted) Client.OnGameEvent(X);
			}
		}
		else
		{
			std::fprintf(stderr, "journal, ligne %d : enregistrement illisible\n", R.LineNo);
			return 2;
		}
		Clock = R.TimeMs;
		TickBoth(Clock);
	}
	const Ct::GameTimeMs EndMs = Clock + 60000;
	while (Clock < EndMs)
	{
		Clock += Step;
		TickBoth(Clock);
	}

	// --- Rapport ------------------------------------------------------------
	std::map<uint32_t, std::string> Names;
	for (const Nr::LineDef& L : Data.Lines) Names[L.Id] = L.Key;
	for (const Nr::ObjectiveDef& O : Data.Objectives) Names[O.Id] = O.Key;

	std::ostringstream Report;
	Report << "# Suite des lignes et des objectifs pour le joueur 1 (hôte), écrite par rejoue_journal.\n";
	Report << "# temps        événement        clé                        ton     durée\n";
	const std::vector<Nr::PlayedLine>& History = Host.GetHistory();
	size_t H = 0;
	auto EmitLine = [&](const Nr::PlayedLine& P)
	{
		char Buf[160];
		std::snprintf(Buf, sizeof(Buf), "%s  ligne            %-26s %-7s %5.1f s%s\n", FormatTime(P.StartMs).c_str(), Names[P.Line].c_str(),
			P.bHumorous ? "humour" : "sobre", static_cast<double>(P.EndMs - P.StartMs) / 1000.0, P.bCut ? "  COUPÉE" : "");
		Report << Buf;
	};
	std::vector<Ct::ObjectiveId> Started;
	std::vector<Ct::ObjectiveId> Completed;
	std::map<Ct::ObjectiveId, Ct::GameTimeMs> StartedAt;
	std::map<Ct::ObjectiveId, Ct::GameTimeMs> CompletedAt;
	for (const Ct::GameEvent& E : Log.Events)
	{
		if (E.Type != Ct::GameEventType::ObjectiveStarted && E.Type != Ct::GameEventType::ObjectiveCompleted) continue;
		while (H < History.size() && History[H].StartMs <= E.TimeMs) EmitLine(History[H++]);
		const bool bStart = E.Type == Ct::GameEventType::ObjectiveStarted;
		char Buf[160];
		std::snprintf(Buf, sizeof(Buf), "%s  %-16s %s\n", FormatTime(E.TimeMs).c_str(), bStart ? "objectif_debut" : "objectif_fin",
			Names[static_cast<uint32_t>(E.Ref)].c_str());
		Report << Buf;
		(bStart ? Started : Completed).push_back(static_cast<Ct::ObjectiveId>(E.Ref));
		(bStart ? StartedAt : CompletedAt)[static_cast<Ct::ObjectiveId>(E.Ref)] = E.TimeMs;
	}
	while (H < History.size()) EmitLine(History[H++]);

	// --- Critères -----------------------------------------------------------
	for (size_t I = 1; I < History.size(); ++I)
	{
		if (History[I].StartMs < History[I - 1].StartMs + 20000) Fail(FormatTime(History[I].StartMs) + " : deux lignes à moins de 20 s");
		if (History[I].StartMs < History[I - 1].EndMs) Fail(FormatTime(History[I].StartMs) + " : deux lignes à la fois");
	}
	if (!Host.IsChainFinished()) Fail("la chaîne d'objectifs n'est pas terminée");
	if (Completed.size() != Data.Objectives.size()) Fail("tous les objectifs ne sont pas terminés");
	for (size_t I = 0; I < Completed.size() && I < Data.Objectives.size(); ++I)
	{
		if (Completed[I] != Data.Objectives[I].Id) Fail("objectifs terminés dans le désordre");
	}
	for (const Nr::ObjectiveDef& O : Data.Objectives)
	{
		if (StartedAt.count(O.Id) && CompletedAt.count(O.Id) && StartedAt[O.Id] == CompletedAt[O.Id]) continue;  // déjà rempli
		bool bAnnounced = false;
		for (const Nr::PlayedLine& P : History)
		{
			const Nr::LineDef* L = Data.FindLine(P.Line);
			for (const Nr::LineTrigger& T : L->Triggers)
			{
				bAnnounced = bAnnounced || (T.Kind == Nr::TriggerKind::Event && T.Event == Ct::GameEventType::ObjectiveStarted && T.Ref == O.Id);
			}
		}
		if (!bAnnounced) Fail("objectif « " + O.Key + " » jamais annoncé");
	}
	for (const Nr::PlayedLine& P : History)
	{
		if (P.bHumorous && P.bCut) Fail(FormatTime(P.StartMs) + " : ligne humoristique coupée (elle n'aurait pas dû commencer si près)");
	}
	const std::vector<Nr::PlayedLine>& ClientHistory = Client.GetHistory();
	bool bSame = ClientHistory.size() == History.size();
	for (size_t I = 0; bSame && I < History.size(); ++I)
	{
		bSame = ClientHistory[I].Line == History[I].Line && ClientHistory[I].StartMs == History[I].StartMs;
	}
	if (!bSame) Fail("l'hôte et le client ne disent pas les mêmes lignes");
	if (Client.GetCurrentObjectiveIndex() != Host.GetCurrentObjectiveIndex()) Fail("l'hôte et le client ne sont pas sur le même objectif");

	const std::string Out = Report.str();
	if (!WritePath.empty())
	{
		std::ofstream W(WritePath, std::ios::binary);
		W << Out;
	}
	if (!Expected.empty())
	{
		std::string Want;
		if (!ReadFile(Expected, Want)) Fail("fichier attendu illisible : " + Expected);
		else if (Want != Out) Fail("la suite diffère de " + Expected + " (relancer avec --ecrire pour comparer)");
	}

	std::printf("%s", Out.c_str());
	std::printf("# %zu lignes dites, %zu objectifs terminés sur %zu, %d échec(s)\n", History.size(), Completed.size(), Data.Objectives.size(), Failures);
	return Failures == 0 ? 0 : 1;
}
