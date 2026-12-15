// Pansélinos - test autonome du lot E0-21 (art et son du hub)
// Vérifie les réglages, les effets (décollage, souffle, trémie, pas de tir,
// éclat sur la Terre, capsule), les sons par le sol et la scène, hors moteur.
#include "Contracts/PanContractsCore.h"
#include "HubArt/PanHubArtFx.h"
#include "HubArt/PanHubArtScene.h"
#include "HubArt/PanHubArtSettings.h"
#include "HubArt/PanHubAudio.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace Pan::HubArt;
using Pan::Audio::CueId;
using Pan::Audio::SoundCommand;
using Pan::Audio::SoundOp;

namespace
{
	int Failures = 0;
	int Checks = 0;

	void Check(bool bOk, const char* What, const std::string& Detail = std::string())
	{
		++Checks;
		if (!bOk)
		{
			++Failures;
			std::printf("ÉCHEC : %s %s\n", What, Detail.c_str());
		}
	}

	std::string ReadFile(const char* Path)
	{
		std::ifstream In(Path, std::ios::binary);
		if (!In) return std::string();
		std::stringstream Ss;
		Ss << In.rdbuf();
		return Ss.str();
	}

	bool Near(double A, double B, double Tol) { return std::fabs(A - B) <= Tol; }
	double AngleDeg(const V3& A, const V3& B)
	{
		const double C = Dot(Normalize(A), Normalize(B));
		return std::acos(C > 1.0 ? 1.0 : (C < -1.0 ? -1.0 : C)) * 180.0 / 3.14159265358979323846;
	}

	HubArtSettings LoadSettings()
	{
		HubArtSettings S;
		std::string Error;
		const std::string Text = ReadFile(PAN_HUBART_DATA);
		Check(!Text.empty(), "hub_art.json lisible", PAN_HUBART_DATA);
		Check(LoadHubArtSettings(Text, S, Error), "hub_art.json se charge", Error);
		return S;
	}

	std::string Replace(std::string S, const std::string& From, const std::string& To)
	{
		const size_t P = S.find(From);
		if (P != std::string::npos) S.replace(P, From.size(), To);
		return S;
	}

	void TestSettings(const HubArtSettings& S)
	{
		const HubArtSettings D = HubArtSettings::Defaults();
		Check(S.Rockets.size() == 4, "4 fusées (celles d'E0-16)");
		Check(D.Rockets.size() == S.Rockets.size(), "défauts = fichier : nombre de fusées");
		for (size_t I = 0; I < S.Rockets.size() && I < D.Rockets.size(); ++I)
		{
			const RocketLook& A = S.Rockets[I];
			const RocketLook& B = D.Rockets[I];
			Check(A.Key == B.Key && A.Mesh == B.Mesh && A.Id == B.Id, "défauts = fichier : clé et maillage", A.Key);
			Check(Near(A.HeightM, B.HeightM, 1e-9) && Near(A.DiameterM, B.DiameterM, 1e-9) && Near(A.AccelMs2, B.AccelMs2, 1e-9)
				&& Near(A.Glow, B.Glow, 1e-9) && Near(A.BlastRadiusM, B.BlastRadiusM, 1e-9) && A.Grains == B.Grains && Near(A.Plume, B.Plume, 1e-9),
				"défauts = fichier : chiffres", A.Key);
			Check(A.Id == Pan::Contracts::KeyToId(A.Key.c_str()), "Id = KeyToId(clé)", A.Key);
			Check(S.FindRocket(A.Id) == &S.Rockets[I], "FindRocket", A.Key);
			if (I > 0)
			{
				// Plus grosse fusée : plus haute, plus d'éclat, plus de souffle (lisible de loin).
				Check(A.HeightM > S.Rockets[I - 1].HeightM && A.Glow >= S.Rockets[I - 1].Glow && A.BlastRadiusM > S.Rockets[I - 1].BlastRadiusM,
					"les fusées grandissent dans l'ordre", A.Key);
			}
		}
		Check(S.FindRocket(Pan::Contracts::KeyToId("fusee_inconnue")) == nullptr, "fusée inconnue : nullptr");
		Check(Near(S.Blast.GravityMs2, 1.62, 1e-9), "gravité lunaire 1,62 m/s²");
		Check(Near(S.Sound.SeismicSpeedMs, 100.0, 1e-9), "onde sismique 100 m/s");
		Check(Near(S.Flight.HoldS, D.Flight.HoldS, 1e-9) && Near(S.Plume.TrailLifeS, D.Plume.TrailLifeS, 1e-9) && Near(S.Pad.BlinkFastHz, 4.0, 1e-9),
			"défauts = fichier : sections");

		const std::string Text = ReadFile(PAN_HUBART_DATA);
		HubArtSettings Tmp;
		std::string Error;
		Check(!LoadHubArtSettings(Replace(Text, "\"verticale_ms\"", "\"verticale_s\""), Tmp, Error), "champ inconnu refusé");
		Check(Error.find("verticale_s") != std::string::npos, "l'erreur nomme le champ", Error);
		Check(!LoadHubArtSettings(Replace(Text, "\"eclat_permil\": 450", "\"eclat_permil\": 1450"), Tmp, Error), "hors bornes refusé");
		Check(!LoadHubArtSettings(Replace(Text, "\"cle\": \"fusee_cargo\"", "\"cle\": \"fusee_colis\""), Tmp, Error), "clé en double refusée");
		Check(!LoadHubArtSettings(Replace(Text, "\"bascule_ms\": 9000", "\"bascule_ms\": 9.5"), Tmp, Error), "nombre à virgule refusé");
		Check(!LoadHubArtSettings(Replace(Text, "\"son\":", "\"bruit\":"), Tmp, Error), "section inconnue refusée");
		Check(!LoadHubArtSettings("{", Tmp, Error), "JSON invalide refusé");
	}

