// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Directeur du récit (voir PanNarrativeDirector.h).
#include "Narrative/PanNarrativeDirector.h"

#include <algorithm>
#include <cmath>

namespace Pan::Narrative
{
	using Ct::GameEvent;
	using Ct::GameEventType;
	using Ct::GameTimeMs;

	NarrativeDirector::NarrativeDirector(const NarrativeData& InData, DirectorRole InRole, Ct::PlayerId InLocalPlayer)
		: Data(InData)
		, Role(InRole)
		, LocalPlayer(InLocalPlayer)
	{
		LineStates.resize(Data.Lines.size());
		size_t NumApproach = 0;
		for (const LineDef& Line : Data.Lines)
		{
			for (const LineTrigger& T : Line.Triggers)
			{
				if (T.Kind == TriggerKind::SiteApproach) ++NumApproach;
			}
		}
		ApproachInside.assign(NumApproach, 0);
	}

	// ------------------------------------------------------------------------
	// Branchements et entrées
	// ------------------------------------------------------------------------

	void NarrativeDirector::SetSites(const std::vector<Ct::HeritageSite>& InSites)
	{
		Sites = InSites;
		for (const Ct::HeritageSite& Site : Sites)
		{
			if (!Site.Key.empty()) SetAnchor(Site.Key, Site.Center);
		}
	}

	void NarrativeDirector::SetAnchor(const std::string& Key, const Ct::Vec3d& Where)
	{
		for (auto& Anchor : Anchors)
		{
			if (Anchor.first == Key)
			{
				Anchor.second = Where;
				return;
			}
		}
		Anchors.emplace_back(Key, Where);
	}

	void NarrativeDirector::SetVoiceDurations(const std::vector<VoiceDuration>& Durations)
	{
		for (const VoiceDuration& D : Durations)
		{
			for (size_t I = 0; I < Data.Lines.size(); ++I)
			{
				if (Data.Lines[I].Id == D.Line) LineStates[I].VoiceDurationMs = D.DurationMs;
			}
		}
	}

	void NarrativeDirector::SetFlag(const std::string& Key, bool bOn)
	{
		const uint64_t Id = Ct::KeyToId(Key.c_str());
		const auto It = std::lower_bound(Flags.begin(), Flags.end(), Id);
		const bool bPresent = It != Flags.end() && *It == Id;
		if (bOn && !bPresent) Flags.insert(It, Id);
		else if (!bOn && bPresent) Flags.erase(It);
	}

	bool NarrativeDirector::IsFlagSet(const std::string& Key) const
	{
		return std::binary_search(Flags.begin(), Flags.end(), Ct::KeyToId(Key.c_str()));
	}

	void NarrativeDirector::SetLocalPlayerPosition(const Ct::Vec3d& Where)
	{
		Position = Where;
		bHasPosition = true;
	}

	void NarrativeDirector::SetTeamCleanedCm2(Ct::AreaCm2 Cm2)
	{
		TeamCleanedCm2 = std::max(TeamCleanedCm2, Cm2);
	}

	uint32_t NarrativeDirector::GetLineDurationMs(const LineDef& Line) const
	{
		for (size_t I = 0; I < Data.Lines.size(); ++I)
		{
			if (&Data.Lines[I] == &Line && LineStates[I].VoiceDurationMs > 0) return LineStates[I].VoiceDurationMs;
		}
		return EstimateLineDurationMs(Line, Data.Settings);
	}

	// ------------------------------------------------------------------------
	// Sortie
	// ------------------------------------------------------------------------

	void NarrativeDirector::Emit(GameEventType Type, int64_t Value, uint64_t Ref, Ct::PlayerId Player)
	{
		GameEvent Event;
		Event.Type = Type;
		Event.Player = Player;
		Event.TimeMs = Now;
		Event.Value = Value;
		Event.Ref = Ref;
		Outbox.push_back(Event);
	}

	void NarrativeDirector::Flush()
	{
		if (bFlushing) return;  // un appel imbriqué : la boucle extérieure s'en charge
		bFlushing = true;
		for (size_t I = 0; I < Outbox.size(); ++I)
		{
			const GameEvent Event = Outbox[I];  // copie : la publication peut agrandir Outbox
			if (Output) Output->OnGameEvent(Event);
			else OnGameEvent(Event);
		}
		Outbox.clear();
		bFlushing = false;
	}

