// Pansélinos - Son de l'ère 0 (lot E0-9)
// Pas et atterrissages, tirés du déplacement du personnage.
//
// On n'entend ses pas que par contact (GDD §6). Le suivi ne lit que la vitesse
// et l'état « au sol » ; la colle Unreal les prend dans CharacterMovement, sans
// toucher au personnage du POC. C++17 pur, entiers seulement.
#pragma once

#include "Contracts/PanContractsCore.h"

#include <cstdint>

namespace Pan::Audio
{
	struct FootstepSettings
	{
		/** Distance au sol entre deux pas (Proposition : pas allongé en gravité lunaire). */
		int32_t StrideMm = 1100;
		/** En dessous, on piétine sur place : pas de pas. */
		int32_t MinSpeedMmPerS = 150;
		/** Vitesse à laquelle un pas sonne à plein volume. */
		int32_t FullGainSpeedMmPerS = 2000;
		/** Vitesse verticale d'impact minimale pour un atterrissage. */
		int32_t LandingMinSpeedMmPerS = 600;
		/** Vitesse d'impact qui donne un atterrissage à plein volume. */
		int32_t LandingFullSpeedMmPerS = 2500;
	};

	struct FootstepInput
	{
		int32_t DtMs = 0;
		bool bGrounded = false;
		int32_t HorizontalSpeedMmPerS = 0;
		int32_t VerticalSpeedMmPerS = 0;  // négatif quand on descend
	};

	enum class FootstepKind : uint8_t
	{
		None = 0,
		Step = 1,
		Landing = 2,
	};

	struct FootstepEvent
	{
		FootstepKind Kind = FootstepKind::None;
		Contracts::Permil Gain = 0;  // 1000 = plein volume
	};

	class FootstepTracker
	{
	public:
		explicit FootstepTracker(const FootstepSettings& InSettings = FootstepSettings());

		/** À appeler à chaque trame ; renvoie au plus un événement. */
		FootstepEvent Update(const FootstepInput& Input);

		void Reset();

	private:
		FootstepSettings Settings;
		int64_t TravelUm = 0;            // distance au sol depuis le dernier pas, en µm
		bool bWasGrounded = true;
		int32_t FastestFallMmPerS = 0;   // vitesse de chute maximale pendant le saut
	};
}
