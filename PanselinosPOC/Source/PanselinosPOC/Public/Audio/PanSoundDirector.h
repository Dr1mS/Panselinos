// Pansélinos - Son de l'ère 0 (lot E0-9)
// Directeur de son : événements de jeu -> ordres de lecture.
//
// Il écoute le bus d'événements (contrat 6, PanGameEvents.h) et produit des
// SoundCommand que la colle Unreal (UPanSoundComponent) exécute. Il ne joue
// que ce que le joueur local peut entendre dans le vide (GDD §6) :
// - ses propres contacts (son outil, ses pas, la caisse du dépôt qu'il vide) ;
// - les bips de son casque (les siens, et ceux des nouvelles d'équipe :
//   achat, jalon, objectif) ;
// - la radio : P.É.N.É.L.O.P.E. et les bips Quindar.
// L'outil ou les pas d'un autre joueur ne s'entendent jamais : il n'y a pas
// d'air pour les porter.
//
// Radio (protocole convenu avec E0-6) : bip_radio Ref 1 et penelope arrivent
// au même instant ; le directeur joue le bip d'ouverture puis la voix ;
// bip_radio Ref 2 arrive à la fin prévue (TimeMs + Value de penelope) et
// déclenche le bip de fermeture. Ref 2 en avance sur la fin de la voix est une
// coupure (entrée dans le rayon calme d'un site) : la voix s'arrête. Le
// directeur ouvre lui-même le canal si penelope arrive sans Ref 1, et le ferme
// lui-même si Ref 2 n'arrive pas.
//
// C++17 pur, sans Unreal ; horloge locale en ms fournie par Tick.
#pragma once

