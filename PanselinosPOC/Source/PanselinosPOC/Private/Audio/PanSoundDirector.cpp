// Pansélinos - Son de l'ère 0 (lot E0-9) : directeur de son.
#include "Audio/PanSoundDirector.h"

#include "Contracts/PanCleaning.h"

#include <algorithm>

namespace Pan::Audio
{
	using namespace Pan::Contracts;

	namespace
	{
		constexpr uint32_t kAmbienceFadeInMs = 500;
		constexpr int64_t kLateCloseIgnoreMs = 3000;  // Ref 2 tardif après une fermeture automatique
	}

	SoundDirector::SoundDirector(const SoundDirectorSettings& InSettings, const VoiceBank* InVoices)
		: Settings(InSettings)
		, Voices(InVoices)
	{
	}

	bool SoundDirector::IsMine(const GameEvent& Event) const
	{
		return Settings.LocalPlayer == kNoPlayer || Event.Player == Settings.LocalPlayer;
	}

	void SoundDirector::DrainCommands(std::vector<SoundCommand>& Out)
	{
		Out.insert(Out.end(), Pending.begin(), Pending.end());
		Pending.clear();
	}

	uint8_t SoundDirector::NextVariant(CueId Cue)
	{
		const SoundCueInfo* Info = FindCue(Cue);
		if (!Info || Info->NumVariants <= 1) return 0;
		// xorshift32 : jamais deux fois la même variante de suite.
		RandomState ^= RandomState << 13;
		RandomState ^= RandomState >> 17;
		RandomState ^= RandomState << 5;
		const uint16_t Key = static_cast<uint16_t>(Cue);
		const uint8_t Last = LastVariant.count(Key) ? LastVariant[Key] : 0;
		uint8_t V = static_cast<uint8_t>(1 + RandomState % Info->NumVariants);
		if (V == Last) V = static_cast<uint8_t>(1 + V % Info->NumVariants);
		LastVariant[Key] = V;
		return V;
	}

	void SoundDirector::PlayOneShot(CueId Cue, Permil Gain)
	{
		SoundCommand C;
		C.Op = SoundOp::PlayOneShot;
		C.Cue = Cue;
		C.Variant = NextVariant(Cue);
		C.Gain = Gain;
		Push(C);
	}

	void SoundDirector::PlayBeep(CueId Cue)
	{
		const uint16_t Key = static_cast<uint16_t>(Cue);
		const auto It = LastBeepMs.find(Key);
		if (It != LastBeepMs.end() && Now - It->second < int64_t(Settings.BeepMinIntervalMs)) return;
		LastBeepMs[Key] = Now;
		PlayOneShot(Cue);
	}

	// ------------------------------------------------------------------------
	// Casque
	// ------------------------------------------------------------------------

	void SoundDirector::StartHelmetAmbience()
	{
		const Permil Duck = bDucked ? Settings.DuckGain : kPermilOne;
		if (VentLoop == 0)
		{
			VentLoop = NewHandle();
			Push({ SoundOp::StartLoop, CueId::HelmetVentilation, 0, VentLoop, 0, Duck, kAmbienceFadeInMs });
		}
		if (BreathLoop == 0)
		{
			BreathLoop = NewHandle();
			const Permil Breath = ComposePermil(ToolLoop ? kPermilOne : Settings.BreathRestGain, Duck);
			Push({ SoundOp::StartLoop, CueId::HelmetBreathing, 0, BreathLoop, 0, Breath, kAmbienceFadeInMs });
		}
	}

	void SoundDirector::SetDuck(bool bDuck)
	{
		if (bDuck == bDucked) return;
		bDucked = bDuck;
		const Permil Duck = bDucked ? Settings.DuckGain : kPermilOne;
		if (VentLoop) Push({ SoundOp::SetGain, CueId::HelmetVentilation, 0, VentLoop, 0, Duck, Settings.DuckFadeMs });
		if (BreathLoop)
		{
			const Permil Breath = ComposePermil(ToolLoop ? kPermilOne : Settings.BreathRestGain, Duck);
			Push({ SoundOp::SetGain, CueId::HelmetBreathing, 0, BreathLoop, 0, Breath, Settings.DuckFadeMs });
		}
		if (ToolLoop) Push({ SoundOp::SetGain, CueId::None, 0, ToolLoop, 0, Duck, Settings.DuckFadeMs });
	}

	// ------------------------------------------------------------------------
	// Outils
	// ------------------------------------------------------------------------