	// ------------------------------------------------------------------------
	// Faits
	// ------------------------------------------------------------------------

	uint64_t NarrativeDirector::FactKey(GameEventType Type, bool bHasRef, uint64_t Ref)
	{
		const uint64_t TypeBits = uint64_t(static_cast<uint16_t>(Type)) << 48;
		return TypeBits | (bHasRef ? (Ref & 0x0000FFFFFFFFFFFFull) : 0x0000FFFFFFFFFFFFull);
	}

	int64_t NarrativeDirector::CountOf(GameEventType Type, bool bHasRef, uint64_t Ref) const
	{
		const auto It = Counts.find(FactKey(Type, bHasRef, Ref));
		return It == Counts.end() ? 0 : It->second;
	}

	void NarrativeDirector::RecordFacts(const GameEvent& Event)
	{
		++Counts[FactKey(Event.Type, false, 0)];
		++Counts[FactKey(Event.Type, true, Event.Ref)];
		if (Event.Type == GameEventType::FirstSquareMeter || Event.Type == GameEventType::CleanedAreaMilestone)
		{
			TeamCleanedCm2 = std::max(TeamCleanedCm2, static_cast<Ct::AreaCm2>(Event.Value));
		}
	}

	int64_t NarrativeDirector::ProgressOf(const ObjectiveDef& Objective) const
	{
		const int64_t Raw = Objective.Condition == ConditionKind::TeamArea ? TeamCleanedCm2 : CountOf(Objective.Event, Objective.bHasRef, Objective.Ref);
		return std::min(Raw, Objective.Target);
	}

	// ------------------------------------------------------------------------
	// Chaîne d'objectifs
	// ------------------------------------------------------------------------

	void NarrativeDirector::BeginObjective(int Index)
	{
		CurrentIndex = Index;
		ObjectiveStartMs = Now;
		LastProgressMs = Now;
		LastProgress = -1;
		RemindersDone = 0;
		LastReminderMs = Now;
	}

	void NarrativeDirector::StartChain(GameTimeMs InNow)
	{
		Now = std::max(Now, InNow);
		if (Role != DirectorRole::Authority || CurrentIndex >= 0) return;
		BeginObjective(0);
		Emit(GameEventType::ObjectiveStarted, 0, Data.Objectives[0].Id, Ct::kNoPlayer);
		EvaluateChain();
		Flush();
	}

	void NarrativeDirector::EvaluateChain()
	{
		if (Role != DirectorRole::Authority) return;
		const int N = static_cast<int>(Data.Objectives.size());
		while (CurrentIndex >= 0 && CurrentIndex < N)
		{
			const ObjectiveDef& Objective = Data.Objectives[static_cast<size_t>(CurrentIndex)];
			if (ProgressOf(Objective) < Objective.Target) break;
			Emit(GameEventType::ObjectiveCompleted, 0, Objective.Id, Ct::kNoPlayer);
			if (CurrentIndex + 1 < N)
			{
				BeginObjective(CurrentIndex + 1);
				Emit(GameEventType::ObjectiveStarted, 0, Data.Objectives[static_cast<size_t>(CurrentIndex)].Id, Ct::kNoPlayer);
			}
			else
			{
				CurrentIndex = N;
			}
		}
	}

	void NarrativeDirector::UpdateMirrorChain(const GameEvent& Event)
	{
		if (Role != DirectorRole::Mirror) return;
		const int Index = Data.FindObjectiveIndex(static_cast<Ct::ObjectiveId>(Event.Ref));
		if (Index < 0) return;
		if (Event.Type == GameEventType::ObjectiveStarted)
		{
			BeginObjective(Index);
		}
		else if (Event.Type == GameEventType::ObjectiveCompleted && Index == CurrentIndex)
		{
			// L'objectif suivant arrive par son propre objectif_debut ; la fin du dernier termine la chaîne.
			if (Index + 1 >= static_cast<int>(Data.Objectives.size())) CurrentIndex = static_cast<int>(Data.Objectives.size());
			else CurrentIndex = -2;  // entre deux objectifs (aucun courant)
		}
	}

