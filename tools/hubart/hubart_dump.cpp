// Pansélinos - lot E0-21 : déroule une scène type du hub avec le vrai cœur
// (PanHubArtScene, PanHubAudio) et écrit, image par image, ce qu'il faut
// dessiner et entendre. Sert à l'aperçu three.js et à la vidéo du décollage
// (tools/hubart/apercu/), pour que l'aperçu montre exactement ce que le jeu
// calculera.
//
//   hubart_dump <hub_art.json> <dossier de sortie> [fps] [nuit]
//
// Sortie : scene.json (plans, caméras, fusées, pas de tir, éclats, auréole,
// ordres de son) et sprites.bin (float32 : par image, le nombre de sprites
// puis 9 valeurs par sprite : x y z rayon alpha type éclairé vx vy vz, repère
// du hub, Z haut).
//
// Le vol est raccourci à 24 s pour l'aperçu (90 s dans le jeu, E0-16).
#include "HubArt/PanHubArtFx.h"
#include "HubArt/PanHubArtScene.h"
#include "HubArt/PanHubArtSettings.h"
#include "HubArt/PanHubAudio.h"
#include "Contracts/PanContractsCore.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace Pan::HubArt;

namespace
{
	constexpr double kPi = 3.14159265358979323846;

	struct Shot
	{
		const char* Name;
		double Start;
		double End;
		V3 Eye0, Eye1;      // caméra (interpolée)
		V3 Look0, Look1;    // point visé
		double Fov0, Fov1;  // champ vertical (degrés)
		int Follow; // 0 : fixe ; 1 : vise la fusée (mélangé à Look) ; 2 : cadre ensemble le pas de tir et la fusée
	};

	V3 Dir(double AzDeg, double ElDeg)
	{
		// Azimut depuis le nord, vers l'est.
		const double A = AzDeg * kPi / 180.0, E = ElDeg * kPi / 180.0;
		return { std::sin(A) * std::cos(E), std::cos(A) * std::cos(E), std::sin(E) };
	}

	std::string Num(double V)
	{
		char B[64];
		std::snprintf(B, sizeof(B), "%.4f", V);
		return B;
	}

	std::string Vec(const V3& V) { return "[" + Num(V.X) + "," + Num(V.Y) + "," + Num(V.Z) + "]"; }

	std::string ReadFile(const char* Path)
	{
		std::ifstream In(Path, std::ios::binary);
		std::stringstream Ss;
		Ss << In.rdbuf();
		return Ss.str();
	}
}