	void SoundDirector::StartTool(ToolId Tool)
	{
		if (ToolLoop) StopTool();
		const CueId Cue = ToolCue(Tool);
		if (Cue == CueId::None) return;
		ToolLoop = NewHandle();
		const Permil Duck = bDucked ? Settings.DuckGain : kPermilOne;
		Push({ SoundOp::StartLoop, Cue, 0, ToolLoop, 0, Duck, Settings.ToolFadeInMs });
		if (BreathLoop) Push({ SoundOp::SetGain, CueId::HelmetBreathing, 0, BreathLoop, 0, Duck, Settings.BreathUpFadeMs });
	}

	void SoundDirector::StopTool()
	{
		if (!ToolLoop) return;
		Push({ SoundOp::StopLoop, CueId::None, 0, ToolLoop, 0, 0, Settings.ToolFadeOutMs });
		ToolLoop = 0;
		if (BreathLoop)
		{
			const Permil Breath = ComposePermil(Settings.BreathRestGain, bDucked ? Settings.DuckGain : kPermilOne);
			Push({ SoundOp::SetGain, CueId::HelmetBreathing, 0, BreathLoop, 0, Breath, Settings.BreathDownFadeMs });
		}
	}

	// ------------------------------------------------------------------------
	// Radio
	// ------------------------------------------------------------------------

	void SoundDirector::OpenChannel()
	{
		PlayOneShot(CueId::QuindarOpen);
		Radio = RadioState::Opening;
		OpenStartMs = Now;
		bLineAttached = false;
		bHasVoice = false;
		CurrentLine = 0;
		VoiceHandle = 0;
		SetDuck(true);
	}

	void SoundDirector::CloseChannel(bool bPlayBeep)
	{
		if (bPlayBeep) PlayOneShot(CueId::QuindarClose);
		Radio = RadioState::Idle;
		bLineAttached = false;
		bHasVoice = false;
		CurrentLine = 0;
		VoiceHandle = 0;
		SetDuck(false);
	}

	void SoundDirector::CutVoice()
	{
		if (Radio == RadioState::Speaking && VoiceHandle)
		{
			Push({ SoundOp::StopLoop, CueId::Voice, 0, VoiceHandle, CurrentLine, 0, Settings.CutFadeMs });
		}
		VoiceHandle = 0;
	}

	void SoundDirector::OnRadioOpen()
	{
		if (Radio != RadioState::Idle) CutVoice();  // ligne précédente jamais fermée
		OpenChannel();
	}

	void SoundDirector::OnPenelopeLine(const GameEvent& Event)
	{
		const bool bSameOpening = Radio == RadioState::Opening && !bLineAttached && Now - OpenStartMs <= int64_t(Settings.SameInstantMs);
		if (!bSameOpening)
		{
			if (Radio != RadioState::Idle) CutVoice();
			OpenChannel();
		}
		CurrentLine = static_cast<LineId>(Event.Ref);
		uint32_t VoiceMs = 0;
		bHasVoice = Voices && Voices->Find(CurrentLine, VoiceMs);
		if (!bHasVoice)
		{
			// Pas de voix (ligne ajoutée sans régénération) : on garde le rythme annoncé par E0-6,
			// le sous-titre reste.
			const int64_t Overhead = int64_t(Settings.QuindarMs) + 2 * int64_t(Settings.GapMs);
			VoiceMs = static_cast<uint32_t>(std::max<int64_t>(0, Event.Value - Overhead));
		}
		bLineAttached = true;
		VoiceStartMs = OpenStartMs + Settings.QuindarMs + Settings.GapMs;
		VoiceEndMs = VoiceStartMs + VoiceMs;
		Tick(Now);  // la voix peut déjà être due
	}

	void SoundDirector::OnRadioClose()
	{
		switch (Radio)
		{
		case RadioState::Idle:
			if (Now - LastAutoCloseMs >= kLateCloseIgnoreMs) PlayOneShot(CueId::QuindarClose);
			break;
		case RadioState::Opening:
			CloseChannel(true);
			break;
		case RadioState::Speaking:
			if (Now + int64_t(Settings.EarlyCloseMarginMs) < VoiceEndMs) CutVoice();  // coupure
			CloseChannel(true);
			break;
		case RadioState::WaitingClose:
			CloseChannel(true);
			break;
		}
	}