	const ObjectiveDef* NarrativeDirector::GetCurrentObjectiveDef() const
	{
		if (CurrentIndex < 0 || CurrentIndex >= static_cast<int>(Data.Objectives.size())) return nullptr;
		return &Data.Objectives[static_cast<size_t>(CurrentIndex)];
	}

	bool NarrativeDirector::IsCurrentObjective(Ct::ObjectiveId Id) const
	{
		const ObjectiveDef* Current = GetCurrentObjectiveDef();
		return Current && Current->Id == Id;
	}

	bool NarrativeDirector::GetCurrentObjective(Ct::ObjectiveView& Out) const
	{
		const ObjectiveDef* Objective = GetCurrentObjectiveDef();
		if (!Objective) return false;
		Out = Ct::ObjectiveView();
		Out.Objective = Objective->Id;
		Out.TitleKey = Objective->Key;
		Out.Progress = ProgressOf(*Objective);
		Out.Target = Objective->Target;
		if (Objective->Marker == MarkerKind::Anchor)
		{
			for (const auto& Anchor : Anchors)
			{
				if (Anchor.first == Objective->AnchorKey)
				{
					Out.bHasMarker = true;
					Out.Marker = Anchor.second;
				}
			}
		}
		return true;
	}

	ChainSave NarrativeDirector::SaveChain() const
	{
		ChainSave Save;
		Save.CurrentIndex = CurrentIndex == -2 ? -1 : CurrentIndex;
		Save.TeamCleanedCm2 = TeamCleanedCm2;
		Save.Counts.assign(Counts.begin(), Counts.end());
		return Save;
	}

	void NarrativeDirector::LoadChain(const ChainSave& Save, GameTimeMs InNow)
	{
		Now = std::max(Now, InNow);
		TeamCleanedCm2 = std::max(TeamCleanedCm2, Save.TeamCleanedCm2);
		for (const auto& Fact : Save.Counts) Counts[Fact.first] = std::max(Counts[Fact.first], Fact.second);
		const int N = static_cast<int>(Data.Objectives.size());
		if (Save.CurrentIndex >= 0 && Save.CurrentIndex < N) BeginObjective(Save.CurrentIndex);
		else if (Save.CurrentIndex >= N) CurrentIndex = N;
		EvaluateChain();
		Flush();
	}

	// ------------------------------------------------------------------------
	// Événements
	// ------------------------------------------------------------------------

	bool NarrativeDirector::TriggerMatches(const LineTrigger& Trigger, const GameEvent& Event) const
	{
		if (Trigger.Kind != TriggerKind::Event || Trigger.Event != Event.Type) return false;
		if (Trigger.bHasRef && Trigger.Ref != Event.Ref) return false;
		if (Trigger.bHasValue && Trigger.Value != Event.Value) return false;
		if (Trigger.bHasMinValue && Event.Value < Trigger.MinValue) return false;
		switch (Trigger.Who)
		{
		case Audience::Me: return Event.Player == LocalPlayer;
		case Audience::Others: return Event.Player != LocalPlayer && Event.Player != Ct::kNoPlayer;
		default: return true;
		}
	}

