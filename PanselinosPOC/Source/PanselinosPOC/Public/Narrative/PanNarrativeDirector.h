// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Directeur du récit : chaîne d'objectifs de l'ère 0 et sélecteur de lignes.
//
// C++17 pur, aucun en-tête Unreal : testé hors moteur (tools/narrative/).
//
// Ce qu'il fait :
// - Chaîne d'objectifs (Proposition : les contrats du siège servent de tutoriel,
//   sans tutoriel séparé). L'hôte (rôle Authority) fait autorité : il évalue les
//   conditions et publie objectif_debut / objectif_fin. Les clients (rôle Mirror)
//   suivent ces événements. Les conditions ne lisent que des faits connus de
//   l'hôte : événements de portée Host et surface de l'équipe.
// - Sélecteur de lignes, sur chaque machine (portée Local) : une seule ligne à
//   la fois, au moins 20 s entre deux débuts de ligne, file par priorité avec
//   durée de validité (une annonce d'objectif reste valable tant que son
//   objectif est courant), variantes groupées pour ne pas répéter la même
//   phrase, aucune ligne humoristique dans le rayon calme d'un site
//   historique (GDD §6, 50 m) : une ligne humoristique ne commence qu'au-delà du
//   rayon calme plus une marge, et elle est coupée si le joueur y entre pendant
//   qu'elle passe.
// - Radio : bip_radio Ref 1 et penelope (Value = durée en ms) au début de la
//   ligne, bip_radio Ref 2 à sa fin. Un bip Ref 2 émis avant la fin prévue est
//   une coupure (E0-9 coupe la voix).
//
// Branchement : le directeur est abonné au bus (IGameEventSink) et publie sur
// une sortie, qui doit être ce même bus : il réagit à ses propres
// objectif_debut quand ils lui reviennent. Sans sortie, il se les renvoie
// lui-même. Il publie toujours en dehors de sa propre réception (file de
// sortie vidée à la fin de chaque appel), donc sans réentrance dangereuse.
//
// Temps : horloge de jeu de l'hôte (GameTimeMs). Les lignes ne commencent que
// dans Tick(), après le traitement de tous les événements du même instant :
// l'hôte et les clients prennent donc les mêmes décisions dans les cascades.
#pragma once

#include "Narrative/PanNarrativeData.h"

#include <map>
#include <string>
#include <vector>

namespace Pan::Narrative
{
	enum class DirectorRole : uint8_t
	{
		Authority = 0,  // hôte qui tient la chaîne d'objectifs (GDD §4.1)
		Mirror = 1,     // client : suit objectif_debut / objectif_fin
	};

	/** Une ligne jouée : journal de session, tests, télémétrie (E0-11). */
	struct PlayedLine
	{
		Ct::LineId Line = 0;
		Ct::GameTimeMs StartMs = 0;
		uint32_t DurationMs = 0;     // durée prévue
		Ct::GameTimeMs EndMs = 0;    // fin réelle (fin prévue, ou coupure)
		bool bCut = false;
		bool bHumorous = false;
	};

	/** État de la chaîne, à sauvegarder (hôte) ou à transmettre à un joueur qui
	 *  arrive en cours de partie (E0-10). */
	struct ChainSave
	{
		int32_t CurrentIndex = -1;          // -1 : pas commencée ; nombre d'objectifs : terminée
		Ct::AreaCm2 TeamCleanedCm2 = 0;
		std::vector<std::pair<uint64_t, int64_t>> Counts;  // faits comptés (clé interne, nombre)
	};

	class NarrativeDirector final : public Ct::IGameEventSink, public Ct::INarrativeView
	{
	public:
		/** Data doit vivre plus longtemps que le directeur. */
		NarrativeDirector(const NarrativeData& InData, DirectorRole InRole, Ct::PlayerId InLocalPlayer);

		// --- Branchements ---------------------------------------------------

		/** Sortie des événements émis (le bus). nullptr : renvoi interne. */
		void SetOutput(Ct::IGameEventSink* InOutput) { Output = InOutput; }

		/** Sites patrimoniaux (E0-8, IHeritageQuery::GetSites). Chaque site devient
		 *  aussi une ancre de marqueur portant sa clé. */
		void SetSites(const std::vector<Ct::HeritageSite>& InSites);

		/** Ancre nommée pour les marqueurs (« depot », « chantier »...), repère lune-fixe. */
		void SetAnchor(const std::string& Key, const Ct::Vec3d& Where);

		/** Durées réelles des voix (E0-9) ; à défaut, durée estimée depuis le texte. */
		void SetVoiceDurations(const std::vector<VoiceDuration>& Durations);

		// --- Entrées --------------------------------------------------------

		/** Drapeau d'état lu par les conditions « si » / « sauf » des lignes
		 *  (lot E0-23, Proposition). Posé par la colle sur chaque machine, par
		 *  exemple « nuit_pas_de_tir » (HubArt : Soleil sous l'horizon au pas de
		 *  tir). Un drapeau jamais posé est baissé. */
		void SetFlag(const std::string& Key, bool bOn);
		bool IsFlagSet(const std::string& Key) const;

		void SetLocalPlayerPosition(const Ct::Vec3d& Where);
		void SetTeamCleanedCm2(Ct::AreaCm2 Cm2);

		/** Démarre la chaîne (Authority). Fait aussi à la réception de session_debut. */
		void StartChain(Ct::GameTimeMs Now);

