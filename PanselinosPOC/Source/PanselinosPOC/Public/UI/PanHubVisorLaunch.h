// Pansélinos - Visière du hub (lot E0-20)
// Passage du pas de tir (E0-16) aux entrées de la visière et de l'écran de l'Indice.
//
// Le lot E0-16 (PR 24) n'est pas encore sur main : cet en-tête ne compile son
// contenu que si Launch/PanLaunchPad.h existe (__has_include). Il ne modifie
// rien d'E0-16 et ne lit que ses vues (PadView, LaunchBalance). Testé contre la
// branche de la PR 24 (voir tools/ui/README.md, « Hub »).
#pragma once

#include "UI/PanVisorHub.h"

#if defined(__has_include)
#if __has_include("Launch/PanLaunchPad.h")
#define PAN_VISOR_HAS_LAUNCH 1
#endif
#endif

#ifdef PAN_VISOR_HAS_LAUNCH
#include "Launch/PanLaunchPad.h"

namespace Pan::Visor
{
	/** Recopie la vue du pas de tir. PricePerKg : prix de la poussière brute
	 *  (Data/Balance/, ToolBalance::RawDustPricePerKg), pour annoncer les Crédits
	 *  attendus à l'arrivée. PadPosition : où se dresse la fusée (lune-fixe). */
	inline LaunchInput LaunchFromPad(const Pan::Launch::PadView& View, const Pan::Launch::LaunchBalance& Balance,
		const Pan::Contracts::Vec3d& PadPosition, Pan::Contracts::Amount PricePerKg)
	{
		LaunchInput L;
		L.bValid = true;
		L.Pad = PadPosition;
		const Pan::Launch::RocketDef* Current = Balance.Find(View.Rocket);
		L.RocketKey = Current ? Current->Key : std::string();
		L.Phase = static_cast<PadPhaseInput>(static_cast<uint8_t>(View.Phase));
		L.PayloadG = View.PayloadG;
		L.LoadedG = View.LoadedG;
		L.PhaseEndMs = View.PhaseEndMs;
		L.SiloG = View.SiloG;
		L.bBacklog = View.bBacklog;
		for (const Pan::Launch::Flight& F : View.InFlight)
		{
			FlightInput FI;
			FI.Number = F.Number;
			const Pan::Launch::RocketDef* R = Balance.Find(F.Rocket);
			FI.RocketKey = R ? R->Key : std::string();
			FI.PayloadG = F.PayloadG;
			FI.LaunchMs = F.LaunchMs;
			FI.ArrivalMs = F.ArrivalMs;
			L.InFlight.push_back(FI);
		}
		L.FlightsLaunched = View.FlightsLaunched;
		L.FlightsPaid = View.FlightsPaid;
		L.DeliveredG = View.DeliveredG;
		L.CreditsEarned = View.CreditsEarned;
		L.PricePerKg = PricePerKg;
		return L;
	}

	/** Clé de la fusée fournie au départ (la première, sans machine). */
	inline std::string StartingRocketKey(const Pan::Launch::LaunchBalance& Balance)
	{
		return Balance.Rockets.empty() ? std::string() : Balance.Rockets.front().Key;
	}
}
#endif