	void NarrativeDirector::OnGameEvent(const GameEvent& Event)
	{
		// Nos propres sorties radio nous reviennent par le bus : rien à en faire.
		if (Event.Type == GameEventType::PenelopeLine || Event.Type == GameEventType::RadioBeep) return;
		Now = std::max(Now, Event.TimeMs);

		// 1. Client : suivre la chaîne de l'hôte avant de mettre en file l'annonce de l'objectif.
		const bool bObjectiveEvent = Event.Type == GameEventType::ObjectiveStarted;
		if (Event.Type == GameEventType::ObjectiveStarted || Event.Type == GameEventType::ObjectiveCompleted) UpdateMirrorChain(Event);

		// 2. Lignes déclenchées par l'événement (avant la chaîne : la réaction à
		//    l'événement passe avant l'annonce de l'objectif suivant, à priorité égale).
		//    Dans un groupe de variantes, seule la première variante disponible est retenue.
		std::vector<const std::string*> GroupsDone;
		for (size_t I = 0; I < Data.Lines.size(); ++I)
		{
			const LineDef& Line = Data.Lines[I];
			bool bMatch = false;
			for (const LineTrigger& Trigger : Line.Triggers) bMatch = bMatch || TriggerMatches(Trigger, Event);
			if (!bMatch) continue;
			if (!Line.Group.empty())
			{
				const bool bDone = std::any_of(GroupsDone.begin(), GroupsDone.end(), [&Line](const std::string* G) { return *G == Line.Group; });
				if (bDone || !CanEnqueue(I)) continue;
				GroupsDone.push_back(&Line.Group);
			}
			Enqueue(I, bObjectiveEvent ? static_cast<Ct::ObjectiveId>(Event.Ref) : 0);
		}

		// 3. Faits, rayon calme signalé par E0-8.
		if (Event.Type != GameEventType::ObjectiveStarted && Event.Type != GameEventType::ObjectiveCompleted) RecordFacts(Event);
		if (Event.Player == LocalPlayer && (Event.Type == GameEventType::SiteApproached || Event.Type == GameEventType::SiteLeft))
		{
			const Ct::SiteId Site = static_cast<Ct::SiteId>(Event.Ref);
			QuietSitesByEvent.erase(std::remove(QuietSitesByEvent.begin(), QuietSitesByEvent.end(), Site), QuietSitesByEvent.end());
			if (Event.Type == GameEventType::SiteApproached) QuietSitesByEvent.push_back(Site);
		}

		// 4. Chaîne (hôte).
		if (Role == DirectorRole::Authority && Event.Type == GameEventType::SessionStarted && CurrentIndex < 0)
		{
			StartChain(Now);
		}
		EvaluateChain();
		Flush();
	}

	// ------------------------------------------------------------------------
	// File des lignes
	// ------------------------------------------------------------------------

	GameTimeMs NarrativeDirector::TtlFor(const LineDef& Line) const
	{
		if (Line.TtlMs > 0) return Line.TtlMs;
		switch (Line.Priority)
		{
		case LinePriority::Objective: return Data.Settings.TtlObjectiveMs;
		case LinePriority::Help: return Data.Settings.TtlHelpMs;
		case LinePriority::Comment: return Data.Settings.TtlCommentMs;
		default: return Data.Settings.TtlAmbientMs;
		}
	}

	bool NarrativeDirector::ConditionsMet(const LineDef& Line) const
	{
		for (const uint64_t Id : Line.RequiredFlags)
		{
			if (!std::binary_search(Flags.begin(), Flags.end(), Id)) return false;
		}
		for (const uint64_t Id : Line.ExcludedFlags)
		{
			if (std::binary_search(Flags.begin(), Flags.end(), Id)) return false;
		}
		return !Line.bHasAfter || CountOf(Line.AfterEvent, false, 0) >= Line.AfterCount;
	}

	bool NarrativeDirector::CanEnqueue(size_t LineIndex) const
	{
		const LineDef& Line = Data.Lines[LineIndex];
		const LineState& State = LineStates[LineIndex];
		if (Line.bOnce && State.bPlayed) return false;
		if (!ConditionsMet(Line)) return false;
		auto Busy = [this](size_t J)
		{
			if (bActive && ActiveIndex == J) return true;
			return std::any_of(Queue.begin(), Queue.end(), [J](const Pending& P) { return P.LineIndex == J; });
		};
		auto Cooling = [this, &Line](size_t J)
		{
			const LineState& S = LineStates[J];
			return S.bPlayed && Line.CooldownMs > 0 && Now < S.LastStartMs + Line.CooldownMs;
		};
		if (Line.Group.empty()) return !Busy(LineIndex) && !Cooling(LineIndex);
		// Groupe de variantes : une seule en file à la fois, et le réarmement vaut pour tout le groupe.
		for (size_t J = 0; J < Data.Lines.size(); ++J)
		{
			if (Data.Lines[J].Group == Line.Group && (Busy(J) || Cooling(J))) return false;
		}
		return true;
	}

	void NarrativeDirector::Enqueue(size_t LineIndex, Ct::ObjectiveId Bound)
	{
		const LineDef& Line = Data.Lines[LineIndex];
		if (!CanEnqueue(LineIndex)) return;
		Pending P;
		P.LineIndex = LineIndex;
		P.EnqueuedMs = Now;
		P.ExpiresMs = Now + TtlFor(Line);
		P.BoundObjective = Bound;
		P.Seq = NextSeq++;
		Queue.push_back(P);
	}