	void TestSunlight()
	{
		Check(SunlitAltitude(10.0) == 0.0, "jour : éclairé au sol");
		Check(IsSunlit(0.0, 0.0), "Soleil à l'horizon : éclairé");
		// R (1 / cos 5° - 1) = 6 637 m.
		Check(Near(SunlitAltitude(-5.0), 6637.0, 10.0), "Soleil 5° sous l'horizon : lumière à ~6,6 km", std::to_string(SunlitAltitude(-5.0)));
		Check(!IsSunlit(-5.0, 6000.0) && IsSunlit(-5.0, 7000.0), "la fusée sort de l'ombre vers 6,6 km");
		Check(SunlitAltitude(-1.0) < SunlitAltitude(-2.0), "plus la nuit est avancée, plus haut");
	}

	LaunchInput MakeLaunch(uint32_t Rocket, double T0)
	{
		LaunchInput In;
		In.Rocket = Rocket;
		In.Flight = 7;
		In.Pad = { 0.0, 15.0, 0.0 };
		In.IgnitionS = T0;
		In.ArrivalS = T0 + 90.0;
		In.EarthDir = Normalize(V3{ -0.88, 0.0, 0.47 });  // Terre à l'ouest, 28° de haut
		In.SunElevationDeg = 25.0;
		In.Dirt = 1.0;
		return In;
	}

	void TestRocket(const HubArtSettings& S)
	{
		RealismSliders Sl;
		for (const RocketLook& L : S.Rockets)
		{
			const LaunchInput In = MakeLaunch(L.Id, 100.0);
			RocketShow R(In, L, S, Sl);
			const RocketState Before = R.StateAt(99.0);
			Check(!Before.bStarted && Before.Throttle == 0.0 && Near(Before.Pos.Y, 15.0, 1e-9), "avant l'allumage : posée, éteinte", L.Key);
			const RocketState Hold = R.StateAt(100.0 + 0.5 * S.Flight.HoldS);
			Check(Hold.bStarted && !Hold.bLifted && Hold.AltitudeM == 0.0 && Hold.Throttle > 0.0, "maintien : moteur allumé, encore posée", L.Key);
			Check(Hold.CoreLengthM > 0.0, "flamme au maintien", L.Key);
			// Montée verticale : z = a t² / 2.
			const double T1 = 1.0;
			const RocketState Up = R.StateAt(100.0 + S.Flight.HoldS + T1);
			Check(Near(Up.AltitudeM, 0.5 * L.AccelMs2 * T1 * T1, 0.05 * L.AccelMs2), "montée : z = a t²/2", L.Key + " " + std::to_string(Up.AltitudeM));
			Check(std::fabs(Up.Pos.X) < 1e-6 && Near(Up.Pos.Y, 15.0, 1e-6), "montée verticale d'abord", L.Key);
			double LastZ = -1.0;
			bool bMono = true;
			for (double T = 100.0; T < 100.0 + S.Flight.CutoffS; T += 0.5)
			{
				const RocketState St = R.StateAt(T);
				if (St.AltitudeM < LastZ - 1e-9) bMono = false;
				LastZ = St.AltitudeM;
			}
			Check(bMono, "l'altitude ne redescend pas pendant la poussée", L.Key);
			const RocketState Cut = R.StateAt(100.0 + S.Flight.CutoffS + 1.0);
			Check(Cut.Throttle == 0.0 && Cut.CoreLengthM == 0.0, "extinction", L.Key);
			Check(Cut.NozzleGlow > 0.5, "la tuyère rougeoie encore après l'extinction", L.Key);
			const RocketState Late = R.StateAt(100.0 + 80.0);
			Check(AngleDeg(Late.Pos - In.Pad, In.EarthDir) < 2.0, "vue du pas de tir, la fusée file vers la Terre", L.Key + " " + std::to_string(AngleDeg(Late.Pos - In.Pad, In.EarthDir)));
			Check(AngleDeg(Late.Vel, In.EarthDir) < 0.5, "vitesse finale vers la Terre", L.Key);
			Check(Late.bVisible && Late.PointBrightness > 0.0, "point lumineux visible jusqu'à la livraison", L.Key);
			Check(!R.StateAt(191.0).bVisible, "plus de fusée après la livraison", L.Key);
			Check(!R.IsFinished(190.5) && R.IsFinished(200.0), "fini après l'éclat", L.Key);
			Check(R.ImpingeEndS() > 100.0 + S.Flight.HoldS && R.ImpingeEndS() < 100.0 + S.Flight.CutoffS, "le jet cesse d'arracher le sol en montant", L.Key);
			const double ImpH = S.Blast.ImpingeDiameters * L.DiameterM;
			Check(Near(R.StateAt(R.ImpingeEndS()).AltitudeM, ImpH, 0.3 * ImpH), "fin d'arrachement à la bonne hauteur", L.Key);
		}

		// Face cachée ou Terre basse : on vise l'élévation minimale.
		const RocketLook& L = S.Rockets[0];
		LaunchInput Far = MakeLaunch(L.Id, 0.0);
		Far.bEarthAboveHorizon = false;
		RocketShow RF(Far, L, S, Sl);
		Check(Near(std::asin(RF.TargetDir().Z) * 180.0 / 3.14159265358979323846, S.Flight.MinElevationDeg, 1e-6), "Terre absente : élévation minimale");
		LaunchInput Low = MakeLaunch(L.Id, 0.0);
		Low.EarthDir = Normalize(V3{ 0.0, 1.0, 0.05 });
		RocketShow RL(Low, L, S, Sl);
		Check(RL.TargetDir().Y > 0.9 && Near(std::asin(RL.TargetDir().Z) * 180.0 / 3.14159265358979323846, S.Flight.MinElevationDeg, 1e-6), "Terre basse : son azimut, élévation minimale");

		// Nuit : panache et traînée éteints au sol, la fusée s'allume plus haut.
		LaunchInput Night = MakeLaunch(S.Rockets[3].Id, 0.0);
		Night.SunElevationDeg = -0.3;
		RocketShow RN(Night, S.Rockets[3], S, Sl);
		const double Lit = SunlitAltitude(-0.3);
		bool bSawDark = false, bSawLit = false;
		for (double T = 0.0; T < S.Flight.CutoffS; T += 0.25)
		{
			const RocketState St = RN.StateAt(T);
			if (!St.bStarted) continue;
			if (St.AltitudeM < Lit) bSawDark = bSawDark || (!St.bSunlit && St.PlumeAlpha == 0.0);
			else bSawLit = bSawLit || (St.bSunlit && St.PlumeAlpha > 0.0);
		}
		Check(bSawDark && bSawLit, "nuit : la fusée sort de l'ombre", std::to_string(Lit));
	}

