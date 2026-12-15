// Pansélinos - Visière du hub (lot E0-20)
// Passage du QG évolutif (E0-18) aux entrées de la visière : repères de la
// boussole (QG, dépôts avancés, capsules en approche) et mur d'équipement.
//
// C++17 pur, partagé par la colle Unreal et les tests hors moteur, pour que
// les deux lisent le QG de la même façon.
#pragma once

#include "Hq/PanHq.h"
#include "UI/PanVisorHub.h"

#include <vector>

namespace Pan::Visor
{
	/** Ajoute à Out les points de vente du QG (QG puis dépôts avancés ouverts,
	 *  E0-18 GetSalePoints) et les capsules de la station qui descendent, avec
	 *  leur heure d'atterrissage (compte à rebours sur la boussole). */
	inline void AppendHqMarkers(const Pan::Hq::HqAuthority& Hq, std::vector<CompassMarkerInput>& Out)
	{
		std::vector<Pan::Hq::SalePoint> Points;
		Hq.GetSalePoints(Points);
		for (const Pan::Hq::SalePoint& P : Points)
		{
			CompassMarkerInput M;
			M.Kind = P.bHq ? CompassKind::Hq : CompassKind::ForwardDepot;
			M.Id = P.Depot;
			M.Where = P.Where;
			Out.push_back(M);
		}
		for (const Pan::Hq::Capsule& Cap : Hq.Capsules())
		{
			if (Cap.State != Pan::Hq::CapsuleState::Descending) continue;
			CompassMarkerInput M;
			M.Kind = CompassKind::Capsule;
			M.Id = Cap.Id;
			M.Where = Cap.LandAt;
			M.EtaMs = Cap.LandMs;
			Out.push_back(M);
		}
	}

	/** Où se trouve le mur d'équipement d'un QG (Proposition) : dans le hall
	 *  s'il est construit ; avant lui (état Atterrissage), sur le panneau de la
	 *  capsule de l'équipe, pour que le premier achat (la balayette, dont la
	 *  coque devient le hall) soit possible. Faux si le QG est inconnu. */
	inline bool WallPointOf(const Pan::Hq::HqAuthority& Hq, Pan::Hq::HqId HqIdValue, Pan::Contracts::Vec3d& Out)
	{
		const Pan::Hq::HqSite* Site = Hq.FindHq(HqIdValue);
		if (!Site) return false;
		const Pan::Hq::HqData& Data = Hq.Data();
		const Pan::Hq::HqKey Hall = Pan::Contracts::KeyToId("hall");
		const Pan::Hq::HqKey TeamCapsule = Pan::Contracts::KeyToId("capsule_equipe");
		const Pan::Hq::SlotDef* Fallback = nullptr;
		for (const Pan::Hq::ModuleRecord& R : Site->Modules)
		{
			if (R.State != Pan::Hq::ModuleState::Built) continue;
			const Pan::Hq::SlotDef* Slot = Data.FindSlot(R.Slot);
			if (!Slot) continue;
			if (R.Module == Hall)
			{
				Out = Hq.SlotWorld(*Site, *Slot);
				return true;
			}
			if (R.Module == TeamCapsule && !Fallback) Fallback = Slot;
		}
		Out = Fallback ? Hq.SlotWorld(*Site, *Fallback) : Site->Origin;
		return true;
	}

	/** QG d'attache du joueur (son casier), sinon le premier QG ; 0 s'il n'y en a pas. */
	inline Pan::Hq::HqId HomeHqOf(const Pan::Hq::HqAuthority& Hq, Pan::Contracts::PlayerId Player)
	{
		if (const Pan::Hq::LockerRecord* L = Hq.LockerOf(Player)) return L->Hq;
		return Hq.Sites().empty() ? 0 : Hq.Sites().front().Id;
	}
}
