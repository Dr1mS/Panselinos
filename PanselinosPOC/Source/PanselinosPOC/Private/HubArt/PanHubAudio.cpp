// Pansélinos - Art et son du hub de l'ère 0 (lot E0-21)
// Sons du hub (voir PanHubAudio.h).
#include "HubArt/PanHubAudio.h"

#include <algorithm>
#include <cmath>

namespace Pan::HubArt
{
	using Audio::CueId;
	using Audio::SoundCommand;
	using Audio::SoundOp;

	namespace
	{
		/** Durée des fichiers (doit suivre tools/audio/make_sfx.py) : au-delà, la ligne est oubliée. */
		constexpr double kRumbleFileS = 9.0;
		constexpr double kCapsuleFileS = 1.6;
		constexpr double kDebrisMaxS = 4.0;
		/** Maintien moteur allumé avant que la fusée ne quitte la dalle (= vol.maintien_ms). */
		constexpr double kCapsuleGain = 0.6;
	}

	HubAudio::HubAudio(const HubArtSettings& InSettings) : Settings(InSettings) {}

	Contracts::Permil HubAudio::ToPermil(double Gain)
	{
		const double G = std::clamp(Gain, 0.0, 1.0);
		return static_cast<Contracts::Permil>(std::lround(G * static_cast<double>(Contracts::kPermilOne)));
	}

	double HubAudio::SeismicDelayS(double DistanceM) const
	{
		return std::max(0.0, DistanceM) / Settings.Sound.SeismicSpeedMs;
	}

	double HubAudio::RumbleGain(double DistanceM, double Glow) const
	{
		const SoundLook& S = Settings.Sound;
		if (DistanceM >= S.MaxDistanceM) return 0.0;
		// Ondes de surface : décroissance en 1/r, puis fondu vers la portée maximale.
		const double Spread = std::min(1.0, S.ReferenceDistanceM / std::max(1.0, DistanceM));
		const double Edge = 1.0 - (DistanceM / S.MaxDistanceM) * (DistanceM / S.MaxDistanceM);
		return Spread * Edge * (0.4 + 0.6 * std::clamp(Glow, 0.0, 1.0));
	}

	void HubAudio::OnCountdown(double NowS, const V3& Pad)
	{
		Scheduled E{};
		E.What = Kind::Countdown;
		E.EventS = NowS;
		E.Where = Pad;
		Pending.push_back(E);
	}

	void HubAudio::OnLaunch(double NowS, const V3& Pad, const RocketLook& Look, double Dirt)
	{
		Scheduled E{};
		E.What = Kind::Launch;
		E.EventS = NowS;
		E.Where = Pad;
		E.Glow = Look.Glow;
		E.Dirt = BlastStrength(Dirt);
		E.RangeM = Settings.Sound.DebrisMaxRadiusM;
		Pending.push_back(E);
	}

	void HubAudio::OnDelivered(double NowS)
	{
		Scheduled E{};
		E.What = Kind::Delivery;
		E.EventS = NowS;
		Pending.push_back(E);
	}

	void HubAudio::OnSiloBacklog(double NowS)
	{
		Scheduled E{};
		E.What = Kind::Silo;
		E.EventS = NowS;
		Pending.push_back(E);
	}

	void HubAudio::OnCapsuleLanded(double NowS, const V3& Where)
	{
		Scheduled E{};
		E.What = Kind::Capsule;
		E.EventS = NowS;
		E.Where = Where;
		E.Glow = 0.5;
		Pending.push_back(E);
	}

	void HubAudio::SetConveyor(bool bActive, const V3& Hopper)
	{
		bConveyorActive = bActive;
		ConveyorAt = Hopper;
	}