	void TestTrail(const HubArtSettings& S)
	{
		const RocketLook& L = S.Rockets[2];
		RealismSliders Max;
		Max.Trail = 1.0;
		RealismSliders Real;
		Real.Trail = 0.0;
		RocketShow A(MakeLaunch(L.Id, 0.0), L, S, Max);
		RocketShow B(MakeLaunch(L.Id, 0.0), L, S, Real);
		std::vector<Sprite> Ta, Tb;
		A.TrailAt(20.0, Ta);
		B.TrailAt(20.0, Tb);
		Check(!Ta.empty() && Ta.size() > Tb.size(), "traînée : le curseur la fait durer");
		const size_t RealExpected = static_cast<size_t>(S.Plume.TrailLifeRealS / S.Plume.TrailStepS);
		Check(Tb.size() <= RealExpected + 1 && Tb.size() + 1 >= RealExpected, "traînée réelle : 1,5 s", std::to_string(Tb.size()));
		bool bOk = true;
		for (const Sprite& Sp : Ta) bOk = bOk && Sp.Kind == SpriteKind::Trail && Sp.Alpha > 0.0 && Sp.Alpha <= 1.0 && Sp.RadiusM > 0.0;
		Check(bOk, "échantillons de traînée valides");
		std::vector<Sprite> Tc;
		A.TrailAt(S.Flight.CutoffS + S.Plume.TrailLifeS + 1.0, Tc);
		Check(Tc.empty(), "traînée éteinte après extinction + vie");
		std::vector<Sprite> Td;
		A.TrailAt(-1.0, Td);
		Check(Td.empty(), "pas de traînée avant l'allumage");
	}