	void SoundDirector::Tick(int64_t NowMs)
	{
		Now = std::max(Now, NowMs);
		switch (Radio)
		{
		case RadioState::Idle:
			break;
		case RadioState::Opening:
			if (bLineAttached && Now >= VoiceStartMs)
			{
				Radio = RadioState::Speaking;
				if (bHasVoice)
				{
					VoiceHandle = NewHandle();
					Push({ SoundOp::PlayOneShot, CueId::Voice, 0, VoiceHandle, CurrentLine, kPermilOne, 0 });
				}
			}
			else if (!bLineAttached && Now >= OpenStartMs + int64_t(Settings.OrphanOpenMs))
			{
				CloseChannel(false);  // bip d'ouverture isolé
			}
			break;
		case RadioState::Speaking:
			if (Now >= VoiceEndMs) Radio = RadioState::WaitingClose;
			break;
		case RadioState::WaitingClose:
			if (Now >= VoiceEndMs + int64_t(Settings.AutoCloseAfterMs))
			{
				CloseChannel(true);
				LastAutoCloseMs = Now;
			}
			break;
		}
		if (Radio == RadioState::Speaking && Now >= VoiceEndMs) Radio = RadioState::WaitingClose;
	}

	// ------------------------------------------------------------------------
	// Pas
	// ------------------------------------------------------------------------

	void SoundDirector::OnFootstep(const FootstepEvent& Step, SurfaceKind Surface)
	{
		if (Step.Kind == FootstepKind::None) return;
		CueId Cue = Surface == SurfaceKind::Metal ? CueId::StepMetal : CueId::StepRegolith;
		if (Step.Kind == FootstepKind::Landing && Surface == SurfaceKind::Regolith) Cue = CueId::LandingRegolith;
		PlayOneShot(Cue, Step.Gain);
	}

	void SoundDirector::StopAll()
	{
		StopTool();
		CutVoice();
		if (BreathLoop) Push({ SoundOp::StopLoop, CueId::HelmetBreathing, 0, BreathLoop, 0, 0, Settings.ToolFadeOutMs });
		if (VentLoop) Push({ SoundOp::StopLoop, CueId::HelmetVentilation, 0, VentLoop, 0, 0, Settings.ToolFadeOutMs });
		BreathLoop = 0;
		VentLoop = 0;
		Radio = RadioState::Idle;
		bLineAttached = false;
		bDucked = false;
		CurrentLine = 0;
	}

	// ------------------------------------------------------------------------
	// Événements
	// ------------------------------------------------------------------------

	void SoundDirector::OnGameEvent(const GameEvent& Event)
	{
		const bool bMine = IsMine(Event);
		switch (Event.Type)
		{
		// Contacts du joueur local.
		case GameEventType::ToolActionStarted:
			if (bMine) StartTool(static_cast<ToolId>(Event.Ref));
			break;
		case GameEventType::ToolActionStopped:
			if (bMine) StopTool();
			break;
		case GameEventType::ToolEquipped:
			if (bMine)
			{
				StopTool();
				PlayBeep(CueId::BeepToolEquipped);
			}
			break;
		case GameEventType::DepotUnloaded:
			if (bMine) PlayOneShot(CueId::DepotUnload);
			break;

		// Bips personnels.
		case GameEventType::ReserveFull:
			if (bMine) PlayBeep(CueId::BeepReserveFull);
			break;
		case GameEventType::StrokeRefused:
			// L'outil se coupe dans le périmètre d'un site (document de gameplay) : un bip, pas une rafale.
			if (bMine && Event.Value == int64_t(CleanRefusal::ForbiddenZone) && Now - LastRefusedMs >= int64_t(Settings.RefusedBeepCooldownMs))
			{
				LastRefusedMs = Now;
				PlayBeep(CueId::BeepRefused);
			}
			break;
		case GameEventType::SaleCompleted:
			if (bMine) PlayBeep(CueId::BeepSale);
			break;
		case GameEventType::PurchaseRefused:
			if (bMine) PlayBeep(CueId::BeepRefused);
			break;
		case GameEventType::HeritageScanned:
			if (bMine) PlayBeep(CueId::BeepScan);
			break;

		// Nouvelles d'équipe : tout le monde les entend dans son casque.
		case GameEventType::PurchaseCompleted:
			PlayBeep(CueId::BeepPurchase);
			break;
		case GameEventType::FirstSquareMeter:
		case GameEventType::CleanedAreaMilestone:
		case GameEventType::ToolUnlocked:
		case GameEventType::MachineUnlocked:
			PlayBeep(CueId::BeepMilestone);
			break;
		case GameEventType::ObjectiveCompleted:
			PlayBeep(CueId::BeepObjective);
			break;

		// Radio.
		case GameEventType::PenelopeLine:
			if (Event.Player == kNoPlayer || bMine) OnPenelopeLine(Event);
			break;
		case GameEventType::RadioBeep:
			if (Event.Player == kNoPlayer || bMine)
			{
				if (Event.Ref == 1) OnRadioOpen();
				else if (Event.Ref == 2) OnRadioClose();
			}
			break;

		default:
			break;  // pas de son : session, cellules, sites, objectifs commencés, etc.
		}
	}
}
