// Pansélinos - Art et son du hub de l'ère 0 (lot E0-21)
// Effets visuels du hub (voir PanHubArtFx.h).
#include "HubArt/PanHubArtFx.h"

#include <algorithm>
#include <cmath>

namespace Pan::HubArt
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr double kDeg = kPi / 180.0;

		/** Hasard reproductible (splitmix64) : mêmes effets sur chaque machine. */
		class Rng
		{
		public:
			explicit Rng(uint64_t Seed) : S(Seed * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull) {}
			uint64_t Next()
			{
				uint64_t Z = (S += 0x9E3779B97F4A7C15ull);
				Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
				Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
				return Z ^ (Z >> 31);
			}
			/** [0, 1) */
			double Unit() { return static_cast<double>(Next() >> 11) * (1.0 / 9007199254740992.0); }
			double Range(double A, double B) { return A + (B - A) * Unit(); }

		private:
			uint64_t S;
		};

		double Clamp01(double X) { return X < 0.0 ? 0.0 : (X > 1.0 ? 1.0 : X); }
		double Smooth(double X)
		{
			X = Clamp01(X);
			return X * X * (3.0 - 2.0 * X);
		}
		double Lerp(double A, double B, double T) { return A + (B - A) * T; }

		/** Grains affichés après le curseur « poussière soulevée plus visible ». */
		uint32_t ScaledGrains(uint32_t Base, double Strength, const RealismSliders& S)
		{
			const double N = static_cast<double>(Base) * Clamp01(Strength) * (1.0 + 2.0 * Clamp01(S.DustVisibility));
			return static_cast<uint32_t>(std::lround(N));
		}
	}

	double Dot(const V3& A, const V3& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	double Length(const V3& A) { return std::sqrt(Dot(A, A)); }
	V3 Normalize(const V3& A, const V3& Fallback)
	{
		const double L = Length(A);
		return L > 1e-12 ? A * (1.0 / L) : Fallback;
	}

	double SunlitAltitude(double SunElevationDeg)
	{
		if (SunElevationDeg >= 0.0) return 0.0;
		const double Dip = -SunElevationDeg * kDeg;
		if (Dip >= 0.5 * kPi) return 1e12;
		return kMoonRadiusM * (1.0 / std::cos(Dip) - 1.0);
	}

	bool IsSunlit(double SunElevationDeg, double AltitudeM)
	{
		return AltitudeM >= SunlitAltitude(SunElevationDeg);
	}

	// ------------------------------------------------------------------
	// Fusée
	// ------------------------------------------------------------------

	RocketShow::RocketShow(const LaunchInput& InInput, const RocketLook& Look, const HubArtSettings& Settings, const RealismSliders& Sliders)
		: In(InInput), L(Look), F(Settings.Flight), P(Settings.Plume), E(Settings.Earth),
		  MinPoint(Settings.Flight.MinPointVisibility), TrailSlider(Clamp01(Sliders.Trail))
	{
		// Cible : la Terre si elle est assez haute ; sinon son azimut (ou le
		// sud sur la face cachée) à l'élévation minimale.
		const V3 Earth = Normalize(In.EarthDir);
		const double MinSin = std::sin(F.MinElevationDeg * kDeg);
		if (In.bEarthAboveHorizon && Earth.Z >= MinSin)
		{
			Target = Earth;
		}
		else
		{
			V3 Flat = { Earth.X, Earth.Y, 0.0 };
			Flat = Normalize(Flat, V3{ 0.0, -1.0, 0.0 });
			Target = Normalize(Flat * std::cos(F.MinElevationDeg * kDeg) + V3{ 0.0, 0.0, MinSin });
		}

		// Table de la trajectoire, de la fin du maintien jusqu'à l'extinction.
		const double Fly = std::max(0.0, F.CutoffS - F.HoldS);
		const size_t N = static_cast<size_t>(std::ceil(Fly / F.TableStepS)) + 1;
		TablePos.resize(N);
		TableVel.resize(N);
		V3 Pos, Vel;
		const V3 Up = { 0.0, 0.0, 1.0 };
		for (size_t I = 0; I < N; ++I)
		{
			TablePos[I] = Pos;
			TableVel[I] = Vel;
			const double Tf = static_cast<double>(I) * F.TableStepS;  // depuis la fin du maintien
			double Bend = 0.0;
			if (Tf > F.VerticalS) Bend = Smooth((Tf - F.VerticalS) / F.PitchS);
			const double A = L.AccelMs2 * ThrottleAt(Tf + F.HoldS);
			// Guidage : pousser vers la cible et annuler la vitesse de travers
			// (en 2 s), pour que la fusée finisse sur la ligne de la Terre.
			const V3 Across = Vel - Target * Dot(Vel, Target);
			const V3 Guided = Normalize(Target * std::max(A, 1e-3) - Across * 0.5, Target);
			const V3 Dir = Normalize(Up * (1.0 - Bend) + Guided * Bend);
			// Demi-pas pour la position (intégration du second ordre).
			const V3 VelNext = Vel + Dir * (A * F.TableStepS);
			Pos = Pos + (Vel + VelNext) * (0.5 * F.TableStepS);
			Vel = VelNext;
		}

		// Le jet arrache le sol jusqu'à ImpingeDiameters diamètres de hauteur.
		const double ImpingeH = Settings.Blast.ImpingeDiameters * L.DiameterM;
		ImpingeEnd = In.IgnitionS + F.CutoffS;
		for (size_t I = 0; I < N; ++I)
		{
			if (TablePos[I].Z >= ImpingeH)
			{
				ImpingeEnd = In.IgnitionS + F.HoldS + static_cast<double>(I) * F.TableStepS;
				break;
			}
		}
	}

	double RocketShow::ThrottleAt(double Tl) const
	{
		if (Tl < 0.0) return 0.0;
		double T = F.IgnitionS > 0.0 ? Clamp01(Tl / F.IgnitionS) : 1.0;
		if (Tl > F.CutoffS) T *= Clamp01(1.0 - (Tl - F.CutoffS) / 0.5);
		return T;
	}

	void RocketShow::SampleKinematics(double Tl, V3& OutPos, V3& OutVel) const
	{
		const double Tf = Tl - F.HoldS;
		if (Tf <= 0.0 || TablePos.empty())
		{
			OutPos = {};
			OutVel = {};
			return;
		}
		const double X = Tf / F.TableStepS;
		const size_t Last = TablePos.size() - 1;
		if (X >= static_cast<double>(Last))
		{
			// Vol balistique après l'extinction : on file en ligne droite vers la cible.
			const double Extra = (X - static_cast<double>(Last)) * F.TableStepS;
			OutVel = TableVel[Last];
			OutPos = TablePos[Last] + OutVel * Extra;
			return;
		}
		const size_t I = static_cast<size_t>(X);
		const double U = X - static_cast<double>(I);
		OutPos = TablePos[I] * (1.0 - U) + TablePos[I + 1] * U;
		OutVel = TableVel[I] * (1.0 - U) + TableVel[I + 1] * U;
	}

	RocketState RocketShow::StateAt(double T) const
	{
		RocketState S;
		const double Tl = T - In.IgnitionS;
		if (Tl < 0.0)
		{
			S.Pos = In.Pad;
			S.bVisible = true;
			return S;
		}
		S.bStarted = true;
		V3 Rel, Vel;
		SampleKinematics(Tl, Rel, Vel);
		S.Pos = In.Pad + Rel;
		S.Vel = Vel;
		S.AltitudeM = Rel.Z;
		S.bLifted = Tl > F.HoldS;
		S.Axis = Normalize(Vel, V3{ 0.0, 0.0, 1.0 });
		S.Throttle = ThrottleAt(Tl);
		S.bSunlit = IsSunlit(In.SunElevationDeg, S.AltitudeM);

		// Rougeoiement : monte avec la poussée, retombe lentement après l'extinction.
		const double Hot = Clamp01(Tl / 2.0);
		S.NozzleGlow = Tl <= F.CutoffS ? Hot : Hot * std::exp(-(Tl - F.CutoffS) / std::max(0.1, P.NozzleGlowS));

		S.CoreLengthM = S.Throttle * P.CoreLengthDiameters * L.DiameterM;
		S.CoreRadiusM = S.Throttle * 0.35 * L.DiameterM;
		// Le panache se détend avec l'altitude (moins de sol pour le contenir).
		S.PlumeHalfAngleDeg = S.Throttle > 0.0 ? Lerp(20.0, P.HalfAngleDeg, Smooth(S.AltitudeM / (8.0 * L.HeightM))) : 0.0;
		S.PlumeLengthM = S.Throttle * (4.0 * L.HeightM + 0.5 * S.AltitudeM);
		S.PlumeAlpha = S.bSunlit ? S.Throttle * L.Plume * 0.35 : 0.0;

		// Point lumineux vu de loin : l'éclat du moteur, puis un point éclairé
		// par le Soleil qui pâlit jusqu'à la livraison.
		const double Dist = Length(Rel);
		const double Engine = L.Glow * S.Throttle / (1.0 + (Dist / 2000.0) * (Dist / 2000.0));
		const double Flight = Clamp01((T - In.IgnitionS) / std::max(1.0, In.ArrivalS - In.IgnitionS));
		const double Coast = S.bSunlit ? MinPoint * L.Glow * (1.0 - 0.7 * Flight) : 0.0;
		S.PointBrightness = std::max(Engine, Coast);
		S.bVisible = T <= In.ArrivalS;
		return S;
	}

	double RocketShow::TrailLife() const
	{
		return Lerp(P.TrailLifeRealS, P.TrailLifeS, TrailSlider);
	}

	void RocketShow::TrailAt(double T, std::vector<Sprite>& Out) const
	{
		const double Life = TrailLife();
		if (Life <= 0.0 || L.Plume <= 0.0) return;
		const double First = In.IgnitionS + F.HoldS;
		const double LastEmit = std::min(T, In.IgnitionS + F.CutoffS);
		if (LastEmit < First) return;
		const double OldestEmit = std::max(First, T - Life);
		const int64_t K0 = static_cast<int64_t>(std::ceil((OldestEmit - First) / P.TrailStepS));
		const int64_t K1 = static_cast<int64_t>(std::floor((LastEmit - First) / P.TrailStepS));
		for (int64_t K = K0; K <= K1; ++K)
		{
			const double Te = First + static_cast<double>(K) * P.TrailStepS;
			const double Age = T - Te;
			if (Age < 0.0 || Age >= Life) continue;
			V3 Rel, Vel;
			SampleKinematics(Te - In.IgnitionS, Rel, Vel);
			const double Throttle = ThrottleAt(Te - In.IgnitionS);
			if (Throttle <= 0.0) continue;
			Sprite S;
			S.Kind = SpriteKind::Trail;
			// L'échantillon garde une part de la vitesse de la fusée (le gaz sort à
			// quelques km/s vers l'arrière : il reste à peu près sur place).
			S.Pos = In.Pad + Rel + Vel * (0.15 * Age);
			S.Vel = Vel * 0.15;
			const double R0 = 0.5 * L.DiameterM;
			S.RadiusM = R0 + P.TrailExpansionMs * Age * 0.5;
			const double Fade = 1.0 - Age / Life;
			// Le gaz se dilue en s'étendant : la traînée pâlit en grossissant.
			S.Alpha = L.Plume * Throttle * Fade * Fade * 0.6 * std::sqrt(R0 / S.RadiusM);
			S.bSunlit = IsSunlit(In.SunElevationDeg, Rel.Z);
			Out.push_back(S);
		}
	}

	bool RocketShow::IsFinished(double T) const
	{
		return T > In.ArrivalS + std::max(E.RingS, E.RiseS + 5.0 * E.DecayS);
	}

	EarthFlashState EarthFlashAt(double T, double ArrivalS, uint32_t Flight, double Glow, const EarthFlashLook& Look)
	{
		EarthFlashState S;
		const double Dt = T - ArrivalS;
		if (Dt < 0.0 || Dt > std::max(Look.RingS, Look.RiseS + 5.0 * Look.DecayS)) return S;
		S.bActive = true;
		Rng R(0xE4A7Full ^ Flight);
		const double Ang = R.Range(0.0, 2.0 * kPi);
		const double Rad = Look.MaxOffset * std::sqrt(R.Unit());
		S.OffsetRight = Rad * std::cos(Ang);
		S.OffsetUp = Rad * std::sin(Ang);
		const double Rise = Clamp01(Dt / Look.RiseS);
		const double Decay = Dt > Look.RiseS ? std::exp(-(Dt - Look.RiseS) / Look.DecayS) : 1.0;
		S.Intensity = Rise * Decay * Lerp(0.5, 1.0, Clamp01(Glow));
		S.SizeRadii = Look.Size * Lerp(0.6, 1.0, Clamp01(Glow));
		const double Ring = Clamp01(Dt / Look.RingS);
		S.RingRadii = S.SizeRadii + Ring * 3.0 * S.SizeRadii;
		S.RingAlpha = (1.0 - Ring) * (1.0 - Ring) * 0.6 * Rise * Lerp(0.5, 1.0, Clamp01(Glow));
		return S;
	}

	// ------------------------------------------------------------------
	// Souffle
	// ------------------------------------------------------------------

	BlastSpray::BlastSpray(const BlastInput& InInput, const BlastLook& Look, const RealismSliders& Sliders)
		: In(InInput), G(Look.GravityMs2), Spread(Look.GrainSpread)
	{
		const uint32_t N = ScaledGrains(In.Grains, In.Strength, Sliders);
		Rng R(0xB1A57ull ^ (uint64_t(In.Seed) << 20));
		Grains.reserve(N);
		const double Span = std::max(0.0, In.EndS - In.StartS);
		const double SizeScale = 1.0 + Clamp01(Sliders.DustVisibility);
		const double LogMin = std::log(Look.SpeedMinMs), LogMax = std::log(Look.SpeedMaxMs);
		for (uint32_t I = 0; I < N; ++I)
		{
			Grain Gr;
			// Plus de grains au début (pleine poussée au ras du sol).
			Gr.EmitS = In.StartS + Span * R.Unit() * R.Unit();
			const double Az = R.Range(0.0, 2.0 * kPi);
			Gr.Cos = std::cos(Az);
			Gr.Sin = std::sin(Az);
			Gr.R0 = In.InnerRadiusM + R.Range(0.0, 2.0 * In.NozzleDiameterM);
			// Vitesses réparties en log : beaucoup de lents, quelques très rapides.
			const double V = std::exp(Lerp(LogMin, LogMax, R.Unit()));
			const double Ang = R.Range(Look.AngleMinDeg, Look.AngleMaxDeg) * kDeg;
			Gr.Vh = V * std::cos(Ang);
			Gr.Vz = V * std::sin(Ang);
			Gr.Size = Look.GrainSizeM * SizeScale * R.Range(0.5, 1.5);
			Gr.Flight = 2.0 * Gr.Vz / G;
			LastLanding = std::max(LastLanding, Gr.EmitS + Gr.Flight);
			MaxRange = std::max(MaxRange, Gr.R0 + Gr.Vh * Gr.Flight);
			Grains.push_back(Gr);
		}
	}

	void BlastSpray::GrainsAt(double T, std::vector<Sprite>& Out) const
	{
		const bool bSun = IsSunlit(In.SunElevationDeg, 0.0);
		// Un sprite figure un paquet de fines : il s'étale et pâlit en s'éloignant
		// (la nappe est dense au pied de la fusée, diffuse au loin).
		for (const Grain& Gr : Grains)
		{
			const double Tau = T - Gr.EmitS;
			if (Tau < 0.0 || Tau > Gr.Flight) continue;
			const double Rr = Gr.R0 + Gr.Vh * Tau;
			Sprite S;
			S.Kind = SpriteKind::Grain;
			S.Pos = In.Center + V3{ Gr.Cos * Rr, Gr.Sin * Rr, Gr.Vz * Tau - 0.5 * G * Tau * Tau };
			S.Vel = { Gr.Cos * Gr.Vh, Gr.Sin * Gr.Vh, Gr.Vz - G * Tau };
			const double Travel = Gr.Vh * Tau;
			S.RadiusM = Gr.Size + Spread * Travel;
			S.Alpha = Lerp(0.9, 0.1, Clamp01(Tau / Gr.Flight));
			S.bSunlit = bSun;
			Out.push_back(S);
		}
	}

	double BlastStrength(double Dirt)
	{
		return 0.35 + 0.65 * Clamp01(Dirt);
	}

	HaloState BlastHalo(uint32_t Launches, const RocketLook& BiggestLook, const BlastLook& Look)
	{
		HaloState H;
		if (Launches == 0) return H;
		const double Grow = 1.0 - std::pow(0.5, static_cast<double>(Launches) / Look.HaloHalfLaunches);
		H.Strength = Lerp(Look.HaloMinStrength, 1.0, Grow);
		H.RadiusM = BiggestLook.BlastRadiusM * Lerp(Look.HaloStartRadius, 1.0, Grow);
		return H;
	}

	// ------------------------------------------------------------------
	// Pas de tir
	// ------------------------------------------------------------------

	PadVisual EvaluatePad(const PadInput& In, const RocketLook& Look, const PadLook& Pad, const V3& PadCenter, std::vector<Sprite>* Vent)
	{
		PadVisual V;
		V.Gauge = Clamp01(In.Loaded);
		const double Elapsed = std::max(0.0, In.NowS - In.PhaseStartS);
		switch (In.Phase)
		{
		case PadPhaseIn::Preparing:
		{
			const double Dur = In.PhaseEndS > In.PhaseStartS ? In.PhaseEndS - In.PhaseStartS : 9.0;
			const double U = Clamp01(Elapsed / Dur);
			V.ErectorDeg = 90.0 * Smooth((U - Pad.ErectStart) / (Pad.ErectEnd - Pad.ErectStart));
			V.Gauge = 0.0;
			V.Lights = 0.25;
			break;
		}
		case PadPhaseIn::Loading:
			V.Lights = 0.4;
			break;
		case PadPhaseIn::Countdown:
		{
			const double End = In.PhaseEndS > In.PhaseStartS ? In.PhaseEndS : In.PhaseStartS + 3.0;
			V.CountdownLeftS = std::max(0.0, End - In.NowS);
			const double Hz = V.CountdownLeftS <= Pad.LastSecondS ? Pad.BlinkFastHz : Pad.BlinkSlowHz;
			const double Phase = std::fmod(Elapsed * Hz, 1.0);
			V.Lights = Phase < 0.5 ? 1.0 : 0.15;
			V.Gauge = 1.0;
			V.bVenting = true;
			if (Vent)
			{
				// Bouffées d'ergols : cristaux qui jaillissent à l'horizontale et
				// s'évaporent en moins d'une seconde (aucun nuage qui reste).
				const double Step = 0.25;
				for (int K = 0; K * Step <= Elapsed; ++K)
				{
					const double Te = In.PhaseStartS + K * Step;
					const double Age = In.NowS - Te;
					if (Age < 0.0 || Age > 0.9) continue;
					Rng R((uint64_t(In.Seed) << 16) ^ static_cast<uint64_t>(K) ^ uint64_t(0x7E47));
					const double Az = R.Range(0.0, 2.0 * kPi);
					const V3 Dir = { std::cos(Az), std::sin(Az), R.Range(-0.1, 0.2) };
					const V3 Port = PadCenter + V3{ 0.0, 0.0, Look.HeightM * 0.62 } + V3{ std::cos(Az), std::sin(Az), 0.0 } * (0.5 * Look.DiameterM);
					const double Speed = R.Range(4.0, 9.0);
					for (int J = 0; J < 6; ++J)
					{
						Sprite S;
						S.Kind = SpriteKind::Vent;
						const double Jit = 1.0 + 0.15 * (J - 2.5);
						S.Pos = Port + Dir * (Speed * Age * Jit);
						S.Vel = Dir * Speed;
						S.RadiusM = 0.15 + 1.2 * Age;
						S.Alpha = 0.55 * (1.0 - Age / 0.9);
						Vent->push_back(S);
					}
				}
			}
			break;
		}
		}
		return V;
	}

	// ------------------------------------------------------------------
	// Trémie et convoyeur
	// ------------------------------------------------------------------

	HopperPour::HopperPour(const PourInput& In, const HopperLook& Look)
	{
		const double LogMass = std::log10(1.0 + std::max(0.0, In.MassG)) / std::log10(1.0 + 100000.0);
		const uint32_t N = In.MassG <= 0.0 ? 0u : static_cast<uint32_t>(std::lround(Lerp(static_cast<double>(Look.GrainsMin), static_cast<double>(Look.GrainsMax), Clamp01(LogMass))));
		Rng R(0x7AE31Eull ^ (uint64_t(In.Seed) << 24));
		const V3 G = { 0.0, 0.0, -1.62 };
		Grains.reserve(N);
		for (uint32_t I = 0; I < N; ++I)
		{
			Grain Gr;
			// Débit plus fort au début, qui s'épuise.
			Gr.EmitS = In.StartS + Look.UnloadS * (1.0 - std::sqrt(1.0 - R.Unit()));
			Gr.Flight = Look.ArcS * R.Range(0.85, 1.15);
			Gr.Start = In.From + V3{ R.Range(-0.06, 0.06), R.Range(-0.06, 0.06), R.Range(-0.04, 0.04) };
			const V3 Target = In.To + V3{ R.Range(-0.25, 0.25), R.Range(-0.25, 0.25), 0.0 };
			// v0 tel que la parabole touche la cible au bout de Flight (vide, g lunaire).
			Gr.V0 = (Target - Gr.Start - G * (0.5 * Gr.Flight * Gr.Flight)) * (1.0 / Gr.Flight);
			Gr.Size = R.Range(0.006, 0.02);
			End = std::max(End, Gr.EmitS + Gr.Flight);
			Grains.push_back(Gr);
		}
	}

	void HopperPour::GrainsAt(double T, std::vector<Sprite>& Out) const
	{
		const V3 G = { 0.0, 0.0, -1.62 };
		for (const Grain& Gr : Grains)
		{
			const double Tau = T - Gr.EmitS;
			if (Tau < 0.0 || Tau > Gr.Flight) continue;
			Sprite S;
			S.Kind = SpriteKind::Grain;
			S.Pos = Gr.Start + Gr.V0 * Tau + G * (0.5 * Tau * Tau);
			S.Vel = Gr.V0 + G * Tau;
			S.RadiusM = Gr.Size;
			Out.push_back(S);
		}
	}

	void ConveyorPackets(double TravelM, const std::vector<V3>& Path, const HopperLook& Look, std::vector<Sprite>& Out)
	{
		if (Path.size() < 2 || Look.BeltSpacingM <= 0.0) return;
		std::vector<double> Acc(Path.size(), 0.0);
		for (size_t I = 1; I < Path.size(); ++I) Acc[I] = Acc[I - 1] + Length(Path[I] - Path[I - 1]);
		const double Total = Acc.back();
		if (Total <= 0.0) return;
		double First = std::fmod(TravelM, Look.BeltSpacingM);
		if (First < 0.0) First += Look.BeltSpacingM;
		size_t Seg = 1;
		for (double S = First; S < Total; S += Look.BeltSpacingM)
		{
			while (Seg + 1 < Path.size() && Acc[Seg] < S) ++Seg;
			const double Len = Acc[Seg] - Acc[Seg - 1];
			const double U = Len > 0.0 ? (S - Acc[Seg - 1]) / Len : 0.0;
			Sprite P;
			P.Kind = SpriteKind::Packet;
			P.Pos = Path[Seg - 1] * (1.0 - U) + Path[Seg] * U;
			P.Vel = Normalize(Path[Seg] - Path[Seg - 1]) * Look.BeltSpeedMs;
			P.RadiusM = 0.12;
			Out.push_back(P);
		}
	}

	// ------------------------------------------------------------------
	// Capsule
	// ------------------------------------------------------------------

	CapsuleState CapsuleAt(double T, const CapsuleInput& In, const CapsuleLook& Look)
	{
		CapsuleState S;
		const double D = In.LandS - In.StartS;
		if (T < In.StartS || D <= 0.0) return S;
		S.bVisible = true;
		if (T >= In.LandS)
		{
			S.bLanded = true;
			S.Pos = In.Pad;
			return S;
		}
		// Vitesse constante Vc, puis freinage constant sur RetroS jusqu'à 0 au sol :
		// Vc (D - Tr) + Vc Tr / 2 = H.
		const double Tr = std::min(Look.RetroS, D);
		const double Vc = In.AltitudeM / (D - 0.5 * Tr);
		const double Tc = D - Tr;
		const double Tl = T - In.StartS;
		double H;
		if (Tl < Tc)
		{
			H = In.AltitudeM - Vc * Tl;
		}
		else
		{
			const double Ur = Tl - Tc;
			const double A = Vc / Tr;
			H = Vc * Tr * 0.5 - (Vc * Ur - 0.5 * A * Ur * Ur);
			S.Retro = Clamp01(Ur / 0.3);
		}
		S.Pos = In.Pad + V3{ 0.0, 0.0, std::max(0.0, H) };
		S.FlameLengthM = S.Retro * 6.0;
		S.bSunlit = IsSunlit(In.SunElevationDeg, H);
		return S;
	}

	BlastInput CapsuleBlast(const CapsuleInput& In, const CapsuleLook& Look)
	{
		BlastInput B;
		B.Center = In.Pad;
		B.EndS = In.LandS;
		B.StartS = In.LandS - std::min(2.5, Look.RetroS);
		B.InnerRadiusM = 1.5;
		B.NozzleDiameterM = 0.8;
		B.Strength = 1.0;
		B.Grains = Look.Grains;
		B.Seed = In.Seed ^ 0xCA95u;
		B.SunElevationDeg = In.SunElevationDeg;
		return B;
	}
}