	void TestBlast(const HubArtSettings& S)
	{
		RealismSliders Sl;
		BlastInput In;
		In.Center = { 5.0, 5.0, 0.0 };
		In.StartS = 10.0;
		In.EndS = 12.0;
		In.InnerRadiusM = 6.0;
		In.NozzleDiameterM = 2.0;
		In.Grains = 1000;
		In.Seed = 3;
		BlastSpray B(In, S.Blast, Sl);
		Check(B.NumGrains() == 1000, "grains : nombre demandé");
		In.Strength = 0.25;
		Check(BlastSpray(In, S.Blast, Sl).NumGrains() == 250, "grains : proportionnels à la saleté");
		In.Strength = 0.0;
		Check(BlastSpray(In, S.Blast, Sl).NumGrains() == 0, "force nulle : aucun éjecta");
		Check(BlastStrength(0.0) > 0.0 && BlastStrength(0.0) < BlastStrength(1.0) && BlastStrength(1.0) == 1.0, "sol nettoyé autour : moins d'éjectas, jamais zéro");
		In.Strength = 1.0;
		RealismSliders Dusty;
		Dusty.DustVisibility = 1.0;
		Check(BlastSpray(In, S.Blast, Dusty).NumGrains() == 3000, "curseur poussière : ×3");

		std::vector<Sprite> G1, G2;
		B.GrainsAt(10.5, G1);
		B.GrainsAt(11.5, G2);
		Check(!G1.empty() && !G2.empty(), "des grains en vol");
		bool bAbove = true, bOutside = true, bLow = true;
		for (const Sprite& Sp : G2)
		{
			bAbove = bAbove && Sp.Pos.Z >= -1e-9;
			const double R = Length(V3{ Sp.Pos.X - 5.0, Sp.Pos.Y - 5.0, 0.0 });
			bOutside = bOutside && R >= In.InnerRadiusM - 1e-9;
			// Nappe rasante : jamais plus haut que v² sin² θmax / 2g.
			const double V = S.Blast.SpeedMaxMs * std::sin(S.Blast.AngleMaxDeg * 3.14159265358979323846 / 180.0);
			bLow = bLow && Sp.Pos.Z <= V * V / (2.0 * S.Blast.GravityMs2) + 1e-6;
		}
		Check(bAbove, "aucun grain sous le sol");
		Check(bOutside, "les grains partent du bord de la dalle");
		Check(bLow, "nappe rasante (balistique, pas de volute)");
		{
			// Un sprite = un paquet de fines : plus il est loin, plus il est large et pâle.
			bool bSpread = true;
			for (const Sprite& Sp : G2)
			{
				const double D = Length(V3{ Sp.Pos.X - 5.0, Sp.Pos.Y - 5.0, 0.0 });
				bSpread = bSpread && Sp.RadiusM >= S.Blast.GrainSpread * (D - In.InnerRadiusM - 2.0 * In.NozzleDiameterM) - 1e-9
					&& Sp.Alpha > 0.0 && Sp.Alpha <= 0.9 + 1e-12;
			}
			Check(bSpread, "les paquets s'étalent et pâlissent en s'éloignant");
		}
		Check(B.EndS() > 12.0 && B.EndS() < 12.0 + 2.0 * S.Blast.SpeedMaxMs * std::sin(S.Blast.AngleMaxDeg * 3.14159265358979323846 / 180.0) / S.Blast.GravityMs2 + 1e-6,
			"dernier grain retombé à temps");
		std::vector<Sprite> G3;
		B.GrainsAt(B.EndS() + 0.01, G3);
		Check(G3.empty(), "plus rien après le dernier grain");
		BlastSpray B2(In, S.Blast, Sl);
		std::vector<Sprite> G4;
		B2.GrainsAt(11.5, G4);
		bool bSame = G4.size() == G2.size();
		for (size_t I = 0; bSame && I < G4.size(); ++I) bSame = G4[I].Pos.X == G2[I].Pos.X && G4[I].Pos.Z == G2[I].Pos.Z;
		Check(bSame, "souffle reproductible (même graine, mêmes grains)");

		// Auréole : rien avant le premier décollage, puis elle grandit et s'éclaircit.
		const RocketLook& Big = S.Rockets[3];
		Check(BlastHalo(0, Big, S.Blast).Strength == 0.0, "pas d'auréole avant le 1er décollage");
		double LastS = 0.0, LastR = 0.0;
		bool bGrow = true;
		for (uint32_t N = 1; N < 60; ++N)
		{
			const HaloState H = BlastHalo(N, Big, S.Blast);
			bGrow = bGrow && H.Strength > LastS && H.RadiusM > LastR && H.Strength <= 1.0 && H.RadiusM <= Big.BlastRadiusM;
			LastS = H.Strength;
			LastR = H.RadiusM;
		}
		Check(bGrow, "l'auréole grandit avec les décollages, sans dépasser son rayon");
		Check(Near(BlastHalo(static_cast<uint32_t>(S.Blast.HaloHalfLaunches), Big, S.Blast).Strength, 0.5 * (S.Blast.HaloMinStrength + 1.0), 1e-9), "à mi-chemin après HaloHalfLaunches");
	}

	void TestPad(const HubArtSettings& S)
	{
		const RocketLook& L = S.Rockets[1];
		PadInput In;
		In.Phase = PadPhaseIn::Preparing;
		In.PhaseStartS = 0.0;
		In.PhaseEndS = 9.0;
		In.NowS = 0.0;
		Check(EvaluatePad(In, L, S.Pad, {}, nullptr).ErectorDeg == 0.0, "préparation : fusée couchée au début");
		In.NowS = 9.0;
		Check(Near(EvaluatePad(In, L, S.Pad, {}, nullptr).ErectorDeg, 90.0, 1e-9), "préparation : dressée à la fin");
		In.NowS = 4.5;
		const double Mid = EvaluatePad(In, L, S.Pad, {}, nullptr).ErectorDeg;
		Check(Mid > 10.0 && Mid < 80.0, "préparation : l'érecteur lève");
		In.Phase = PadPhaseIn::Loading;
		In.Loaded = 0.4;
		Check(Near(EvaluatePad(In, L, S.Pad, {}, nullptr).Gauge, 0.4, 1e-9), "remplissage : jauge");
		In.Phase = PadPhaseIn::Countdown;
		In.PhaseStartS = 20.0;
		In.PhaseEndS = 23.0;
		std::vector<Sprite> Vent;
		int Changes = 0;
		double Prev = -1.0;
		for (double T = 20.0; T < 23.0; T += 0.05)
		{
			In.NowS = T;
			const PadVisual V = EvaluatePad(In, L, S.Pad, {}, nullptr);
			if (Prev >= 0.0 && V.Lights != Prev) ++Changes;
			Prev = V.Lights;
		}
		// 2 s à 1 Hz (4 bascules) + 1 s à 4 Hz (8 bascules).
		Check(Changes >= 10 && Changes <= 14, "compte à rebours : les feux accélèrent", std::to_string(Changes));
		In.NowS = 21.3;
		const PadVisual V = EvaluatePad(In, L, S.Pad, {}, &Vent);
		Check(V.bVenting && !Vent.empty() && Near(V.CountdownLeftS, 1.7, 1e-9), "compte à rebours : dégazage");
		bool bFade = true;
		for (const Sprite& Sp : Vent) bFade = bFade && Sp.Kind == SpriteKind::Vent && Sp.Alpha > 0.0 && Sp.Alpha <= 0.55;
		Check(bFade, "dégazage : cristaux qui s'effacent");
	}

