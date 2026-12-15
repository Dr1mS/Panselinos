// Pansélinos - lot E0-9 : tests du cœur de son (directeur, pas), hors Unreal.
#include "Audio/PanFootsteps.h"
#include "Audio/PanSoundCues.h"
#include "Audio/PanSoundDirector.h"
#include "Contracts/PanCleaning.h"
#include "Contracts/PanContracts.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <set>
#include <string>
#include <vector>

using namespace Pan::Audio;
using namespace Pan::Contracts;

namespace
{
	int Failures = 0;

#define CHECK(Cond)                                                          \
	do                                                                       \
	{                                                                        \
		if (!(Cond))                                                         \
		{                                                                    \
			std::printf("ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #Cond);    \
			++Failures;                                                      \
		}                                                                    \
	} while (0)

	GameEvent Ev(GameEventType Type, PlayerId Player = kNoPlayer, int64_t Value = 0, uint64_t Ref = 0)
	{
		GameEvent E;
		E.Type = Type;
		E.Player = Player;
		E.Value = Value;
		E.Ref = Ref;
		return E;
	}

	std::vector<SoundCommand> Drain(SoundDirector& D)
	{
		std::vector<SoundCommand> Out;
		D.DrainCommands(Out);
		return Out;
	}

	size_t Count(const std::vector<SoundCommand>& Cmds, SoundOp Op, CueId Cue)
	{
		size_t N = 0;
		for (const SoundCommand& C : Cmds)
		{
			if (C.Op == Op && C.Cue == Cue) ++N;
		}
		return N;
	}

	const SoundCommand* FindOp(const std::vector<SoundCommand>& Cmds, SoundOp Op, CueId Cue)
	{
		for (const SoundCommand& C : Cmds)
		{
			if (C.Op == Op && C.Cue == Cue) return &C;
		}
		return nullptr;
	}

	void TestCueTable()
	{
		std::set<std::string> Keys;
		std::set<uint16_t> Ids;
		for (const SoundCueInfo& Info : kSoundCues)
		{
			CHECK(Keys.insert(Info.Key).second);
			CHECK(Ids.insert(static_cast<uint16_t>(Info.Id)).second);
			CHECK(FindCue(Info.Id) == &Info);
			// Silence lunaire : trois canaux seulement, tous dans la combinaison.
			CHECK(Info.Channel == SoundChannel::Contact || Info.Channel == SoundChannel::Helmet || Info.Channel == SoundChannel::Radio);
			// Les contacts passent par le corps : sons du joueur (outils, pas, dépôt)
			// ou vibrations d'une machine sur le sol où il se tient (GDD §6 ; hub
			// E0-21 : fusée, capsule, convoyeur, retardés et atténués par HubAudio).
			if (Info.Channel == SoundChannel::Contact)
			{
				const std::string K = Info.Key;
				CHECK(K.rfind("pas_", 0) == 0 || K.rfind("atterrissage_", 0) == 0 || K.rfind("outil_", 0) == 0 || K.rfind("depot_", 0) == 0
					|| K.rfind("fusee_", 0) == 0 || K.rfind("capsule_", 0) == 0 || K == "convoyeur");
			}
		}
		for (ToolId Tool : kEra0Tools)
		{
			const CueId Cue = ToolCue(Tool);
			CHECK(Cue != CueId::None);
			const SoundCueInfo* Info = FindCue(Cue);
			CHECK(Info && Info->bLoop && Info->Channel == SoundChannel::Contact);
			CHECK(Info && std::string(Info->Key) == std::string("outil_") + ToolKey(Tool));
		}
		CHECK(ToolCue(ToolId::None) == CueId::None);
		// KeyToId identique au Python (tools/audio/pan_audio.py, valeur relevée par test_audio.py).
		CHECK(KeyToId("gdd_accueil") == 193538255u);
	}

	void TestToolLoopIsImmediate()
	{
		SoundDirectorSettings S;
		S.LocalPlayer = 3;
		SoundDirector D(S);
		D.Tick(1000);
		D.OnGameEvent(Ev(GameEventType::ToolActionStarted, 3, 0, uint64_t(ToolId::HandBroom)));
		auto Cmds = Drain(D);
		// L'ordre part au moment même de l'événement (critère : < 50 ms entre l'appui et le son).
		const SoundCommand* StartPtr = FindOp(Cmds, SoundOp::StartLoop, CueId::ToolHandBroom);
		CHECK(StartPtr != nullptr);
		const SoundCommand Start = StartPtr ? *StartPtr : SoundCommand();
		CHECK(Start.FadeMs < 50);
		CHECK(Start.Handle != 0);
		CHECK(D.GetToolLoopHandle() == Start.Handle);

		D.OnGameEvent(Ev(GameEventType::ToolActionStopped, 3, 0, uint64_t(ToolId::HandBroom)));
		Cmds = Drain(D);
		const SoundCommand* Stop = FindOp(Cmds, SoundOp::StopLoop, CueId::None);
		CHECK(Stop && Stop->Handle == Start.Handle);
		CHECK(D.GetToolLoopHandle() == 0);
	}

	void TestNoSoundFromOtherPlayers()
	{
		SoundDirectorSettings S;
		S.LocalPlayer = 1;
		SoundDirector D(S);
		D.StartHelmetAmbience();
		Drain(D);
		// Rien ne porte le son d'un autre joueur dans le vide.
		D.OnGameEvent(Ev(GameEventType::ToolActionStarted, 2, 0, uint64_t(ToolId::BackpackVacuum)));
		D.OnGameEvent(Ev(GameEventType::DepotUnloaded, 2, 500));
		D.OnGameEvent(Ev(GameEventType::ReserveFull, 2, 500, uint64_t(ToolId::BackpackVacuum)));
		D.OnGameEvent(Ev(GameEventType::ToolEquipped, 2, 0, uint64_t(ToolId::PushBroom)));
		D.OnGameEvent(Ev(GameEventType::SaleCompleted, 2, 10));
		D.OnGameEvent(Ev(GameEventType::HeritageScanned, 2, 1));
		CHECK(Drain(D).empty());
		// Une nouvelle d'équipe s'entend dans le casque de chacun.
		D.OnGameEvent(Ev(GameEventType::PurchaseCompleted, 2, 100, 7));
		auto Cmds = Drain(D);
		CHECK(Count(Cmds, SoundOp::PlayOneShot, CueId::BeepPurchase) == 1);
		// La radio d'un autre joueur ne passe pas dans mon casque (son propre P.É.N.É.L.O.P.E.).
		D.OnGameEvent(Ev(GameEventType::RadioBeep, 2, 0, 1));
		CHECK(Drain(D).empty());
	}

	void TestEveryCommandIsInSuit()
	{
		// Tous les ordres produits visent un son de la banque, donc un des trois canaux.
		SoundDirectorSettings S;
		SoundDirector D(S);
		D.StartHelmetAmbience();
		for (const GameEventInfo& Info : kGameEventInfos)
		{
			for (uint64_t Ref = 0; Ref < 5; ++Ref)
			{
				D.Tick(int64_t(Ref) * 1000);
				D.OnGameEvent(Ev(Info.Type, kNoPlayer, int64_t(CleanRefusal::ForbiddenZone), Ref));
			}
		}
		D.Tick(100000);
		D.OnFootstep({ FootstepKind::Step, 800 }, SurfaceKind::Regolith);
		D.OnFootstep({ FootstepKind::Landing, 900 }, SurfaceKind::Metal);
		auto Cmds = Drain(D);
		CHECK(!Cmds.empty());
		for (const SoundCommand& C : Cmds)
		{
			if (C.Op == SoundOp::PlayOneShot || C.Op == SoundOp::StartLoop)
			{
				const SoundCueInfo* Info = FindCue(C.Cue);
				CHECK(Info != nullptr);
				if (Info && Info->NumVariants > 1) CHECK(C.Variant >= 1 && C.Variant <= Info->NumVariants);
				if (Info && Info->NumVariants <= 1) CHECK(C.Variant == 0);
			}
		}
	}

	void TestRadioSequence()
	{
		VoiceBank Bank;
		const LineId Line = KeyToId("pen_accueil");
		Bank.Add(Line, 4000);
		SoundDirectorSettings S;
		S.LocalPlayer = 1;
		SoundDirector D(S, &Bank);
		D.StartHelmetAmbience();
		Drain(D);

		// E0-6 : Ref 1 et penelope au même instant.
		D.Tick(10000);
		D.OnGameEvent(Ev(GameEventType::RadioBeep, kNoPlayer, 0, 1));
		D.OnGameEvent(Ev(GameEventType::PenelopeLine, kNoPlayer, 250 + 50 + 4000 + 50, Line));
		auto Cmds = Drain(D);
		CHECK(Count(Cmds, SoundOp::PlayOneShot, CueId::QuindarOpen) == 1);  // un seul bip d'ouverture
		CHECK(Count(Cmds, SoundOp::PlayOneShot, CueId::Voice) == 0);        // la voix attend la fin du bip
		CHECK(Count(Cmds, SoundOp::SetGain, CueId::HelmetVentilation) == 1); // le casque s'efface
		CHECK(D.GetRadioState() == RadioState::Opening);

		D.Tick(10299);
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::Voice) == 0);
		D.Tick(10300);
		Cmds = Drain(D);
		const SoundCommand* Voice = FindOp(Cmds, SoundOp::PlayOneShot, CueId::Voice);
		CHECK(Voice && Voice->Line == Line && Voice->Handle != 0);
		CHECK(D.GetRadioState() == RadioState::Speaking);

		// Ref 2 à la fin prévue : bip de fermeture, voix laissée finir.
		D.Tick(10000 + 4350);
		D.OnGameEvent(Ev(GameEventType::RadioBeep, kNoPlayer, 0, 2));
		Cmds = Drain(D);
		CHECK(Count(Cmds, SoundOp::PlayOneShot, CueId::QuindarClose) == 1);
		CHECK(Count(Cmds, SoundOp::StopLoop, CueId::Voice) == 0);
		CHECK(D.GetRadioState() == RadioState::Idle);
		CHECK(Count(Cmds, SoundOp::SetGain, CueId::HelmetVentilation) == 1);  // le casque revient
	}

	void TestRadioCutAndSelfOpen()
	{
		VoiceBank Bank;
		const LineId Line = KeyToId("pen_blague");
		Bank.Add(Line, 6000);
		SoundDirector D(SoundDirectorSettings(), &Bank);

		// penelope sans Ref 1 : le directeur ouvre lui-même.
		D.Tick(0);
		D.OnGameEvent(Ev(GameEventType::PenelopeLine, kNoPlayer, 6350, Line));
		auto Cmds = Drain(D);
		CHECK(Count(Cmds, SoundOp::PlayOneShot, CueId::QuindarOpen) == 1);
		D.Tick(400);
		Cmds = Drain(D);
		const SoundCommand* VoicePtr = FindOp(Cmds, SoundOp::PlayOneShot, CueId::Voice);
		CHECK(VoicePtr != nullptr);
		const uint32_t VoiceHandle = VoicePtr ? VoicePtr->Handle : 0;

		// Ref 2 en avance : coupure (entrée dans le rayon calme d'un site).
		D.Tick(2000);
		D.OnGameEvent(Ev(GameEventType::RadioBeep, kNoPlayer, 0, 2));
		Cmds = Drain(D);
		const SoundCommand* Cut = FindOp(Cmds, SoundOp::StopLoop, CueId::Voice);
		CHECK(Cut && VoiceHandle != 0 && Cut->Handle == VoiceHandle && Cut->FadeMs <= 50);
		CHECK(Count(Cmds, SoundOp::PlayOneShot, CueId::QuindarClose) == 1);
		CHECK(D.GetRadioState() == RadioState::Idle);
	}

	void TestRadioAutoCloseAndUnknownLine()
	{
		SoundDirector D(SoundDirectorSettings(), nullptr);
		// Ligne sans voix générée : bips seulement, au rythme annoncé.
		D.Tick(0);
		D.OnGameEvent(Ev(GameEventType::RadioBeep, kNoPlayer, 0, 1));
		D.OnGameEvent(Ev(GameEventType::PenelopeLine, kNoPlayer, 2350, 1234));
		D.Tick(300);
		auto Cmds = Drain(D);
		CHECK(Count(Cmds, SoundOp::PlayOneShot, CueId::Voice) == 0);
		CHECK(D.GetRadioState() == RadioState::Speaking);
		// Ref 2 n'arrive jamais : fermeture automatique.
		D.Tick(2300);
		CHECK(D.GetRadioState() == RadioState::WaitingClose);
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::QuindarClose) == 0);
		D.Tick(2300 + 1500);
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::QuindarClose) == 1);
		CHECK(D.GetRadioState() == RadioState::Idle);
		// Un Ref 2 tardif ne double pas le bip.
		D.Tick(4500);
		D.OnGameEvent(Ev(GameEventType::RadioBeep, kNoPlayer, 0, 2));
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::QuindarClose) == 0);
		// Mais un bip de fermeture isolé, bien plus tard, se joue.
		D.Tick(20000);
		D.OnGameEvent(Ev(GameEventType::RadioBeep, kNoPlayer, 0, 2));
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::QuindarClose) == 1);
		// Un bip d'ouverture isolé : le canal se referme sans bip.
		D.Tick(30000);
		D.OnGameEvent(Ev(GameEventType::RadioBeep, kNoPlayer, 0, 1));
		Drain(D);
		D.Tick(32000);
		CHECK(D.GetRadioState() == RadioState::Idle);
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::QuindarClose) == 0);
	}

	void TestBeepsAreNotStacked()
	{
		SoundDirector D(SoundDirectorSettings(), nullptr);
		D.Tick(0);
		for (int I = 0; I < 50; ++I)
		{
			D.OnGameEvent(Ev(GameEventType::StrokeRefused, kNoPlayer, int64_t(CleanRefusal::ForbiddenZone), 1));
			D.OnGameEvent(Ev(GameEventType::StrokeRefused, kNoPlayer, int64_t(CleanRefusal::TooFast), 1));
		}
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::BeepRefused) == 1);
		D.Tick(2000);
		D.OnGameEvent(Ev(GameEventType::StrokeRefused, kNoPlayer, int64_t(CleanRefusal::ForbiddenZone), 1));
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::BeepRefused) == 1);
		// Premier m² et outil débloqué dans la même trame : un seul bip de jalon.
		D.OnGameEvent(Ev(GameEventType::FirstSquareMeter, kNoPlayer, 10000));
		D.OnGameEvent(Ev(GameEventType::ToolUnlocked, kNoPlayer, 0, 2));
		CHECK(Count(Drain(D), SoundOp::PlayOneShot, CueId::BeepMilestone) == 1);
	}

	void TestFootsteps()
	{
		FootstepTracker T;
		int Steps = 0;
		// 10 s de marche à 1,1 m/s, trames de 16 ms : ~10 pas.
		for (int I = 0; I < 625; ++I)
		{
			const FootstepEvent E = T.Update({ 16, true, 1100, 0 });
			if (E.Kind == FootstepKind::Step)
			{
				++Steps;
				CHECK(E.Gain >= 600 && E.Gain <= 1000);
			}
		}
		CHECK(Steps >= 9 && Steps <= 11);
		// Immobile : rien.
		for (int I = 0; I < 100; ++I) CHECK(T.Update({ 16, true, 50, 0 }).Kind == FootstepKind::None);
		// Saut lunaire : silence en l'air, atterrissage à l'arrivée.
		for (int I = 0; I < 60; ++I) CHECK(T.Update({ 16, false, 1500, -1800 }).Kind == FootstepKind::None);
		const FootstepEvent Land = T.Update({ 16, true, 1500, 0 });
		CHECK(Land.Kind == FootstepKind::Landing);
		CHECK(Land.Gain > 500 && Land.Gain < 1000);
		// Petite marche descendue : un pas, pas un atterrissage.
		T.Update({ 16, false, 800, -200 });
		CHECK(T.Update({ 16, true, 800, 0 }).Kind == FootstepKind::Step);

		// Directeur : variantes jamais répétées deux fois de suite.
		SoundDirector D(SoundDirectorSettings(), nullptr);
		uint8_t Last = 0;
		for (int I = 0; I < 200; ++I)
		{
			D.OnFootstep({ FootstepKind::Step, 800 }, SurfaceKind::Regolith);
			auto Cmds = Drain(D);
			CHECK(Cmds.size() == 1 && Cmds[0].Cue == CueId::StepRegolith);
			CHECK(Cmds[0].Variant >= 1 && Cmds[0].Variant <= 6 && Cmds[0].Variant != Last);
			Last = Cmds[0].Variant;
		}
		D.OnFootstep({ FootstepKind::Landing, 900 }, SurfaceKind::Regolith);
		CHECK(Drain(D)[0].Cue == CueId::LandingRegolith);
		D.OnFootstep({ FootstepKind::Step, 900 }, SurfaceKind::Metal);
		CHECK(Drain(D)[0].Cue == CueId::StepMetal);
	}

	void TestBreathFollowsEffort()
	{
		SoundDirectorSettings S;
		SoundDirector D(S, nullptr);
		D.StartHelmetAmbience();
		auto Cmds = Drain(D);
		const SoundCommand* Breath = FindOp(Cmds, SoundOp::StartLoop, CueId::HelmetBreathing);
		CHECK(Breath && Breath->Gain == S.BreathRestGain);
		CHECK(FindOp(Cmds, SoundOp::StartLoop, CueId::HelmetVentilation) != nullptr);
		D.OnGameEvent(Ev(GameEventType::ToolActionStarted, kNoPlayer, 0, uint64_t(ToolId::Toothbrush)));
		Cmds = Drain(D);
		const SoundCommand* Up = FindOp(Cmds, SoundOp::SetGain, CueId::HelmetBreathing);
		CHECK(Up && Up->Gain == kPermilOne);
		D.StopAll();
		Cmds = Drain(D);
		CHECK(Count(Cmds, SoundOp::StopLoop, CueId::HelmetBreathing) == 1);
		CHECK(Count(Cmds, SoundOp::StopLoop, CueId::HelmetVentilation) == 1);
	}
}

int main()
{
	TestCueTable();
	TestToolLoopIsImmediate();
	TestNoSoundFromOtherPlayers();
	TestEveryCommandIsInSuit();
	TestRadioSequence();
	TestRadioCutAndSelfOpen();
	TestRadioAutoCloseAndUnknownLine();
	TestBeepsAreNotStacked();
	TestFootsteps();
	TestBreathFollowsEffort();
	if (Failures)
	{
		std::printf("%d échec(s)\n", Failures);
		return EXIT_FAILURE;
	}
	std::printf("son ère 0 : OK (%zu sons dans la banque)\n", kNumSoundCues);
	return EXIT_SUCCESS;
}
