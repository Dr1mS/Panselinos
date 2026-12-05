// Pansélinos - Télémétrie de playtest (lot E0-11) : test du journal de session, sans Unreal.
//
//   test_telemetry [journal_synthetique.jsonl]
//
// Vérifie le cœur (en-tête, événements, touches, classement de l'activité,
// échappement JSON, rien avant Begin ni après End) puis, si un chemin est
// donné, écrit le journal d'une session synthétique de 2 h à 4 joueurs vue de
// l'hôte : tools/playtest/test_rapport.py le relit avec rapport_session.py.
#if defined(_MSC_VER)
#define _CRT_SECURE_NO_WARNINGS  // fopen dans le test seulement
#endif
#include "Telemetry/PanTelemetry.h"

#include <cstdio>
#include <string>
#include <vector>

using namespace Pan;
using Contracts::GameEvent;
using Contracts::GameEventType;

static int GFailures = 0;

#define CHECK(Cond) Check((Cond), __LINE__, #Cond)

static void Check(bool bOk, int Line, const char* What)
{
	if (!bOk)
	{
		++GFailures;
		std::printf("ECHEC ligne %d : %s\n", Line, What);
	}
}

namespace
{
	struct MemoryWriter final : Telemetry::ILogWriter
	{
		std::vector<std::string> Lines;
		int Flushes = 0;
		void WriteLine(const std::string& Line) override { Lines.push_back(Line); }
		void Flush() override { ++Flushes; }
		bool Contains(const std::string& Text) const
		{
			for (const std::string& L : Lines)
			{
				if (L.find(Text) != std::string::npos) return true;
			}
			return false;
		}
	};

	struct FileWriter final : Telemetry::ILogWriter
	{
		std::FILE* File = nullptr;
		explicit FileWriter(const char* Path) : File(std::fopen(Path, "wb")) {}
		~FileWriter() override
		{
			if (File) std::fclose(File);
		}
		FileWriter(const FileWriter&) = delete;
		FileWriter& operator=(const FileWriter&) = delete;
		void WriteLine(const std::string& Line) override
		{
			if (!File) return;
			std::fwrite(Line.data(), 1, Line.size(), File);
			std::fputc('\n', File);
		}
		void Flush() override
		{
			if (File) std::fflush(File);
		}
	};

	GameEvent Ev(GameEventType Type, Contracts::PlayerId Player, int64_t TimeMs, int64_t Value = 0, uint64_t Ref = 0)
	{
		GameEvent E;
		E.Type = Type;
		E.Player = Player;
		E.TimeMs = TimeMs;
		E.Value = Value;
		E.Ref = Ref;
		return E;
	}