#include "Audio/PanFootsteps.h"
#include "Audio/PanSoundCues.h"
#include "Contracts/PanGameEvents.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace Pan::Audio
{
	enum class SoundOp : uint8_t
	{
		PlayOneShot = 0,  // Cue, Variant, Gain (Voice : Line et Handle)
		StartLoop = 1,    // Cue, Handle, Gain, FadeMs (fondu d'entrée)
		StopLoop = 2,     // Handle, FadeMs (fondu de sortie) ; arrête aussi une voix
		SetGain = 3,      // Handle, Gain, FadeMs (boucle ou voix en cours)
	};

	struct SoundCommand
	{
		SoundOp Op = SoundOp::PlayOneShot;
		CueId Cue = CueId::None;
		uint8_t Variant = 0;              // 1..NumVariants si la banque en a plusieurs, sinon 0
		uint32_t Handle = 0;              // boucles et voix ; 0 pour un son ponctuel
		Contracts::LineId Line = 0;       // Cue == Voice
		Contracts::Permil Gain = Contracts::kPermilOne;
		uint32_t FadeMs = 0;
	};

	/** Durées des voix, lues dans Data/Audio/voix_penelope.json par la colle. */
	class VoiceBank
	{
	public:
		void Add(Contracts::LineId Line, uint32_t VoiceMs) { VoiceMsByLine[Line] = VoiceMs; }
		bool Find(Contracts::LineId Line, uint32_t& OutVoiceMs) const
		{
			const auto It = VoiceMsByLine.find(Line);
			if (It == VoiceMsByLine.end()) return false;
			OutVoiceMs = It->second;
			return true;
		}
		size_t Num() const { return VoiceMsByLine.size(); }

	private:
		std::unordered_map<Contracts::LineId, uint32_t> VoiceMsByLine;
	};

	struct SoundDirectorSettings
	{
		/** Joueur local. kNoPlayer : partie seule ou test, tous les événements personnels sont à lui. */
		Contracts::PlayerId LocalPlayer = Contracts::kNoPlayer;

		// Radio (doit correspondre à tools/audio/make_voice.py).
		uint32_t QuindarMs = 250;
		uint32_t GapMs = 50;
		uint32_t SameInstantMs = 100;     // Ref 1 et penelope à moins de ça : même ouverture
		uint32_t EarlyCloseMarginMs = 150;// Ref 2 plus tôt que fin de voix - marge : coupure
		uint32_t AutoCloseAfterMs = 1500; // sans Ref 2 après la voix, on ferme soi-même
		uint32_t OrphanOpenMs = 2000;     // Ref 1 sans ligne : le canal se referme sans bip
		uint32_t CutFadeMs = 30;
		Contracts::Permil DuckGain = 500; // casque atténué de 6 dB pendant la radio
		uint32_t DuckFadeMs = 150;

		// Outils.
		uint32_t ToolFadeInMs = 10;       // l'appui s'entend en moins de 50 ms (critère du lot)
		uint32_t ToolFadeOutMs = 80;

		// Casque.
		Contracts::Permil BreathRestGain = 700;
		uint32_t BreathUpFadeMs = 2000;   // on s'essouffle en travaillant (Proposition)
		uint32_t BreathDownFadeMs = 4000;
		uint32_t BeepMinIntervalMs = 120; // un même bip n'est pas empilé
		uint32_t RefusedBeepCooldownMs = 2000;
	};

	enum class RadioState : uint8_t
	{
		Idle = 0,
		Opening = 1,      // bip d'ouverture, voix à venir
		Speaking = 2,     // voix en cours
		WaitingClose = 3, // voix finie, on attend Ref 2
	};

	class SoundDirector final : public Contracts::IGameEventSink
	{
	public:
		explicit SoundDirector(const SoundDirectorSettings& InSettings, const VoiceBank* InVoices = nullptr);

		// --- Entrées -----------------------------------------------------------
		void OnGameEvent(const Contracts::GameEvent& Event) override;
		/** Horloge locale (ms, croissante) ; à appeler à chaque trame avant ou après les événements. */
		void Tick(int64_t NowMs);
		/** Un pas ou un atterrissage (FootstepTracker) sur la surface donnée. */
		void OnFootstep(const FootstepEvent& Step, SurfaceKind Surface);
		/** Respiration et ventilation du casque, une fois le joueur local en jeu. */
		void StartHelmetAmbience();
		/** Arrête tout (fin de partie, changement de pion). */
		void StopAll();

		// --- Sorties -----------------------------------------------------------
		/** Ajoute à Out les ordres produits depuis l'appel précédent. */
		void DrainCommands(std::vector<SoundCommand>& Out);

		// --- État (tests, débogage) --------------------------------------------
		RadioState GetRadioState() const { return Radio; }
		uint32_t GetToolLoopHandle() const { return ToolLoop; }
		Contracts::LineId GetCurrentLine() const { return CurrentLine; }

	private:
		bool IsMine(const Contracts::GameEvent& Event) const;
		void Push(const SoundCommand& Command) { Pending.push_back(Command); }
		void PlayBeep(CueId Cue);
		void PlayOneShot(CueId Cue, Contracts::Permil Gain = Contracts::kPermilOne);
		uint8_t NextVariant(CueId Cue);
		uint32_t NewHandle() { return ++LastHandle; }

		void StartTool(Contracts::ToolId Tool);
		void StopTool();

		void OnRadioOpen();
		void OnPenelopeLine(const Contracts::GameEvent& Event);
		void OnRadioClose();
		void OpenChannel();
		void CloseChannel(bool bPlayBeep);
		void CutVoice();
		void SetDuck(bool bDucked);

		SoundDirectorSettings Settings;
		const VoiceBank* Voices = nullptr;
		std::vector<SoundCommand> Pending;
		int64_t Now = 0;
		uint32_t LastHandle = 0;
		uint32_t RandomState = 0x9E3779B9u;

		uint32_t ToolLoop = 0;
		uint32_t BreathLoop = 0;
		uint32_t VentLoop = 0;

		std::unordered_map<uint16_t, int64_t> LastBeepMs;
		std::unordered_map<uint16_t, uint8_t> LastVariant;
		int64_t LastRefusedMs = -1000000;

		RadioState Radio = RadioState::Idle;
		bool bDucked = false;
		bool bLineAttached = false;
		Contracts::LineId CurrentLine = 0;
		bool bHasVoice = false;
		uint32_t VoiceHandle = 0;
		int64_t OpenStartMs = 0;
		int64_t VoiceStartMs = 0;
		int64_t VoiceEndMs = 0;
		int64_t LastAutoCloseMs = -1000000;
	};
}
