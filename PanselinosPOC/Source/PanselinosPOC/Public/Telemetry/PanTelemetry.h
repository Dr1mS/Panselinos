// Pansélinos - Télémétrie de playtest (lot E0-11) : journal de session.
//
// C++17 pur, sans Unreal. Un SessionRecorder écoute le bus d'événements de
// l'ère 0 (contrat 6), les touches du joueur local et sa vitesse, et écrit une
// ligne JSON par fait dans un journal (JSON Lines). tools/playtest/rapport_session.py
// en tire les mesures de la gate de la slice : temps au premier m², à 10³ m²
// et à l'autolaveuse, plus long intervalle sans déblocage, part du temps passé
// à se déplacer sans action, touches distinctes.
//
// Le journal ne contient ni nom de joueur, ni chemin, ni réglage du moteur :
// rien qui identifie une personne, et jamais le jeton Cesium.
//
// Format : docs/playtest/journal.md. Toute ligne porte « tr », le temps réel
// en ms depuis le début de la session sur cette machine ; un événement de jeu
// porte aussi « t », son instant de jeu (horloge de l'hôte).
#pragma once

#include "Contracts/PanGameEvents.h"

#include <cstdint>
#include <functional>
#include <map>
#include <string>

namespace Pan::Telemetry
{
	/** Version du format du journal. Un champ ajouté ne l'incrémente pas ; un champ retiré ou changé de sens, si. */
	constexpr uint32_t kLogFormat = 1;

	/** Où partent les lignes (fichier sous Unreal, mémoire dans les tests). */
	class ILogWriter
	{
	public:
		virtual ~ILogWriter() = default;
		/** Une ligne complète, sans le saut de ligne final (le rédacteur l'ajoute). UTF-8. */
		virtual void WriteLine(const std::string& Line) = 0;
		/** Pousse sur le disque ce qui est écrit (appelé après chaque jalon : un plantage ne perd pas les mesures). */
		virtual void Flush() = 0;
	};

	/** Ce qu'on sait de la session au départ. Aucun nom de personne. */
	struct SessionInfo
	{
		std::string SessionKey;   // identifiant de la partie, le même sur toutes les machines (ex. graine + heure de l'hôte)
		std::string StartUtc;     // ISO 8601
		std::string Build;        // version du jeu ou commit
		std::string Map;          // nom de la carte
		Contracts::PlayerId LocalPlayer = Contracts::kNoPlayer;
		bool bIsHost = false;
		uint32_t PlayersAtStart = 1;
	};

	/** Seuils du classement de l'activité. Proposition E0-11, à caler au premier playtest. */
	struct ActivitySettings
	{
		/** Au-delà, le joueur se déplace (0,3 m/s : un pas lent en gravité lunaire). */
		int32_t MovingSpeedMmPerS = 300;
		/** Un événement d'action du joueur (dépôt, achat, scan, outil équipé) compte comme action pendant ce délai. */
		int64_t ActionGraceMs = 3000;
		/** Un trou plus long entre deux échantillons (pause, chargement) compte comme absence, pas comme jeu. */
		int64_t MaxSampleGapMs = 5000;
		/** Période des lignes « activite » cumulées. */
		int64_t ActivityLinePeriodMs = 10000;
	};

	/** Temps cumulés du joueur local, en ms réelles. */
	struct ActivityTotals
	{
		int64_t ActionMs = 0;        // outil en marche, ou action récente
		int64_t MovingIdleMs = 0;    // se déplace sans action (seuil du document de gameplay : < 20 % de la session)
		int64_t StillIdleMs = 0;     // immobile sans action
		int64_t AbsentMs = 0;        // trous d'échantillonnage (pause, chargement)

		// Images par seconde sur le temps joué (gate : 60 ips en 1440p, GDD §8.2).
		int64_t Frames = 0;          // images comptées pendant les échantillons qui en portent
		int64_t FramesMs = 0;        // durée de ces échantillons
		int32_t MinFps = -1;         // plus bas débit d'un échantillon ; -1 tant qu'aucun
		int64_t Below60Ms = 0;       // temps passé sous 60 ips
		int64_t Below30Ms = 0;       // temps passé sous 30 ips

		int64_t PlayedMs() const { return ActionMs + MovingIdleMs + StillIdleMs; }
	};

	class SessionRecorder final : public Contracts::IGameEventSink
	{
	public:
		/** NowMs : horloge réelle monotone en ms (FPlatformTime sous Unreal, horloge factice dans les tests). */
		SessionRecorder(ILogWriter& InWriter, std::function<int64_t()> InNowMs, ActivitySettings InSettings = {});

		/** Écrit l'en-tête. Rien n'est écrit avant. */
		void Begin(const SessionInfo& Info);

		/** Événement du bus (contrat 6). Ignoré avant Begin et après End. */
		void OnGameEvent(const Contracts::GameEvent& Event) override;

		/** Une touche ou un bouton enfoncé par le joueur local (nom stable du moteur : « W », « LeftMouseButton »,
		 *  « Gamepad_FaceButton_Bottom »). Les répétitions automatiques ne doivent pas être transmises. */
		void OnInput(const char* KeyName);

		/** Vitesse du joueur local, à appeler au moins une fois par seconde. Classe le temps écoulé depuis l'appel
		 *  précédent. FramesSinceLastSample : images affichées depuis cet appel (-1 si inconnu). */
		void SampleLocalPlayer(int32_t SpeedMmPerS, int32_t FramesSinceLastSample = -1);

		/** Écrit la ligne de fin (touches, activité) et pousse le journal. Idempotent. */
		void End();

		bool IsRecording() const { return bBegun && !bEnded; }
		const ActivityTotals& Activity() const { return Totals; }
		/** Touches distinctes et nombre d'appuis. */
		const std::map<std::string, int64_t>& Keys() const { return KeyPresses; }
		int64_t ElapsedMs() const;

		/** Texte JSON échappé entre guillemets (exposé pour les tests). */
		static std::string JsonString(const std::string& Text);

	private:
		bool IsLocalAction(const Contracts::GameEvent& Event) const;
		void WriteActivityLine(const char* Kind);
		std::string ActivityJson() const;

		ILogWriter& Writer;
		std::function<int64_t()> NowMs;
		ActivitySettings Settings;
		SessionInfo Session;

		bool bBegun = false;
		bool bEnded = false;
		int64_t StartMs = 0;
		int64_t LastSampleMs = -1;
		int64_t LastActionMs = INT64_MIN / 2;
		int64_t NextActivityLineMs = 0;
		bool bToolActive = false;
		ActivityTotals Totals;
		std::map<std::string, int64_t> KeyPresses;
	};
}