		/** À appeler à chaque image (ou plus rarement) avec l'horloge de jeu. */
		void Tick(Ct::GameTimeMs Now);

		void OnGameEvent(const Ct::GameEvent& Event) override;

		// --- Vues (E0-7, E0-9) ----------------------------------------------

		bool GetCurrentObjective(Ct::ObjectiveView& Out) const override;
		bool GetActiveLine(Ct::PenelopeLineView& Out) const override;

		/** Définition de l'objectif courant (unité, type de marqueur), nullptr s'il n'y en a pas. */
		const ObjectiveDef* GetCurrentObjectiveDef() const;
		int GetCurrentObjectiveIndex() const { return CurrentIndex; }
		bool IsChainFinished() const { return CurrentIndex >= static_cast<int>(Data.Objectives.size()); }

		/** Le joueur local est dans le rayon calme d'un site (strict, 50 m). */
		bool IsInQuietZone() const;
		/** Une ligne humoristique ne peut pas commencer (rayon calme + marge). */
		bool IsHumorBlocked() const;

		const std::vector<PlayedLine>& GetHistory() const { return History; }
		uint32_t GetLineDurationMs(const LineDef& Line) const;

		// --- Sauvegarde -----------------------------------------------------

		ChainSave SaveChain() const;
		/** Authority : reprend la chaîne (et la réévalue au prochain Tick) ;
		 *  Mirror : se place sur l'objectif de l'hôte, sans rien émettre. */
		void LoadChain(const ChainSave& Save, Ct::GameTimeMs Now);

	private:
		struct Pending
		{
			size_t LineIndex = 0;
			Ct::GameTimeMs EnqueuedMs = 0;
			Ct::GameTimeMs ExpiresMs = 0;
			Ct::ObjectiveId BoundObjective = 0;  // annonce d'objectif : périmée si l'objectif n'est plus courant
			uint64_t Seq = 0;
		};

		struct LineState
		{
			bool bPlayed = false;
			Ct::GameTimeMs LastStartMs = 0;
			uint32_t VoiceDurationMs = 0;   // 0 : estimation
		};

		const NarrativeData& Data;
		const DirectorRole Role;
		const Ct::PlayerId LocalPlayer;
		Ct::IGameEventSink* Output = nullptr;

		Ct::GameTimeMs Now = 0;
		bool bHasTicked = false;
		Ct::GameTimeMs FirstTickMs = 0;

		// Faits (comptés sur chaque machine à partir des événements reçus).
		Ct::AreaCm2 TeamCleanedCm2 = 0;
		std::map<uint64_t, int64_t> Counts;

		// Chaîne d'objectifs.
		int CurrentIndex = -1;
		Ct::GameTimeMs ObjectiveStartMs = 0;
		Ct::GameTimeMs LastProgressMs = 0;
		int64_t LastProgress = -1;
		int RemindersDone = 0;
		Ct::GameTimeMs LastReminderMs = 0;

		// Monde.
		std::vector<Ct::HeritageSite> Sites;
		std::vector<std::pair<std::string, Ct::Vec3d>> Anchors;
		bool bHasPosition = false;
		Ct::Vec3d Position;
		std::vector<uint64_t> Flags;                // drapeaux levés (KeyToId), triés
		std::vector<Ct::SiteId> QuietSitesByEvent;  // site_proche reçus pour le joueur local
		std::vector<uint8_t> ApproachInside;        // par (ligne, déclencheur) d'approche : déjà dedans

		// Sélecteur.
		std::vector<LineState> LineStates;
		std::vector<Pending> Queue;
		uint64_t NextSeq = 1;
		bool bActive = false;
		size_t ActiveIndex = 0;
		Ct::GameTimeMs ActiveStartMs = 0;
		Ct::GameTimeMs ActiveEndMs = 0;
		bool bHasStarted = false;
		Ct::GameTimeMs LastStartMs = 0;
		Ct::GameTimeMs LastEndMs = 0;
		std::vector<PlayedLine> History;

		// Sortie différée.
		std::vector<Ct::GameEvent> Outbox;
		bool bFlushing = false;

		void Emit(Ct::GameEventType Type, int64_t Value, uint64_t Ref, Ct::PlayerId Player);
		void Flush();

		static uint64_t FactKey(Ct::GameEventType Type, bool bHasRef, uint64_t Ref);
		int64_t CountOf(Ct::GameEventType Type, bool bHasRef, uint64_t Ref) const;
		int64_t ProgressOf(const ObjectiveDef& Objective) const;
		void RecordFacts(const Ct::GameEvent& Event);

		void BeginObjective(int Index);
		void EvaluateChain();
		void UpdateMirrorChain(const Ct::GameEvent& Event);

		bool TriggerMatches(const LineTrigger& Trigger, const Ct::GameEvent& Event) const;
		bool ConditionsMet(const LineDef& Line) const;
		bool CanEnqueue(size_t LineIndex) const;
		void Enqueue(size_t LineIndex, Ct::ObjectiveId Bound);
		Ct::GameTimeMs TtlFor(const LineDef& Line) const;
		bool IsCurrentObjective(Ct::ObjectiveId Id) const;
		double NearestSiteDistanceM() const;

		void UpdateReminders();
		void UpdateApproaches();
		void UpdateLines();
		void StartLine(size_t LineIndex);
		void FinishActive(Ct::GameTimeMs EndMs, bool bCut);
	};
}