	void TestCore()
	{
		MemoryWriter W;
		int64_t Clock = 1000000;  // l'horloge réelle ne part pas de 0
		Telemetry::SessionRecorder R(W, [&Clock]() { return Clock; });

		// Rien avant Begin.
		R.OnGameEvent(Ev(GameEventType::FirstSquareMeter, 0, 0, 10000));
		R.OnInput("W");
		R.SampleLocalPlayer(1000);
		CHECK(W.Lines.empty());

		Telemetry::SessionInfo Info;
		Info.SessionKey = "graine42 \"test\"";
		Info.StartUtc = "2026-12-05T18:00:00Z";
		Info.Build = "ci";
		Info.Map = "VS_Ere0";
		Info.LocalPlayer = 2;
		Info.bIsHost = false;
		Info.PlayersAtStart = 4;
		R.Begin(Info);
		CHECK(W.Lines.size() == 1);
		CHECK(W.Contains("\"ev\":\"entete\""));
		CHECK(W.Contains("\"format\":1"));
		CHECK(W.Contains("\"session\":\"graine42 \\\"test\\\"\""));
		CHECK(W.Contains("\"joueur_local\":2"));
		CHECK(W.Contains("\"hote\":false"));
		CHECK(W.Lines[0].rfind("{\"tr\":0,", 0) == 0);

		// Touches : une ligne au premier appui seulement.
		R.OnInput("W");
		R.OnInput("W");
		R.OnInput("LeftMouseButton");
		R.OnInput("");
		R.OnInput(nullptr);
		CHECK(R.Keys().size() == 2);
		CHECK(R.Keys().at("W") == 2);
		CHECK(W.Lines.size() == 3);
		CHECK(W.Contains("\"ev\":\"touche\",\"nom\":\"LeftMouseButton\",\"distinctes\":2"));

		// Activité : 10 s immobile, 10 s de marche, 10 s d'outil, 4 s de marche dans le délai d'action, puis un trou.
		R.SampleLocalPlayer(0);
		for (int I = 0; I < 10; ++I) { Clock += 1000; R.SampleLocalPlayer(0); }
		for (int I = 0; I < 10; ++I) { Clock += 1000; R.SampleLocalPlayer(1200); }
		R.OnGameEvent(Ev(GameEventType::ToolActionStarted, 2, 20000));
		for (int I = 0; I < 10; ++I) { Clock += 1000; R.SampleLocalPlayer(1200); }
		R.OnGameEvent(Ev(GameEventType::ToolActionStopped, 2, 30000));
		for (int I = 0; I < 4; ++I) { Clock += 1000; R.SampleLocalPlayer(1200); }  // 3 s d'action puis 1 s sans
		Clock += 60000;
		R.SampleLocalPlayer(0);
		const Telemetry::ActivityTotals& A = R.Activity();
		CHECK(A.StillIdleMs == 10000);
		CHECK(A.MovingIdleMs == 11000);
		CHECK(A.ActionMs == 13000);
		CHECK(A.AbsentMs == 60000);
		CHECK(A.PlayedMs() == 34000);
		CHECK(W.Contains("\"ev\":\"activite\""));

		// Un outil d'un autre joueur ne compte pas pour le joueur local.
		R.OnGameEvent(Ev(GameEventType::ToolActionStarted, 3, 95000));
		Clock += 1000;
		R.SampleLocalPlayer(0);
		CHECK(R.Activity().StillIdleMs == 11000);

		// Événement avec position (mm entiers) et type inconnu.
		GameEvent P = Ev(GameEventType::CellEntered, 2, 96000, 12, 0xFFFFFFFFFFFFFFFFull);
		P.bHasWhere = true;
		P.Where = { 1737400.5, -0.0004, 12.3456 };
		R.OnGameEvent(P);
		CHECK(W.Contains("\"ev\":\"cellule_entree\",\"t\":96000,\"j\":2,\"v\":12,\"r\":18446744073709551615,\"pos_mm\":[1737400500,0,12346]"));
		R.OnGameEvent(Ev(static_cast<GameEventType>(999), 0, 97000));
		CHECK(W.Contains("\"ev\":\"inconnu_999\""));

		// Jalons : poussés sur le disque.
		const int FlushesBefore = W.Flushes;
		R.OnGameEvent(Ev(GameEventType::MachineUnlocked, 0, 98000, 0, 1));
		CHECK(W.Flushes == FlushesBefore + 1);

		// Fin : une seule ligne, puis plus rien.
		R.End();
		R.End();
		const size_t N = W.Lines.size();
		CHECK(W.Lines.back().find("\"ev\":\"fin\"") != std::string::npos);
		CHECK(W.Lines.back().find("\"touches\":{\"LeftMouseButton\":1,\"W\":2}") != std::string::npos);
		R.OnGameEvent(Ev(GameEventType::FirstSquareMeter, 0, 99000));
		R.OnInput("E");
		CHECK(W.Lines.size() == N);
		CHECK(!R.IsRecording());

		// Échappement.
		CHECK(Telemetry::SessionRecorder::JsonString("a\\b\n\x01é") == "\"a\\\\b\\n\\u0001é\"");
	}

	void TestFps()
	{
		MemoryWriter W;
		int64_t Clock = 0;
		Telemetry::SessionRecorder R(W, [&Clock]() { return Clock; });
		R.Begin(Telemetry::SessionInfo{});
		R.SampleLocalPlayer(0, 0);
		Clock = 1000;
		R.SampleLocalPlayer(0, 61);
		Clock = 2000;
		R.SampleLocalPlayer(0, 25);
		Clock = 2500;
		R.SampleLocalPlayer(0);       // sans compte d'images : ignoré
		Clock = 9000;
		R.SampleLocalPlayer(0, 400);  // trou de 6,5 s : absence, pas de mesure d'images
		const Telemetry::ActivityTotals& A = R.Activity();
		CHECK(A.Frames == 86);
		CHECK(A.FramesMs == 2000);
		CHECK(A.MinFps == 25);
		CHECK(A.Below60Ms == 1000);
		CHECK(A.Below30Ms == 1000);
		R.End();
		CHECK(W.Lines.back().find("\"ips_min\":25") != std::string::npos);
	}