int main(int Argc, char** Argv)
{
	if (Argc < 3)
	{
		std::fprintf(stderr, "usage : hubart_dump <hub_art.json> <sortie> [fps] [nuit]\n");
		return 2;
	}
	HubArtSettings S;
	std::string Error;
	if (!LoadHubArtSettings(ReadFile(Argv[1]), S, Error))
	{
		std::fprintf(stderr, "%s\n", Error.c_str());
		return 1;
	}
	const double Fps = Argc > 3 ? std::atof(Argv[3]) : 30.0;
	const bool bNight = Argc > 4 && std::strcmp(Argv[4], "nuit") == 0;
	const std::string OutDir = Argv[2];

	// Base Tranquillité (0,67° N, 23,47° E) : la Terre à l'ouest, à ~66° de
	// haut ; Soleil levant à l'est, bas (≈ 11° le jour de l'alunissage d'Apollo 11).
	const V3 EarthDir = Dir(268.0, 66.0);
	const double SunEl = bNight ? -1.5 : 12.0;
	const V3 SunDir = bNight ? Dir(90.0, -1.5) : Dir(95.0, 12.0);

	// Plan du QG d'E0-18 (m) : trémie à l'origine, pas de tir à 15 m au nord.
	const V3 Pad = { 0.0, 15.0, 0.0 };
	const V3 Hopper = { 0.0, 0.0, 0.0 };
	const V3 Silo = { 5.5, 7.5, 0.0 };
	const std::vector<V3> Belt1 = { { 0.0, 0.9, 0.9 }, { 4.6, 6.6, 10.6 } };
	const std::vector<V3> Belt2 = { { 6.1, 8.9, 8.2 }, { 7.6, 14.0, 8.2 } };

	const RocketLook& Rocket = S.Rockets.back();  // Gros-porteur : le plus visuel
	const double TLoad = -20.0, TCount = 4.0, TIgn = 7.0, TArr = TIgn + 24.0, TEnd = 36.0;

	RealismSliders Sl;  // traînée au maximum (Proposition), poussière réelle
	HubArtScene Scene(S, Sl);
	HubAudio Audio(S);

	PourInput Pour;
	Pour.From = { 2.0, -0.25, 2.25 };
	Pour.To = { 0.0, 0.0, 2.2 };
	Pour.StartS = 0.6;
	Pour.MassG = 40000.0;
	Pour.Seed = 11;
	Scene.OnUnload(Pour);

	LaunchInput L;
	L.Rocket = Rocket.Id;
	L.Flight = 1;
	L.Pad = Pad;
	L.IgnitionS = TIgn;
	L.ArrivalS = TArr;
	L.EarthDir = EarthDir;
	L.SunElevationDeg = SunEl;
	// Fin d'ère 0 : le QG est nettoyé, mais pas tout l'anneau du pas de tir ;
	// 12 décollages ont déjà blanchi l'auréole (elle grandit avec celui-ci).
	L.Dirt = 0.6;
	Scene.SetLaunchCount(Pad, 12, Rocket.Id);

	// Plans de la vidéo (caméras), et position de l'auditeur (= caméra).
	const V3 Up = { 0.0, 0.0, 1.0 };
	const V3 EarthEye{ 30.0, -20.0, 1.8 };
	const Shot Shots[] = {
		{ "tremie", 0.0, 4.0, { 5.2, -6.0, 1.7 }, { 4.6, -5.4, 1.9 }, { 0.6, 0.4, 1.7 }, { 0.6, 2.0, 2.4 }, 55.0, 55.0, 0 },
		{ "compte_a_rebours", 4.0, 7.0, { 30.0, 46.0, 1.7 }, { 28.5, 44.0, 1.7 }, { 0.0, 15.0, 7.0 }, { 0.0, 15.0, 7.5 }, 48.0, 48.0, 0 },
		{ "decollage", 7.0, 17.0, { 28.5, 44.0, 1.7 }, { 34.0, 52.0, 1.9 }, { 0.0, 15.0, 7.5 }, { 0.0, 15.0, 7.5 }, 48.0, 62.0, 1 },
		{ "large", 17.0, 26.0, { 520.0, -380.0, 25.0 }, { 560.0, -420.0, 40.0 }, { 0.0, 15.0, 40.0 }, { 0.0, 15.0, 160.0 }, 30.0, 30.0, 2 },
		{ "terre", 26.0, TArr, EarthEye, EarthEye, EarthEye + EarthDir * 1000.0, EarthEye + EarthDir * 1000.0, 30.0, 9.0, 0 },
		{ "livraison", TArr, TEnd, EarthEye, EarthEye, EarthEye + EarthDir * 1000.0, EarthEye + EarthDir * 1000.0, 8.0, 7.0, 0 },
	};

	std::ofstream Bin(OutDir + "/sprites.bin", std::ios::binary);
	std::ostringstream J;
	J << "{\n\"fps\":" << Num(Fps) << ",\"nuit\":" << (bNight ? "true" : "false") << ",\n";
	J << "\"terre\":" << Vec(EarthDir) << ",\"soleil\":" << Vec(SunDir) << ",\"soleil_elevation\":" << Num(SunEl) << ",\n";
	J << "\"pas_de_tir\":" << Vec(Pad) << ",\"tremie\":" << Vec(Hopper) << ",\"silo\":" << Vec(Silo) << ",\n";
	J << "\"tapis\":[" << Vec(Belt1[0]) << "," << Vec(Belt1[1]) << "," << Vec(Belt2[0]) << "," << Vec(Belt2[1]) << "],\n";
	J << "\"fusee\":{\"cle\":\"" << Rocket.Key << "\",\"maillage\":\"" << Rocket.Mesh << "\",\"hauteur\":" << Num(Rocket.HeightM) << ",\"diametre\":" << Num(Rocket.DiameterM) << "},\n";
	J << "\"plans\":[";
	for (size_t I = 0; I < sizeof(Shots) / sizeof(Shots[0]); ++I)
	{
		J << (I ? "," : "") << "{\"nom\":\"" << Shots[I].Name << "\",\"debut\":" << Num(Shots[I].Start) << ",\"fin\":" << Num(Shots[I].End) << "}";
	}
	J << "],\n\"images\":[\n";

	std::vector<Pan::Audio::SoundCommand> Cmds;
	std::ostringstream A;
	bool bFirstAudio = true;
	bool bLaunched = false, bCountdown = false, bDelivered = false;
	const int N = static_cast<int>(std::lround(TEnd * Fps));
	HubArtFrame F;
	for (int K = 0; K < N; ++K)
	{
		const double T = K / Fps;
		if (!bCountdown && T >= TCount)
		{
			bCountdown = true;
			Audio.OnCountdown(T, Pad);
		}
		if (!bLaunched && T >= TIgn)
		{
			bLaunched = true;
			Scene.OnLaunch(L);
			Audio.OnLaunch(T, Pad, Rocket, L.Dirt);
		}
		if (!bDelivered && T >= TArr)
		{
			bDelivered = true;
			Audio.OnDelivered(T);
		}
		Scene.Evaluate(T, F);

		// Pas de tir.
		PadInput P;
		P.NowS = T;
		P.Rocket = Rocket.Id;
		P.Seed = 1;
		if (T < TCount)
		{
			P.Phase = PadPhaseIn::Loading;
			P.PhaseStartS = TLoad;
			P.Loaded = 0.72 + 0.28 * (T / TCount);
		}
		else
		{
			P.Phase = PadPhaseIn::Countdown;
			P.PhaseStartS = TCount;
			P.PhaseEndS = TIgn;
			P.Loaded = 1.0;
		}
		std::vector<Sprite> Vent;
		const PadVisual PV = EvaluatePad(P, Rocket, S.Pad, Pad, T < TIgn ? &Vent : nullptr);
		double Travel = 0.0;
		if (T < TCount) Travel = (T - TLoad) * S.Hopper.BeltSpeedMs;
		std::vector<Sprite> Packets;
		if (T < TCount)
		{
			ConveyorPackets(Travel, Belt1, S.Hopper, Packets);
			ConveyorPackets(Travel, Belt2, S.Hopper, Packets);
		}

		// Caméra.
		const Shot* Sh = &Shots[0];
		for (const Shot& X : Shots) if (T >= X.Start && T < X.End) Sh = &X;
		const double U = (T - Sh->Start) / (Sh->End - Sh->Start);
		const double Us = U * U * (3.0 - 2.0 * U);
		V3 Eye = Sh->Eye0 * (1.0 - Us) + Sh->Eye1 * Us;
		V3 Look = Sh->Look0 * (1.0 - Us) + Sh->Look1 * Us;
		double Fov = Sh->Fov0 * (1.0 - Us) + Sh->Fov1 * Us;
		if (Sh->Follow == 1 && !F.Rockets.empty())
		{
			const RocketState& R = F.Rockets.front().State;
			const V3 Mid = R.Pos + R.Axis * (0.5 * Rocket.HeightM);
			const double W = 0.75 * std::min(1.0, R.AltitudeM / 60.0);
			Look = Look * (1.0 - W) + Mid * W;
		}
		else if (Sh->Follow == 2 && !F.Rockets.empty())
		{
			// Le sol (pas de tir, auréole) en bas de l'image, la fusée en haut.
			const RocketState& R = F.Rockets.front().State;
			const V3 ToPad = Normalize(Pad - Eye, { 0.0, 1.0, 0.0 }), ToRocket = Normalize(R.Pos - Eye, { 0.0, 0.0, 1.0 });
			const double Ang = std::acos(std::max(-1.0, std::min(1.0, Dot(ToPad, ToRocket)))) * 180.0 / 3.14159265358979;
			Look = Eye + Normalize(ToPad + ToRocket, ToPad) * 100.0;
			Fov = std::max(Fov, std::min(85.0, Ang * 1.35));
		}
		(void)Up;

		// Son : l'auditeur est la caméra, pieds au sol.
		ListenerState Me;
		Me.Pos = { Eye.X, Eye.Y, 0.0 };
		Me.bGrounded = true;
		Audio.SetConveyor(T < TCount, Hopper + V3{ 2.1, 0.0, 0.0 });
		Cmds.clear();
		Audio.Tick(T, Me, Cmds);
		for (const auto& C : Cmds)
		{
			const Pan::Audio::SoundCueInfo* Info = Pan::Audio::FindCue(C.Cue);
			A << (bFirstAudio ? "" : ",\n") << "{\"t\":" << Num(T) << ",\"op\":" << int(C.Op) << ",\"cle\":\"" << (Info ? Info->Key : "") << "\",\"poignee\":" << C.Handle
			  << ",\"gain\":" << Num(C.Gain / 1000.0) << ",\"fondu_ms\":" << C.FadeMs << "}";
			bFirstAudio = false;
		}

		J << (K ? ",\n" : "") << "{\"t\":" << Num(T) << ",\"plan\":\"" << Sh->Name << "\",\"oeil\":" << Vec(Eye) << ",\"vise\":" << Vec(Look) << ",\"fov\":" << Num(Fov);
		J << ",\"pad\":{\"erecteur\":" << Num(PV.ErectorDeg) << ",\"jauge\":" << Num(PV.Gauge) << ",\"feux\":" << Num(PV.Lights) << ",\"sur_pad\":" << (F.Rockets.empty() && T < TIgn ? "true" : "false") << "}";
		J << ",\"fusees\":[";
		for (size_t I = 0; I < F.Rockets.size(); ++I)
		{
			const RocketState& R = F.Rockets[I].State;
			J << (I ? "," : "") << "{\"pos\":" << Vec(R.Pos) << ",\"axe\":" << Vec(R.Axis) << ",\"alt\":" << Num(R.AltitudeM) << ",\"poussee\":" << Num(R.Throttle)
			  << ",\"tuyere\":" << Num(R.NozzleGlow) << ",\"coeur\":[" << Num(R.CoreLengthM) << "," << Num(R.CoreRadiusM) << "],\"panache\":[" << Num(R.PlumeLengthM) << ","
			  << Num(R.PlumeHalfAngleDeg) << "," << Num(R.PlumeAlpha) << "],\"eclaire\":" << (R.bSunlit ? "true" : "false") << ",\"point\":" << Num(R.PointBrightness) << "}";
		}
		J << "],\"eclats\":[";
		for (size_t I = 0; I < F.Flashes.size(); ++I)
		{
			const EarthFlashState& E = F.Flashes[I].State;
			J << (I ? "," : "") << "{\"i\":" << Num(E.Intensity) << ",\"x\":" << Num(E.OffsetRight) << ",\"y\":" << Num(E.OffsetUp) << ",\"taille\":" << Num(E.SizeRadii)
			  << ",\"anneau\":" << Num(E.RingRadii) << ",\"anneau_a\":" << Num(E.RingAlpha) << "}";
		}
		J << "],\"aureole\":[";
		for (size_t I = 0; I < F.Halos.size(); ++I)
		{
			J << (I ? "," : "") << "{\"c\":" << Vec(F.Halos[I].Center) << ",\"r\":" << Num(F.Halos[I].State.RadiusM) << ",\"f\":" << Num(F.Halos[I].State.Strength) << "}";
		}
		J << "]}";

		std::vector<Sprite> All = F.Sprites;
		All.insert(All.end(), Vent.begin(), Vent.end());
		All.insert(All.end(), Packets.begin(), Packets.end());
		const float Count = static_cast<float>(All.size());
		Bin.write(reinterpret_cast<const char*>(&Count), sizeof(float));
		for (const Sprite& Sp : All)
		{
			const float V[9] = { static_cast<float>(Sp.Pos.X), static_cast<float>(Sp.Pos.Y), static_cast<float>(Sp.Pos.Z), static_cast<float>(Sp.RadiusM),
				static_cast<float>(Sp.Alpha), static_cast<float>(static_cast<int>(Sp.Kind)), Sp.bSunlit ? 1.0f : 0.0f,
				static_cast<float>(Sp.Vel.X), static_cast<float>(Sp.Vel.Y) };
			Bin.write(reinterpret_cast<const char*>(V), sizeof(V));
			const float Vz = static_cast<float>(Sp.Vel.Z);
			Bin.write(reinterpret_cast<const char*>(&Vz), sizeof(float));
		}
	}
	J << "\n],\n\"son\":[\n" << A.str() << "\n]}\n";
	std::ofstream(OutDir + "/scene.json") << J.str();
	std::printf("%d images, vidéo de %.1f s\n", N, TEnd);
	return 0;
}