	double NarrativeDirector::NearestSiteDistanceM() const
	{
		double Best = 1e300;
		if (!bHasPosition) return Best;
		for (const Ct::HeritageSite& Site : Sites)
		{
			const Ct::LocalXY Local = Ct::ToLocalXY(Site.Center, Position);
			const double D = std::sqrt(Local.EastM * Local.EastM + Local.NorthM * Local.NorthM) - Site.QuietRadiusM;
			Best = std::min(Best, D);  // distance au bord du rayon calme (négative : dedans)
		}
		return Best;
	}

	bool NarrativeDirector::IsInQuietZone() const
	{
		return !QuietSitesByEvent.empty() || NearestSiteDistanceM() <= 0.0;
	}

	bool NarrativeDirector::IsHumorBlocked() const
	{
		return !QuietSitesByEvent.empty() || NearestSiteDistanceM() <= Data.Settings.HumorBufferM;
	}

	void NarrativeDirector::UpdateReminders()
	{
		const ObjectiveDef* Objective = GetCurrentObjectiveDef();
		if (!Objective || Objective->ReminderDelayMs <= 0 || RemindersDone >= Objective->MaxReminders) return;
		// Une relance ne sert que si l'équipe ne progresse plus vers l'objectif.
		const int64_t Progress = ProgressOf(*Objective);
		if (Progress != LastProgress)
		{
			LastProgress = Progress;
			LastProgressMs = Now;
		}
		if (Now < std::max(LastProgressMs, LastReminderMs) + Objective->ReminderDelayMs) return;
		for (size_t I = 0; I < Data.Lines.size(); ++I)
		{
			for (const LineTrigger& T : Data.Lines[I].Triggers)
			{
				if (T.Kind == TriggerKind::Reminder && std::find(T.Objectives.begin(), T.Objectives.end(), Objective->Id) != T.Objectives.end())
				{
					Enqueue(I, Objective->Id);
					++RemindersDone;
					LastReminderMs = Now;
					return;
				}
			}
		}
	}

	void NarrativeDirector::UpdateApproaches()
	{
		size_t Slot = 0;
		for (size_t I = 0; I < Data.Lines.size(); ++I)
		{
			for (const LineTrigger& T : Data.Lines[I].Triggers)
			{
				if (T.Kind != TriggerKind::SiteApproach) continue;
				bool bInside = false;
				if (bHasPosition)
				{
					for (const Ct::HeritageSite& Site : Sites)
					{
						if (Site.Site != T.Site) continue;
						const Ct::LocalXY Local = Ct::ToLocalXY(Site.Center, Position);
						bInside = std::sqrt(Local.EastM * Local.EastM + Local.NorthM * Local.NorthM) <= T.RadiusM;
					}
				}
				if (bInside && !ApproachInside[Slot]) Enqueue(I, 0);
				ApproachInside[Slot] = bInside ? 1 : 0;
				++Slot;
			}
		}
	}

	void NarrativeDirector::StartLine(size_t LineIndex)
	{
		const LineDef& Line = Data.Lines[LineIndex];
		const uint32_t Duration = GetLineDurationMs(Line);
		bActive = true;
		ActiveIndex = LineIndex;
		ActiveStartMs = Now;
		ActiveEndMs = Now + Duration;
		bHasStarted = true;
		LastStartMs = Now;
		LineStates[LineIndex].bPlayed = true;
		LineStates[LineIndex].LastStartMs = Now;

		PlayedLine Played;
		Played.Line = Line.Id;
		Played.StartMs = Now;
		Played.DurationMs = Duration;
		Played.EndMs = ActiveEndMs;
		Played.bHumorous = Line.Tone == LineTone::Humorous;
		History.push_back(Played);

		Emit(GameEventType::RadioBeep, 0, 1, LocalPlayer);
		Emit(GameEventType::PenelopeLine, Duration, Line.Id, LocalPlayer);
	}

	void NarrativeDirector::FinishActive(GameTimeMs EndMs, bool bCut)
	{
		bActive = false;
		LastEndMs = EndMs;
		if (!History.empty())
		{
			History.back().EndMs = EndMs;
			History.back().bCut = bCut;
		}
		const GameTimeMs Saved = Now;
		Now = EndMs;
		Emit(GameEventType::RadioBeep, 0, 2, LocalPlayer);
		Now = Saved;
	}

