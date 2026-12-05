// Pansélinos - Son de l'ère 0 (lot E0-9) : pas et atterrissages.
#include "Audio/PanFootsteps.h"

#include <algorithm>

namespace Pan::Audio
{
	namespace
	{
		Contracts::Permil Ramp(int32_t Value, int32_t Min, int32_t Full, Contracts::Permil Low)
		{
			if (Full <= Min) return Contracts::kPermilOne;
			const int64_t Clamped = std::clamp<int64_t>(Value, Min, Full);
			return static_cast<Contracts::Permil>(Low + (Contracts::kPermilOne - Low) * (Clamped - Min) / (Full - Min));
		}
	}

	FootstepTracker::FootstepTracker(const FootstepSettings& InSettings)
		: Settings(InSettings)
	{
		Reset();
	}

	void FootstepTracker::Reset()
	{
		// Le premier pas vient après une demi-foulée : on entend tout de suite qu'on marche.
		TravelUm = int64_t(Settings.StrideMm) * 500;
		bWasGrounded = true;
		FastestFallMmPerS = 0;
	}

	FootstepEvent FootstepTracker::Update(const FootstepInput& Input)
	{
		FootstepEvent Out;
		if (!Input.bGrounded)
		{
			FastestFallMmPerS = std::max(FastestFallMmPerS, -Input.VerticalSpeedMmPerS);
			bWasGrounded = false;
			return Out;
		}

		if (!bWasGrounded)
		{
			bWasGrounded = true;
			const int32_t Impact = FastestFallMmPerS;
			FastestFallMmPerS = 0;
			TravelUm = 0;  // l'atterrissage compte comme un pas
			if (Impact >= Settings.LandingMinSpeedMmPerS)
			{
				Out.Kind = FootstepKind::Landing;
				Out.Gain = Ramp(Impact, Settings.LandingMinSpeedMmPerS, Settings.LandingFullSpeedMmPerS, 500);
			}
			else
			{
				Out.Kind = FootstepKind::Step;
				Out.Gain = Ramp(Input.HorizontalSpeedMmPerS, Settings.MinSpeedMmPerS, Settings.FullGainSpeedMmPerS, 600);
			}
			return Out;
		}

		if (Input.HorizontalSpeedMmPerS < Settings.MinSpeedMmPerS || Input.DtMs <= 0)
		{
			return Out;
		}
		// mm/s × ms = µm
		TravelUm += int64_t(Input.HorizontalSpeedMmPerS) * Input.DtMs;
		const int64_t StrideUm = int64_t(Settings.StrideMm) * 1000;
		if (TravelUm >= StrideUm)
		{
			TravelUm %= StrideUm;
			Out.Kind = FootstepKind::Step;
			Out.Gain = Ramp(Input.HorizontalSpeedMmPerS, Settings.MinSpeedMmPerS, Settings.FullGainSpeedMmPerS, 600);
		}
		return Out;
	}
}
