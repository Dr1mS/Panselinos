// Pansélinos - Ressenti du nettoyage : grains balistiques et son de contact.
// Voir Public/CleanFeel/PanCleanFeel.h.
//
// Dans le vide, un grain soulevé suit une parabole parfaite (pas de traînée,
// pas de nuage qui flotte) : c'est la signature visuelle de la Lune et elle ne
// coûte presque rien, la position est une formule de t. Les profils de vitesse
// par outil, le nombre de grains visibles par gramme et le son sont des
// PROPOSITIONS (tools/cleanfeel/README.md).
#include "CleanFeel/PanCleanFeel.h"

#include <algorithm>
#include <cmath>

namespace Pan::CleanFeel
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;

		double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		Vec3d Add(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		Vec3d Sub(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
		Vec3d Scale(const Vec3d& A, double S) { return Vec3d{ A.X * S, A.Y * S, A.Z * S }; }
		Vec3d Cross(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X }; }
		double Len(const Vec3d& A) { return std::sqrt(Dot(A, A)); }
		Vec3d Norm(const Vec3d& A, const Vec3d& Fallback)
		{
			const double L = Len(A);
			return L > 1e-12 ? Scale(A, 1.0 / L) : Fallback;
		}

		/** Profil d'éjection d'un outil (Proposition). Azimut en degrés autour du
		 *  sens du passage (0 = devant, 180 = derrière), élévation au-dessus du sol. */
		struct EjectProfile
		{
			double SpeedMin, SpeedMax;     // m/s
			double ElevMin, ElevMax;       // degrés
			double AzCenter, AzSpread;     // degrés (± AzSpread)
			double SizeMin, SizeMax;       // m
			bool bSymmetric;               // azimut tiré à gauche ou à droite du centre
		};

		const EjectProfile& ProfileFor(ToolId Tool)
		{
			// Brosse à dents : petites chiquenaudes vers l'arrière et les côtés.
			static const EjectProfile Brush{ 0.25, 0.8, 25.0, 65.0, 120.0, 45.0, 0.002, 0.004, true };
			// Balayette : gerbe vers l'avant, assez haute.
			static const EjectProfile Hand{ 0.5, 1.4, 15.0, 45.0, 0.0, 35.0, 0.002, 0.005, false };
			// Balai-brosse : nappe rasante devant, plus large.
			static const EjectProfile Push{ 0.3, 1.0, 8.0, 30.0, 0.0, 55.0, 0.003, 0.006, false };
			static const EjectProfile None{ 0.3, 0.8, 20.0, 50.0, 0.0, 180.0, 0.002, 0.004, false };
			switch (Tool)
			{
			case ToolId::Toothbrush: return Brush;
			case ToolId::HandBroom: return Hand;
			case ToolId::PushBroom: return Push;
			default: return None;
			}
		}
	}

	DustSim::DustSim(const DustConfig& InConfig) : Config(InConfig)
	{
		Rng = 0x9E3779B97F4A7C15ull ^ (uint64_t(Config.Seed) * 0xBF58476D1CE4E5B9ull);
	}

	double DustSim::Uniform()
	{
		// splitmix64 : reproductible d'une machine à l'autre (tests), sans état global.
		Rng += 0x9E3779B97F4A7C15ull;
		uint64_t Z = Rng;
		Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
		Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
		Z ^= Z >> 31;
		return double(Z >> 11) * (1.0 / 9007199254740992.0);
	}

	void DustSim::EmitForStroke(ToolId Tool, const Vec3d& From, const Vec3d& To, const Vec3d& UpIn, Pan::Contracts::LengthMm WidthMm, double DustG, double NowS)
	{
		const unsigned T = unsigned(Tool);
		if (T == 0 || T > 4 || !(DustG > 0.0)) return;
		const double Vis = std::max(0.0, Config.Visibility);
		const double Expected = DustG * Config.GrainsPerGram[T] * (1.0 + 2.0 * Vis);
		// Arrondi aléatoire : 0,3 grain attendu donne un grain trois fois sur dix,
		// donc les petits passages de brosse soulèvent quand même quelque chose.
		size_t Count = size_t(std::floor(Expected));
		if (Uniform() < Expected - std::floor(Expected)) ++Count;
		Count = std::min<size_t>(Count, 256);
		if (Count == 0) return;

		const Vec3d Up = Norm(UpIn, Vec3d{ 0.0, 0.0, 1.0 });
		const Vec3d G = Scale(Up, -Config.Gravity);
		Vec3d Along = Sub(To, From);
		Along = Sub(Along, Scale(Up, Dot(Along, Up)));
		// Sans déplacement (outil immobile), un sens quelconque dans le plan du sol.
		const Vec3d AnyTangent = Norm(Cross(Up, std::fabs(Up.X) < 0.9 ? Vec3d{ 1.0, 0.0, 0.0 } : Vec3d{ 0.0, 1.0, 0.0 }), Vec3d{ 1.0, 0.0, 0.0 });
		const Vec3d Dir = Norm(Along, AnyTangent);
		const Vec3d Side = Cross(Up, Dir);
		const double HalfW = 0.5 * std::max(10, int(WidthMm)) / 1000.0;
		const double SizeScale = 1.0 + Vis;

		for (size_t K = 0; K < Count; ++K)
		{
			DustGrain Gr;
			const double U = Uniform();
			const double Lat = (2.0 * Uniform() - 1.0) * HalfW;
			Gr.T0 = NowS;
			Gr.Shade = static_cast<uint8_t>(Uniform() < 0.06 ? 200 + int(Uniform() * 55.0) : 70 + int(Uniform() * 90.0));

			if (Tool == ToolId::BackpackVacuum)
			{
				// Aspirateur (Proposition) : les grains chargés sautent dans la buse
				// depuis un anneau autour d'elle, sur une courte parabole.
				const Vec3d Head = Add(To, Scale(Up, 0.03));
				const double Ang = Uniform() * 2.0 * kPi;
				const double R = HalfW * (0.6 + 0.9 * Uniform());
				const Vec3d Off = Add(Scale(Dir, std::cos(Ang) * R), Scale(Side, std::sin(Ang) * R));
				Gr.P0 = Add(To, Add(Off, Scale(Up, 0.002)));
				const double Tf = 0.08 + 0.14 * Uniform();
				// P0 + V0 T + ½ G T² = Head
				Gr.V0 = Scale(Sub(Sub(Head, Gr.P0), Scale(G, 0.5 * Tf * Tf)), 1.0 / Tf);
				Gr.Life = Tf;
				Gr.bToHead = true;
				Gr.Size = static_cast<float>((0.0015 + 0.002 * Uniform()) * SizeScale);
			}
			else
			{
				const EjectProfile& Pr = ProfileFor(Tool);
				const Vec3d Base = Add(From, Scale(Sub(To, From), U));
				Gr.P0 = Add(Add(Base, Scale(Side, Lat)), Scale(Up, 0.003));
				double Az = Pr.AzCenter + (2.0 * Uniform() - 1.0) * Pr.AzSpread;
				if (Pr.bSymmetric && Uniform() < 0.5) Az = -Az;
				const double Elev = (Pr.ElevMin + (Pr.ElevMax - Pr.ElevMin) * Uniform()) * kPi / 180.0;
				const double Speed = Pr.SpeedMin + (Pr.SpeedMax - Pr.SpeedMin) * Uniform();
				const double AzR = Az * kPi / 180.0;
				const Vec3d Hor = Add(Scale(Dir, std::cos(AzR)), Scale(Side, std::sin(AzR)));
				Gr.V0 = Add(Scale(Hor, Speed * std::cos(Elev)), Scale(Up, Speed * std::sin(Elev)));
				// Retombe au niveau du sol de départ : h0 + vz t - ½ g t² = 0.
				const double Vz = Speed * std::sin(Elev);
				const double H0 = 0.003;
				const double Gm = std::max(1e-6, Config.Gravity);
				Gr.Life = (Vz + std::sqrt(Vz * Vz + 2.0 * Gm * H0)) / Gm;
				Gr.Size = static_cast<float>((Pr.SizeMin + (Pr.SizeMax - Pr.SizeMin) * Uniform()) * SizeScale);
			}
			Gr.G = G;
			Grains.push_back(Gr);
		}
		if (Grains.size() > Config.MaxGrains)
		{
			// Les plus anciens disparaissent (ils sont en tête : émis plus tôt).
			Grains.erase(Grains.begin(), Grains.begin() + std::ptrdiff_t(Grains.size() - Config.MaxGrains));
		}
	}

	void DustSim::Advance(double NowS)
	{
		Grains.erase(std::remove_if(Grains.begin(), Grains.end(), [NowS](const DustGrain& Gr) { return NowS >= Gr.T0 + Gr.Life; }), Grains.end());
	}

	void DustSim::Evaluate(double NowS, std::vector<GrainInstance>& Out) const
	{
		Out.clear();
		Out.reserve(Grains.size());
		for (const DustGrain& Gr : Grains)
		{
			const double T = NowS - Gr.T0;
			if (T < 0.0 || T >= Gr.Life) continue;
			GrainInstance I;
			I.Position = Add(Gr.P0, Add(Scale(Gr.V0, T), Scale(Gr.G, 0.5 * T * T)));
			I.Velocity = Add(Gr.V0, Scale(Gr.G, T));
			I.Size = Gr.Size;
			I.Shade = Gr.Shade;
			Out.push_back(I);
		}
	}

	// ------------------------------------------------------------------------
	// Son de contact (Proposition) : deux couches mélangées selon la part sale
	// sous la tête. Sale = crissement granuleux ; propre = frottement lisse et
	// plus creux (on frotte la couche du dessous). Le joueur entend où il reste
	// de la saleté sans regarder le sol.
	// ------------------------------------------------------------------------

	ContactOutput ContactFeel::Update(const ContactInput& In)
	{
		ContactOutput O;
		const double Dt = std::max(0.0, In.DtS);
		auto Follow = [Dt](float Cur, float Target, double Tau) -> float
		{
			if (Tau <= 0.0) return Target;
			const double A = 1.0 - std::exp(-Dt / Tau);
			return static_cast<float>(Cur + (Target - Cur) * A);
		};

		const unsigned T = std::min(4u, unsigned(In.Tool));
		const bool bSweeping = In.bActive && In.SweptTexels > 0;
		if (bSweeping)
		{
			const float Target = float(std::min(In.DirtyTexels, In.SweptTexels)) / float(In.SweptTexels);
			DirtSmoothed = Follow(DirtSmoothed, Target, 0.06);
		}
		const float ActTarget = bSweeping ? 1.0f : 0.0f;
		Activity = Follow(Activity, ActTarget, ActTarget > Activity ? 0.03 : 0.15);

		O.Dirt = DirtSmoothed;
		O.Grit = Activity * DirtSmoothed;
		O.Smooth = Activity * (1.0f - DirtSmoothed) * 0.7f;

		const double Fill = In.ReserveCapacityG > 0 ? std::clamp(double(In.ReserveG) / double(In.ReserveCapacityG), 0.0, 1.0) : 0.0;
		static const float ToolPitch[5] = { 1.0f, 1.3f, 1.0f, 0.8f, 0.65f };
		O.Pitch = ToolPitch[T] * static_cast<float>(1.0 - 0.12 * Fill);

		// Tics de la réserve : un tic par GramsPerTick ramassés ; un dépôt (la
		// réserve baisse) remet le compte à zéro sans tic.
		if (LastReserveG >= 0 && In.ReserveG > LastReserveG)
		{
			TickAccumG += double(In.ReserveG - LastReserveG);
			const double Step = GramsPerTick[T] > 0.0 ? GramsPerTick[T] : 1.0;
			const double N = std::floor(TickAccumG / Step);
			TickAccumG -= N * Step;
			O.ReserveTicks = int(std::min(8.0, N));
		}
		else if (LastReserveG >= 0 && In.ReserveG < LastReserveG)
		{
			TickAccumG = 0.0;
		}
		LastReserveG = In.ReserveG;
		O.TickPitch = static_cast<float>(0.8 + 0.6 * Fill);

		// Bip du m² : chaque m² entier franchi par le joueur (10 000 cm²).
		if (LastCleanedCm2 >= 0 && In.PlayerCleanedCm2 / 10000 > LastCleanedCm2 / 10000) O.bSquareMeter = true;
		LastCleanedCm2 = In.PlayerCleanedCm2;

		static const float ToolRumble[5] = { 0.0f, 0.25f, 0.4f, 0.6f, 0.45f };
		O.Rumble = std::min(1.0f, Activity * ToolRumble[T] * (0.4f + 0.6f * DirtSmoothed) + (O.bSquareMeter ? 0.35f : 0.0f));
		O.ToolDirt = static_cast<float>(Fill);
		return O;
	}
}