	void TestHopper(const HubArtSettings& S)
	{
		PourInput In;
		In.From = { 1.0, 0.0, 1.4 };
		In.To = { 0.0, 0.0, 2.2 };
		In.StartS = 5.0;
		In.MassG = 300.0;
		HopperPour P(In, S.Hopper);
		In.MassG = 40000.0;
		HopperPour Big(In, S.Hopper);
		In.MassG = 0.0;
		HopperPour None(In, S.Hopper);
		Check(P.NumGrains() >= S.Hopper.GrainsMin && Big.NumGrains() > P.NumGrains() && Big.NumGrains() <= S.Hopper.GrainsMax, "plus de poussière, plus de grains");
		Check(None.NumGrains() == 0, "réserve vide : rien");
		Check(P.EndS() <= 5.0 + S.Hopper.UnloadS + 1.15 * S.Hopper.ArcS + 1e-9 && P.EndS() > 5.0 + S.Hopper.ArcS * 0.8, "durée du vidage");
		// Les grains montent puis retombent dans la trémie (au-dessus de la sortie).
		std::vector<Sprite> G;
		P.GrainsAt(6.0, G);
		bool bBox = true;
		for (const Sprite& Sp : G) bBox = bBox && Sp.Pos.X > -0.5 && Sp.Pos.X < 1.3 && Sp.Pos.Z > 1.0;
		Check(!G.empty() && bBox, "les grains vont de la réserve à la trémie");

		std::vector<V3> Path = { { 0.0, 0.0, 2.0 }, { 0.0, 10.0, 2.0 }, { 0.0, 10.0, 8.0 } };
		std::vector<Sprite> A, B;
		ConveyorPackets(0.0, Path, S.Hopper, A);
		ConveyorPackets(0.35, Path, S.Hopper, B);
		Check(A.size() == static_cast<size_t>(std::ceil(16.0 / S.Hopper.BeltSpacingM)), "convoyeur : un paquet tous les 70 cm", std::to_string(A.size()));
		Check(!B.empty() && Near(B[0].Pos.Y, 0.35, 1e-9), "convoyeur : le tapis avance");
		Check(Near(A[15].Pos.Y, 10.0, 1e-9) && A[15].Pos.Z > 2.0, "convoyeur : suit la polyligne");
	}

	void TestEarthFlash(const HubArtSettings& S)
	{
		const EarthFlashLook& E = S.Earth;
		Check(!EarthFlashAt(89.9, 90.0, 1, 1.0, E).bActive, "pas d'éclat avant la livraison");
		const EarthFlashState Peak = EarthFlashAt(90.0 + E.RiseS, 90.0, 1, 1.0, E);
		Check(Peak.bActive && Near(Peak.Intensity, 1.0, 1e-9), "éclat au maximum après la montée");
		Check(EarthFlashAt(90.0 + E.RiseS, 90.0, 1, 0.45, E).Intensity < Peak.Intensity, "petite fusée : éclat plus faible");
		Check(EarthFlashAt(90.0 + E.RiseS + 3.0, 90.0, 1, 1.0, E).Intensity < 0.05, "l'éclat retombe");
		Check(!EarthFlashAt(120.0, 90.0, 1, 1.0, E).bActive, "éclat fini");
		bool bDisc = true;
		bool bVaries = false;
		const EarthFlashState First = EarthFlashAt(90.5, 90.0, 1, 1.0, E);
		for (uint32_t F = 1; F < 200; ++F)
		{
			const EarthFlashState St = EarthFlashAt(90.5, 90.0, F, 1.0, E);
			bDisc = bDisc && std::hypot(St.OffsetRight, St.OffsetUp) <= E.MaxOffset + 1e-9;
			bVaries = bVaries || St.OffsetRight != First.OffsetRight;
		}
		Check(bDisc && bVaries, "l'éclat tombe sur le disque, à un endroit différent à chaque vol");
	}