	void HubAudio::Tick(double NowS, const ListenerState& Listener, std::vector<SoundCommand>& Out)
	{
		const bool bFeetChanged = Listener.bGrounded != bGroundedLast;
		bGroundedLast = Listener.bGrounded;
		const uint32_t FeetFadeMs = static_cast<uint32_t>(std::lround(Settings.Sound.FeetFadeS * 1000.0));
		const BlastLook& B = Settings.Blast;
		const double Hold = Settings.Flight.HoldS;

		auto Play = [&Out](CueId Cue, double Gain, uint32_t Handle) {
			SoundCommand C;
			C.Op = SoundOp::PlayOneShot;
			C.Cue = Cue;
			C.Gain = ToPermil(Gain);
			C.Handle = Handle;
			Out.push_back(C);
		};

		for (size_t I = 0; I < Pending.size();)
		{
			Scheduled& E = Pending[I];
			bool bDone = false;
			if (NowS < E.EventS)
			{
				++I;
				continue;
			}
			switch (E.What)
			{
			case Kind::Countdown:
				if (Length(Listener.Pos - E.Where) <= Settings.Sound.CountdownRadiusM) Play(CueId::BeepCountdown, 1.0, 0);
				bDone = true;
				break;
			case Kind::Delivery:
				Play(CueId::BeepDelivery, 1.0, 0);
				bDone = true;
				break;
			case Kind::Silo:
				Play(CueId::BeepSiloFull, 1.0, 0);
				bDone = true;
				break;
			case Kind::Launch:
			case Kind::Capsule:
			{
				if (!E.bArmed)
				{
					// L'onde part de la source à l'événement ; on la mesure depuis
					// l'endroit où se trouve l'auditeur à ce moment-là.
					const double D = Length(Listener.Pos - E.Where);
					E.bArmed = true;
					E.StartS = E.EventS + SeismicDelayS(D);
					E.Gain = RumbleGain(D, E.Glow) * (E.What == Kind::Capsule ? kCapsuleGain : 1.0);
					E.bRumbleStarted = E.Gain <= 0.0;  // trop loin : rien à sentir
					E.bDebrisStarted = true;
					if (E.What == Kind::Launch && D <= E.RangeM)
					{
						// Les grains les plus rapides arrivent d'abord, les lents ensuite.
						const double Path = std::max(0.0, D - Settings.Pad.SlabRadiusM);
						E.DebrisStartS = E.EventS + Hold + Path / B.SpeedMaxMs;
						E.DebrisEndS = std::min(E.DebrisStartS + kDebrisMaxS, E.EventS + Hold + Path / B.SpeedMinMs + 0.5);
						E.bDebrisStarted = false;
					}
				}
				if (!E.bRumbleStarted && NowS >= E.StartS)
				{
					E.bRumbleStarted = true;
					E.RumbleHandle = NewHandle();
					Play(E.What == Kind::Launch ? CueId::LaunchRumble : CueId::CapsuleTouchdown, Listener.bGrounded ? E.Gain : 0.0, E.RumbleHandle);
				}
				else if (E.RumbleHandle && bFeetChanged && NowS < E.StartS + (E.What == Kind::Launch ? kRumbleFileS : kCapsuleFileS))
				{
					SoundCommand C;
					C.Op = SoundOp::SetGain;
					C.Handle = E.RumbleHandle;
					C.Gain = ToPermil(Listener.bGrounded ? E.Gain : 0.0);
					C.FadeMs = FeetFadeMs;
					Out.push_back(C);
				}
				if (!E.bDebrisStarted && NowS >= E.DebrisStartS)
				{
					E.bDebrisStarted = true;
					const double D = Length(Listener.Pos - E.Where);
					const double Near = 1.0 - std::min(1.0, D / std::max(1.0, E.RangeM));
					if (NowS < E.DebrisEndS)
					{
						E.DebrisHandle = NewHandle();
						Play(CueId::DebrisPatter, E.Dirt * Near * Near, E.DebrisHandle);
					}
				}
				if (E.DebrisHandle && NowS >= E.DebrisEndS)
				{
					SoundCommand C;
					C.Op = SoundOp::StopLoop;
					C.Handle = E.DebrisHandle;
					C.FadeMs = 300;
					Out.push_back(C);
					E.DebrisHandle = 0;
				}
				const double Life = E.StartS + (E.What == Kind::Launch ? kRumbleFileS : kCapsuleFileS);
				bDone = E.bRumbleStarted && E.bDebrisStarted && E.DebrisHandle == 0 && NowS >= Life;
				break;
			}
			}
			if (bDone)
			{
				Pending.erase(Pending.begin() + static_cast<std::ptrdiff_t>(I));
			}
			else
			{
				++I;
			}
		}

		// Convoyeur : senti seulement les pieds sur sa plateforme.
		const bool bNear = bConveyorActive && Listener.bGrounded && Length(Listener.Pos - ConveyorAt) <= Settings.Sound.ConveyorRadiusM;
		if (bNear && ConveyorHandle == 0)
		{
			ConveyorHandle = NewHandle();
			SoundCommand C;
			C.Op = SoundOp::StartLoop;
			C.Cue = CueId::ConveyorHum;
			C.Handle = ConveyorHandle;
			C.Gain = Contracts::kPermilOne;
			C.FadeMs = 150;
			Out.push_back(C);
		}
		else if (!bNear && ConveyorHandle != 0)
		{
			SoundCommand C;
			C.Op = SoundOp::StopLoop;
			C.Handle = ConveyorHandle;
			C.FadeMs = 150;
			Out.push_back(C);
			ConveyorHandle = 0;
		}
	}
}