	void NarrativeDirector::UpdateLines()
	{
		if (bActive)
		{
			const LineDef& Line = Data.Lines[ActiveIndex];
			if (Line.Tone == LineTone::Humorous && IsInQuietZone())
			{
				FinishActive(Now, true);  // coupure : aucun gag dans le rayon calme (GDD §6)
			}
			else if (Now >= ActiveEndMs)
			{
				FinishActive(ActiveEndMs, false);
			}
			else
			{
				return;
			}
		}

		// Purge : lignes périmées, annonces d'objectifs dépassés, lignes uniques déjà dites.
		Queue.erase(std::remove_if(Queue.begin(), Queue.end(),
						[this](const Pending& P)
						{
							const LineDef& Line = Data.Lines[P.LineIndex];
							// Une annonce d'objectif reste valable tant que l'objectif est courant ;
							// les autres lignes ont une durée de validité.
							if (P.BoundObjective != 0) return !IsCurrentObjective(P.BoundObjective);
							if (Now > P.ExpiresMs) return true;
							return Line.bOnce && LineStates[P.LineIndex].bPlayed;
						}),
			Queue.end());

		if (bHasStarted && Now < LastStartMs + Data.Settings.MinGapMs) return;
		if (bHasStarted && Now < LastEndMs + Data.Settings.MinPauseMs) return;

		const bool bHumorBlocked = IsHumorBlocked();
		const Pending* Best = nullptr;
		for (const Pending& P : Queue)
		{
			const LineDef& Line = Data.Lines[P.LineIndex];
			if (bHumorBlocked && Line.Tone == LineTone::Humorous) continue;
			if (!Best)
			{
				Best = &P;
				continue;
			}
			const LinePriority BestPriority = Data.Lines[Best->LineIndex].Priority;
			if (Line.Priority < BestPriority || (Line.Priority == BestPriority && P.Seq < Best->Seq)) Best = &P;
		}
		if (Best)
		{
			const size_t LineIndex = Best->LineIndex;
			Queue.erase(Queue.begin() + (Best - Queue.data()));
			StartLine(LineIndex);
			return;
		}

		// Radio muette depuis longtemps et rien en attente : une ligne d'ambiance.
		if (!Queue.empty()) return;
		const GameTimeMs QuietSince = bHasStarted ? LastEndMs : FirstTickMs;
		if (Now < QuietSince + Data.Settings.SilenceMs) return;
		for (size_t I = 0; I < Data.Lines.size(); ++I)
		{
			const LineDef& Line = Data.Lines[I];
			const LineState& State = LineStates[I];
			bool bSilence = false;
			for (const LineTrigger& T : Line.Triggers) bSilence = bSilence || T.Kind == TriggerKind::Silence;
			if (!bSilence) continue;
			if (Line.bOnce && State.bPlayed) continue;
			if (State.bPlayed && Line.CooldownMs > 0 && Now < State.LastStartMs + Line.CooldownMs) continue;
			if (bHumorBlocked && Line.Tone == LineTone::Humorous) continue;
			if (!ConditionsMet(Line)) continue;
			StartLine(I);
			return;
		}
	}

	void NarrativeDirector::Tick(GameTimeMs InNow)
	{
		Now = std::max(Now, InNow);
		if (!bHasTicked)
		{
			bHasTicked = true;
			FirstTickMs = Now;
		}
		EvaluateChain();  // la surface de l'équipe arrive aussi par SetTeamCleanedCm2
		UpdateReminders();
		UpdateApproaches();
		UpdateLines();
		Flush();
	}

	bool NarrativeDirector::GetActiveLine(Ct::PenelopeLineView& Out) const
	{
		if (!bActive) return false;
		const LineDef& Line = Data.Lines[ActiveIndex];
		Out = Ct::PenelopeLineView();
		Out.Line = Line.Id;
		Out.TextKey = Line.Key;
		Out.StartMs = ActiveStartMs;
		Out.DurationMs = static_cast<uint32_t>(ActiveEndMs - ActiveStartMs);
		Out.bHumorous = Line.Tone == LineTone::Humorous;
		return true;
	}
}