	void TestCapsule(const HubArtSettings& S)
	{
		CapsuleInput In;
		In.Pad = { 8.0, 7.0, 0.0 };
		In.StartS = 0.0;
		In.LandS = 20.0;
		Check(!CapsuleAt(-0.1, In, S.Capsule).bVisible, "capsule : rien avant la descente");
		Check(Near(CapsuleAt(0.0, In, S.Capsule).Pos.Z, 3000.0, 1e-6), "capsule : part de 3 km");
		double LastZ = 1e9;
		bool bDown = true, bRetroLate = true;
		for (double T = 0.0; T < 20.0; T += 0.05)
		{
			const CapsuleState C = CapsuleAt(T, In, S.Capsule);
			bDown = bDown && C.Pos.Z <= LastZ + 1e-9;
			LastZ = C.Pos.Z;
			if (T < 20.0 - S.Capsule.RetroS - 1e-9) bRetroLate = bRetroLate && C.Retro == 0.0;
		}
		Check(bDown, "capsule : descend sans remonter");
		Check(bRetroLate, "capsule : rétrofusée sur la fin seulement");
		Check(CapsuleAt(19.9, In, S.Capsule).Retro == 1.0 && CapsuleAt(19.99, In, S.Capsule).Pos.Z < 0.05, "capsule : freinée jusqu'au sol");
		const CapsuleState Landed = CapsuleAt(20.0, In, S.Capsule);
		Check(Landed.bLanded && Near(Landed.Pos.Z, 0.0, 1e-9), "capsule posée");
		const double Vend = (CapsuleAt(19.99, In, S.Capsule).Pos.Z - CapsuleAt(20.0 - 1e-6, In, S.Capsule).Pos.Z) / (0.01 - 1e-6);
		Check(std::fabs(Vend) < 1.0, "capsule : vitesse presque nulle au contact", std::to_string(Vend));
		const BlastInput B = CapsuleBlast(In, S.Capsule);
		Check(B.EndS == 20.0 && B.StartS < 20.0 && B.Grains == S.Capsule.Grains, "capsule : souffle à l'atterrissage");
	}

	size_t CountCue(const std::vector<SoundCommand>& C, SoundOp Op, CueId Cue)
	{
		size_t N = 0;
		for (const SoundCommand& X : C) N += (X.Op == Op && X.Cue == Cue) ? 1 : 0;
		return N;
	}

