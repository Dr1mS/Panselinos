// Pansélinos - Visière (lot E0-7)
// Passage de l'objectif courant de P.É.N.É.L.O.P.E. (E0-6) aux entrées de la visière.
//
// C++17 pur. Partagé par la colle Unreal et par les tests hors moteur, pour que
// les deux lisent l'objectif de la même façon : unité (cm² affichés en m²),
// type de repère (point du monde ou écran de la Matrice) et ce que l'objectif
// fait acheter (outil_debloque, machine_debloquee), qui oriente le prochain
// achat conseillé.
#pragma once

#include "Narrative/PanNarrativeDirector.h"
#include "UI/PanVisorModel.h"

namespace Pan::Visor
{
	/** Lit l'objectif courant du directeur. Faux (et Out.bValid = false) s'il n'y en a pas. */
	inline bool ObjectiveFromNarrative(const Pan::Narrative::NarrativeDirector& Director, ObjectiveInput& Out)
	{
		Out = ObjectiveInput();
		const Pan::Narrative::ObjectiveDef* Def = Director.GetCurrentObjectiveDef();
		if (!Def || !Director.GetCurrentObjective(Out.View)) return false;
		Out.bValid = true;
		Out.Unit = Def->Unit == Pan::Narrative::ObjectiveUnit::Cm2 ? ObjectiveUnit::Area : ObjectiveUnit::Count;
		if (Def->Marker == Pan::Narrative::MarkerKind::MatrixScreen) Out.Marker = ObjectiveMarker::Matrix;
		else Out.Marker = Out.View.bHasMarker ? ObjectiveMarker::World : ObjectiveMarker::None;
		if (Def->Event == Ct::GameEventType::ToolUnlocked && Def->bHasRef) Out.TargetTool = static_cast<Ct::ToolId>(Def->Ref);
		if (Def->Event == Ct::GameEventType::MachineUnlocked && Def->bHasRef) Out.TargetMachine = static_cast<Ct::MachineId>(Def->Ref);
		return true;
	}
}
