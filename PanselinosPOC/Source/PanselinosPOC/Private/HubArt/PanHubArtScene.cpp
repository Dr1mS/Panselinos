// Pansélinos - Art et son du hub de l'ère 0 (lot E0-21)
// Scène du hub (voir PanHubArtScene.h).
#include "HubArt/PanHubArtScene.h"

#include <algorithm>

namespace Pan::HubArt
{
	void HubArtFrame::Clear()
	{
		Rockets.clear();
		Capsules.clear();
		Flashes.clear();
		Halos.clear();
		Sprites.clear();
	}

	HubArtScene::HubArtScene(const HubArtSettings& InSettings, const RealismSliders& InSliders)
		: Settings(InSettings), Sliders(InSliders)
	{
	}

	HubArtScene::PadRecord& HubArtScene::PadAt(const V3& Pad)
	{
		for (PadRecord& P : Pads)
		{
			if (Length(P.Center - Pad) < 1.0) return P;
		}
		PadRecord P;
		P.Center = Pad;
		Pads.push_back(P);
		return Pads.back();
	}

	const RocketLook* HubArtScene::BiggestLook(const PadRecord& Pad) const
	{
		return Settings.FindRocket(Pad.Biggest);
	}

	void HubArtScene::SetLaunchCount(const V3& Pad, uint32_t Launches, uint32_t BiggestRocket)
	{
		PadRecord& P = PadAt(Pad);
		P.Launches = Launches;
		P.Biggest = Settings.FindRocket(BiggestRocket) ? BiggestRocket : 0;
	}

	uint32_t HubArtScene::LaunchCount(const V3& Pad) const
	{
		for (const PadRecord& P : Pads)
		{
			if (Length(P.Center - Pad) < 1.0) return P.Launches;
		}
		return 0;
	}

	bool HubArtScene::OnLaunch(const LaunchInput& In)
	{
		const RocketLook* Look = Settings.FindRocket(In.Rocket);
		if (!Look) return false;
		Rockets.push_back(std::make_unique<RocketShow>(In, *Look, Settings, Sliders));
		const RocketShow& Show = *Rockets.back();

		BlastInput B;
		B.Center = In.Pad;
		B.StartS = In.IgnitionS + 0.5 * Settings.Flight.IgnitionS;
		B.EndS = std::max(B.StartS + 0.2, Show.ImpingeEndS());
		B.InnerRadiusM = Settings.Pad.SlabRadiusM;
		B.NozzleDiameterM = Look->DiameterM;
		B.Strength = BlastStrength(In.Dirt);
		B.Grains = Look->Grains;
		B.Seed = In.Flight * 2654435761u ^ In.Rocket;
		B.SunElevationDeg = In.SunElevationDeg;
		Blasts.push_back(std::make_unique<BlastSpray>(B, Settings.Blast, Sliders));

		PadRecord& Pad = PadAt(In.Pad);
		++Pad.Launches;
		const RocketLook* Prev = BiggestLook(Pad);
		if (!Prev || Look->BlastRadiusM > Prev->BlastRadiusM) Pad.Biggest = Look->Id;
		return true;
	}

	void HubArtScene::OnUnload(const PourInput& In)
	{
		Pours.push_back(std::make_unique<HopperPour>(In, Settings.Hopper));
	}

	void HubArtScene::OnCapsule(const CapsuleInput& In)
	{
		CapsuleRecord R;
		R.In = In;
		Capsules.push_back(R);
	}

	void HubArtScene::Evaluate(double T, HubArtFrame& Out)
	{
		Out.Clear();
		Out.TimeS = T;

		for (size_t I = 0; I < Rockets.size();)
		{
			const RocketShow& R = *Rockets[I];
			if (R.IsFinished(T))
			{
				Rockets.erase(Rockets.begin() + static_cast<std::ptrdiff_t>(I));
				continue;
			}
			RocketDraw D;
			D.Rocket = R.Look().Id;
			D.Flight = R.Input().Flight;
			D.State = R.StateAt(T);
			if (D.State.bVisible) Out.Rockets.push_back(D);
			R.TrailAt(T, Out.Sprites);
			FlashDraw F;
			F.Flight = R.Input().Flight;
			F.State = EarthFlashAt(T, R.Input().ArrivalS, R.Input().Flight, R.Look().Glow, Settings.Earth);
			if (F.State.bActive) Out.Flashes.push_back(F);
			++I;
		}

		for (CapsuleRecord& C : Capsules)
		{
			if (!C.bBlastAdded && T >= C.In.StartS)
			{
				C.bBlastAdded = true;
				Blasts.push_back(std::make_unique<BlastSpray>(CapsuleBlast(C.In, Settings.Capsule), Settings.Blast, Sliders));
			}
		}
		Capsules.erase(std::remove_if(Capsules.begin(), Capsules.end(), [T](const CapsuleRecord& C) { return T > C.In.LandS + 1.0; }), Capsules.end());
		for (const CapsuleRecord& C : Capsules)
		{
			const CapsuleState S = CapsuleAt(T, C.In, Settings.Capsule);
			if (S.bVisible && !S.bLanded) Out.Capsules.push_back(S);
		}

		for (size_t I = 0; I < Blasts.size();)
		{
			if (T > Blasts[I]->EndS())
			{
				Blasts.erase(Blasts.begin() + static_cast<std::ptrdiff_t>(I));
				continue;
			}
			Blasts[I]->GrainsAt(T, Out.Sprites);
			++I;
		}

		for (size_t I = 0; I < Pours.size();)
		{
			if (T > Pours[I]->EndS())
			{
				Pours.erase(Pours.begin() + static_cast<std::ptrdiff_t>(I));
				continue;
			}
			Pours[I]->GrainsAt(T, Out.Sprites);
			++I;
		}

		for (const PadRecord& P : Pads)
		{
			const RocketLook* Big = BiggestLook(P);
			if (!Big || P.Launches == 0) continue;
			HaloDraw H;
			H.Center = P.Center;
			H.State = BlastHalo(P.Launches, *Big, Settings.Blast);
			Out.Halos.push_back(H);
		}
	}
}