	void TestAudio(const HubArtSettings& S)
	{
		const RocketLook& L = S.Rockets[3];
		const V3 Pad = { 0.0, 0.0, 0.0 };
		// Auditeur à 300 m : grondement 3 s après l'allumage.
		{
			HubAudio A(S);
			ListenerState Me;
			Me.Pos = { 300.0, 0.0, 0.0 };
			std::vector<SoundCommand> Out;
			A.OnLaunch(10.0, Pad, L, 1.0);
			A.Tick(10.0, Me, Out);
			A.Tick(12.9, Me, Out);
			Check(CountCue(Out, SoundOp::PlayOneShot, CueId::LaunchRumble) == 0, "300 m : rien avant l'arrivée de l'onde");
			A.Tick(13.05, Me, Out);
			Check(CountCue(Out, SoundOp::PlayOneShot, CueId::LaunchRumble) == 1, "300 m : grondement après 3 s");
			uint32_t Handle = 0;
			for (const SoundCommand& C : Out) if (C.Cue == CueId::LaunchRumble) Handle = C.Handle;
			Check(Handle >= kHubHandleBase, "poignée du hub hors de celles du directeur");
			// Saut : le gain tombe à 0, puis revient à l'atterrissage.
			Out.clear();
			Me.bGrounded = false;
			A.Tick(14.0, Me, Out);
			Check(Out.size() >= 1 && Out[0].Op == SoundOp::SetGain && Out[0].Handle == Handle && Out[0].Gain == 0, "en l'air : on ne sent plus rien");
			Out.clear();
			Me.bGrounded = true;
			A.Tick(14.5, Me, Out);
			Check(Out.size() >= 1 && Out[0].Op == SoundOp::SetGain && Out[0].Gain > 0, "retour au sol : le grondement revient");
			A.Tick(40.0, Me, Out);
			Check(A.NumPending() == 0, "événement oublié après le son");
		}
		// Grondement : plus fort près, rien au-delà de la portée.
		{
			HubAudio A(S);
			Check(A.RumbleGain(10.0, 1.0) > A.RumbleGain(300.0, 1.0) && A.RumbleGain(300.0, 1.0) > A.RumbleGain(2000.0, 1.0), "grondement : décroît avec la distance");
			Check(A.RumbleGain(S.Sound.MaxDistanceM + 1.0, 1.0) == 0.0, "grondement : rien au-delà de la portée");
			Check(A.RumbleGain(100.0, 0.45) < A.RumbleGain(100.0, 1.0), "petite fusée : grondement plus faible");
			Check(Near(A.SeismicDelayS(500.0), 5.0, 1e-9), "onde : 5 s pour 500 m");
			ListenerState Me;
			Me.Pos = { 5000.0, 0.0, 0.0 };
			std::vector<SoundCommand> Out;
			A.OnLaunch(0.0, Pad, L, 1.0);
			for (double T = 0.0; T < 80.0; T += 0.1) A.Tick(T, Me, Out);
			Check(Out.empty() && A.NumPending() == 0, "à 5 km : rien");
		}
		// Grenaille : seulement sur le trajet, après le grondement proche.
		{
			HubAudio A(S);
			ListenerState Me;
			Me.Pos = { 40.0, 0.0, 0.0 };
			std::vector<SoundCommand> Out;
			A.OnLaunch(0.0, Pad, L, 1.0);
			for (double T = 0.0; T < 20.0; T += 0.05) A.Tick(T, Me, Out);
			Check(CountCue(Out, SoundOp::PlayOneShot, CueId::DebrisPatter) == 1, "40 m : grenaille sur la combinaison");
			size_t Stops = 0;
			for (const SoundCommand& C : Out) Stops += C.Op == SoundOp::StopLoop ? 1 : 0;
			Check(Stops == 1, "la grenaille s'arrête");
			Pan::Contracts::Permil DirtyGain = 0;
			for (const SoundCommand& C : Out) if (C.Cue == CueId::DebrisPatter) DirtyGain = C.Gain;
			HubAudio Clean(S);
			Out.clear();
			Clean.OnLaunch(0.0, Pad, L, 0.0);
			for (double T = 0.0; T < 20.0; T += 0.05) Clean.Tick(T, Me, Out);
			Pan::Contracts::Permil CleanGain = 0;
			for (const SoundCommand& C : Out) if (C.Cue == CueId::DebrisPatter) CleanGain = C.Gain;
			Check(CleanGain > 0 && CleanGain < DirtyGain, "sol propre autour : grenaille plus légère");
			HubAudio FarDebris(S);
			Out.clear();
			ListenerState Far1;
			Far1.Pos = { S.Sound.DebrisMaxRadiusM + 50.0, 0.0, 0.0 };
			FarDebris.OnLaunch(0.0, Pad, L, 1.0);
			for (double T = 0.0; T < 30.0; T += 0.05) FarDebris.Tick(T, Far1, Out);
			Check(CountCue(Out, SoundOp::PlayOneShot, CueId::DebrisPatter) == 0, "hors du trajet des éjectas : pas de grenaille");
		}
		// Bips : compte à rebours près du pas de tir seulement ; livraison et silo pour tous.
		{
			HubAudio A(S);
			ListenerState Near0, Far0;
			Near0.Pos = { 50.0, 0.0, 0.0 };
			Far0.Pos = { 1000.0, 0.0, 0.0 };
			std::vector<SoundCommand> Out;
			A.OnCountdown(1.0, Pad);
			A.Tick(1.0, Near0, Out);
			Check(CountCue(Out, SoundOp::PlayOneShot, CueId::BeepCountdown) == 1, "compte à rebours entendu à 50 m");
			Out.clear();
			A.OnCountdown(2.0, Pad);
			A.Tick(2.0, Far0, Out);
			Check(Out.empty(), "compte à rebours pas entendu à 1 km");
			A.OnDelivered(3.0);
			A.OnSiloBacklog(3.0);
			A.Tick(3.0, Far0, Out);
			Check(CountCue(Out, SoundOp::PlayOneShot, CueId::BeepDelivery) == 1 && CountCue(Out, SoundOp::PlayOneShot, CueId::BeepSiloFull) == 1, "livraison et silo : toute l'équipe");
		}
		// Capsule : contact par le sol, plus faible qu'une fusée.
		{
			HubAudio A(S);
			ListenerState Me;
			Me.Pos = { 30.0, 0.0, 0.0 };
			std::vector<SoundCommand> Out;
			A.OnCapsuleLanded(0.0, Pad);
			for (double T = 0.0; T < 5.0; T += 0.05) A.Tick(T, Me, Out);
			Check(CountCue(Out, SoundOp::PlayOneShot, CueId::CapsuleTouchdown) == 1, "capsule posée : sentie par le sol");
		}
		// Convoyeur : seulement sur sa plateforme, quand il tourne.
		{
			HubAudio A(S);
			ListenerState Me;
			Me.Pos = { 1.0, 0.0, 0.0 };
			std::vector<SoundCommand> Out;
			A.Tick(0.0, Me, Out);
			A.SetConveyor(true, Pad);
			A.Tick(1.0, Me, Out);
			Check(CountCue(Out, SoundOp::StartLoop, CueId::ConveyorHum) == 1, "convoyeur : démarre près de la trémie");
			A.Tick(2.0, Me, Out);
			Check(CountCue(Out, SoundOp::StartLoop, CueId::ConveyorHum) == 1, "convoyeur : une seule boucle");
			Me.Pos = { 20.0, 0.0, 0.0 };
			A.Tick(3.0, Me, Out);
			Check(Out.back().Op == SoundOp::StopLoop, "convoyeur : s'arrête quand on s'éloigne");
		}
		// Les nouveaux sons sont dans la banque d'E0-9 avec le bon canal.
		const CueId Contact[] = { CueId::LaunchRumble, CueId::DebrisPatter, CueId::CapsuleTouchdown, CueId::ConveyorHum };
		for (CueId C : Contact)
		{
			const Pan::Audio::SoundCueInfo* Info = Pan::Audio::FindCue(C);
			Check(Info && Info->Channel == Pan::Audio::SoundChannel::Contact, "son du sol : canal contact");
		}
		const CueId Helmet[] = { CueId::BeepCountdown, CueId::BeepDelivery, CueId::BeepSiloFull };
		for (CueId C : Helmet)
		{
			const Pan::Audio::SoundCueInfo* Info = Pan::Audio::FindCue(C);
			Check(Info && Info->Channel == Pan::Audio::SoundChannel::Helmet, "bip du hub : canal casque");
		}
	}