	/** Session synthétique de 2 h à 4 joueurs, vue de l'hôte (joueur 1).
	 *  Valeurs attendues par test_rapport.py :
	 *    premier m² à 300 s, 10³ m² à 3 000 s, autolaveuse à 7 000 s,
	 *    déblocages à 1 200, 2 400, 4 800 et 7 000 s -> plus long intervalle 2 400 s (de 2 400 à 4 800),
	 *    activité du joueur local : 7 200 s jouées dont 960 s de déplacement sans action (13,3 %),
	 *    7 touches distinctes ; 442 080 images en 7 200 s (61,4 ips), minimum 50, 360 s sous 60 ips. */
	void WriteSyntheticSession(const char* Path)
	{
		FileWriter W(Path);
		if (!W.File)
		{
			std::printf("ECHEC : impossible d'écrire %s\n", Path);
			++GFailures;
			return;
		}
		int64_t Clock = 0;
		Telemetry::SessionRecorder R(W, [&Clock]() { return Clock; });
		Telemetry::SessionInfo Info;
		Info.SessionKey = "synthetique-2h";
		Info.StartUtc = "2026-12-05T18:00:00Z";
		Info.Build = "test";
		Info.Map = "VS_Ere0";
		Info.LocalPlayer = 1;
		Info.bIsHost = true;
		Info.PlayersAtStart = 4;
		R.Begin(Info);
		R.OnGameEvent(Ev(GameEventType::SessionStarted, 0, 0, 0, 42));

		const char* Keys[] = { "W", "A", "S", "D", "SpaceBar", "LeftMouseButton", "E" };
		for (const char* K : Keys) R.OnInput(K);

		auto At = [](int64_t S) { return S * 1000; };
		struct Planned
		{
			int64_t S;
			GameEventType Type;
			int64_t Value;
			uint64_t Ref;
		};
		const Planned Plan[] = {
			{ 300, GameEventType::FirstSquareMeter, 10000, 0 },
			{ 1200, GameEventType::PurchaseCompleted, 50, 101 },
			{ 1200, GameEventType::ToolUnlocked, 0, 2 },
			{ 1800, GameEventType::CleanedAreaMilestone, 1000000, 100 },
			{ 2400, GameEventType::PurchaseCompleted, 400, 102 },
			{ 3000, GameEventType::CleanedAreaMilestone, 10000000, 1000 },
			{ 4800, GameEventType::PurchaseCompleted, 2000, 103 },
			{ 4800, GameEventType::ToolUnlocked, 0, 3 },
			{ 7000, GameEventType::PurchaseCompleted, 9000, 104 },
			{ 7000, GameEventType::MachineUnlocked, 0, 1 },
		};
		size_t Next = 0;

		// 7 200 s échantillonnées chaque seconde, en cycles de 60 s : phases 1 à 45, outil en marche ;
		// 46 à 49, encore dans le délai d'action de 3 s après l'arrêt ; 50 à 57, marche sans action ;
		// 58, 59 et 0, immobile. Soit par cycle 49 s d'action, 8 s de déplacement sans action, 3 s immobile.
		R.SampleLocalPlayer(0);
		for (int64_t S = 1; S <= 7200; ++S)
		{
			Clock = At(S);
			while (Next < sizeof(Plan) / sizeof(Plan[0]) && Plan[Next].S <= S)
			{
				R.OnGameEvent(Ev(Plan[Next].Type, 0, At(Plan[Next].S), Plan[Next].Value, Plan[Next].Ref));
				++Next;
			}
			const int64_t Phase = S % 60;
			if (Phase == 1) R.OnGameEvent(Ev(GameEventType::ToolActionStarted, 1, At(S)));
			if (Phase == 46) R.OnGameEvent(Ev(GameEventType::ToolActionStopped, 1, At(S)));
			const bool bWalking = Phase >= 46 && Phase <= 57;
			R.SampleLocalPlayer(bWalking ? 1500 : 0, S % 600 < 30 ? 50 : 62);
		}
		R.End();

		const Telemetry::ActivityTotals& A = R.Activity();
		std::printf("session synthétique : action %lld ms, déplacement sans action %lld ms, immobile %lld ms\n",
			static_cast<long long>(A.ActionMs), static_cast<long long>(A.MovingIdleMs), static_cast<long long>(A.StillIdleMs));
		CHECK(A.PlayedMs() == 7200000);
		CHECK(A.MovingIdleMs == 960000);
		CHECK(A.ActionMs == 5880000);
	}
}

int main(int Argc, char** Argv)
{
	TestCore();
	TestFps();
	if (Argc > 1) WriteSyntheticSession(Argv[1]);
	if (GFailures == 0) std::printf("OK\n");
	else std::printf("%d ECHEC(S)\n", GFailures);
	return GFailures == 0 ? 0 : 1;
}