	uint64_t Fnv(uint64_t H, double V)
	{
		const int64_t Q = static_cast<int64_t>(std::llround(V * 1000.0));
		for (int I = 0; I < 8; ++I)
		{
			H ^= static_cast<uint64_t>((Q >> (8 * I)) & 0xFF);
			H *= 0x100000001B3ull;
		}
		return H;
	}

	void TestScene(const HubArtSettings& S)
	{
		RealismSliders Sl;
		HubArtScene Scene(S, Sl);
		LaunchInput Bad = MakeLaunch(12345u, 0.0);
		Check(!Scene.OnLaunch(Bad), "fusée inconnue refusée");
		HubArtFrame F;
		const V3 PadC = { 0.0, 15.0, 0.0 };
		uint64_t H = 0xCBF29CE484222325ull;
		for (uint32_t K = 0; K < 3; ++K)
		{
			LaunchInput In = MakeLaunch(S.Rockets[K].Id, 30.0 * K);
			In.Flight = K + 1;
			Check(Scene.OnLaunch(In), "décollage accepté");
		}
		PourInput P;
		P.From = { 1.0, 0.0, 1.4 };
		P.To = { 0.0, 0.0, 2.2 };
		P.StartS = 1.0;
		P.MassG = 300.0;
		Scene.OnUnload(P);
		CapsuleInput C;
		C.Pad = { 8.0, 7.0, 0.0 };
		C.StartS = 2.0;
		C.LandS = 22.0;
		Scene.OnCapsule(C);
		size_t MaxSprites = 0;
		bool bSawFlash = false, bSawCapsule = false;
		for (double T = 0.0; T < 200.0; T += 0.5)
		{
			Scene.Evaluate(T, F);
			MaxSprites = std::max(MaxSprites, F.Sprites.size());
			bSawFlash = bSawFlash || !F.Flashes.empty();
			bSawCapsule = bSawCapsule || !F.Capsules.empty();
			for (const Sprite& Sp : F.Sprites) H = Fnv(Fnv(Fnv(H, Sp.Pos.X), Sp.Pos.Y), Sp.Pos.Z);
			for (const RocketDraw& R : F.Rockets) H = Fnv(H, R.State.AltitudeM);
		}
		Check(MaxSprites > 100, "la scène dessine des grains et la traînée");
		Check(bSawFlash && bSawCapsule, "la scène montre l'éclat et la capsule");
		Check(Scene.NumActive() == 0, "tout est oublié à la fin");
		Scene.Evaluate(500.0, F);
		Check(F.Rockets.empty() && F.Sprites.empty() && F.Flashes.empty(), "plus rien à dessiner");
		Check(F.Halos.size() == 1 && F.Halos[0].State.Strength > 0.0 && Scene.LaunchCount(PadC) == 3, "l'auréole reste après 3 décollages");
		const double R3 = F.Halos[0].State.RadiusM;
		Check(R3 < S.Rockets[2].BlastRadiusM, "auréole : rayon de la plus grosse fusée partie");
		HubArtScene Restored(S, Sl);
		Restored.SetLaunchCount(PadC, 3, S.Rockets[2].Id);
		Restored.Evaluate(0.0, F);
		Check(F.Halos.size() == 1 && Near(F.Halos[0].State.RadiusM, R3, 1e-9), "auréole reprise de la sauvegarde");

		// Même scénario rejoué : mêmes images (effets identiques sur chaque machine).
		HubArtScene Again(S, Sl);
		uint64_t H2 = 0xCBF29CE484222325ull;
		for (uint32_t K = 0; K < 3; ++K)
		{
			LaunchInput In = MakeLaunch(S.Rockets[K].Id, 30.0 * K);
			In.Flight = K + 1;
			Again.OnLaunch(In);
		}
		Again.OnUnload(P);
		Again.OnCapsule(C);
		for (double T = 0.0; T < 200.0; T += 0.5)
		{
			Again.Evaluate(T, F);
			for (const Sprite& Sp : F.Sprites) H2 = Fnv(Fnv(Fnv(H2, Sp.Pos.X), Sp.Pos.Y), Sp.Pos.Z);
			for (const RocketDraw& R : F.Rockets) H2 = Fnv(H2, R.State.AltitudeM);
		}
		Check(H == H2, "scène rejouable à l'identique");
		// Positions au millimètre : doit être la même sur tous les compilateurs (check_empreintes).
		std::printf("EMPREINTE scene=%016llx\n", static_cast<unsigned long long>(H));
	}
}

int main()
{
	const HubArtSettings S = LoadSettings();
	if (Failures)
	{
		std::printf("%d vérifications, %d échecs\n", Checks, Failures);
		return 1;
	}
	TestSettings(S);
	TestSunlight();
	TestRocket(S);
	TestTrail(S);
	TestBlast(S);
	TestPad(S);
	TestHopper(S);
	TestEarthFlash(S);
	TestCapsule(S);
	TestAudio(S);
	TestScene(S);
	std::printf("%d vérifications, %d échecs\n", Checks, Failures);
	if (Failures == 0) std::printf("OK\n");
	return Failures == 0 ? 0 : 1;
}
