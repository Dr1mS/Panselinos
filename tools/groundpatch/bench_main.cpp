// Pansélinos - banc autonome GroundPatch (lot B)
// Usage : groundpatch_bench [--runs N] [--out DOSSIER] [--quick]
// Sortie : lignes "TEST ... OK|ECHEC", puis lignes "HASH nom=valeur" à comparer
// entre exécutions, compilateurs et machines (check_determinism.sh).
#include "GroundPatch/PanGroundPatch.h"
#include "GroundPatch/PanDetMath.h"
#include "GroundPatch/PanCubeSphere.h"
#include "PanFloatModel.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

// L'échantillonneur fait partie du calcul : il doit être compilé, lui aussi,
// en mode flottant strict (même règle pour l'échantillonneur réel dans Unreal).
PAN_FP_STRICT_BEGIN
#include "SyntheticSampler.h"

using namespace PanGround;

namespace
{
	int GFailures = 0;
	double GCraterMax = 0.0;

	void Report(const char* Name, bool bOk, const std::string& Detail)
	{
		std::printf("TEST %-38s %s  %s\n", Name, bOk ? "OK   " : "ECHEC", Detail.c_str());
		if (!bOk) ++GFailures;
	}

	std::string Fmt(const char* F, double A = 0, double B = 0, double C = 0, double D = 0)
	{
		char Buf[512];
		std::snprintf(Buf, sizeof(Buf), F, A, B, C, D);
		return Buf;
	}

	PanParallelFor MakeThreadPoolFor(int Threads)
	{
		return [Threads](int NumTasks, const std::function<void(int)>& Task)
		{
			std::atomic<int> Next(0);
			auto Worker = [&]() { for (int T = Next++; T < NumTasks; T = Next++) Task(T); };
			std::vector<std::thread> Pool;
			for (int K = 1; K < Threads; ++K) Pool.emplace_back(Worker);
			Worker();
			for (auto& Th : Pool) Th.join();
		};
	}

	struct Timing { double Min, Median; };
	Timing Stats(std::vector<double> V)
	{
		std::sort(V.begin(), V.end());
		return { V.front(), V[V.size() / 2] };
	}

	void LatticeToLatLon(const PanPatchResult& R, double DX, double DY, double& Lat, double& Lon)
	{
		const PanPatchFrame& F = R.frame;
		double P[3];
		for (int K = 0; K < 3; ++K) P[K] = F.origin[K] + DX * F.east[K] + DY * F.north[K];
		DetMath::UnitToLatLon(P, Lat, Lon);
	}

	// Hauteur bilinéaire d'un patch au point (X, Y) de son repère (m, depuis l'origine).
	bool PatchHeightAt(const PanPatchResult& R, double X, double Y, double& Out)
	{
		const int N = R.n;
		const double S = R.frame.stepM;
		const double FX = X / S + double(N / 2), FY = Y / S + double(N / 2);
		if (FX < 0 || FY < 0 || FX > N - 1 || FY > N - 1) return false;
		int IA = std::min(int(std::floor(FX)), N - 2), JA = std::min(int(std::floor(FY)), N - 2);
		const double TX = FX - IA, TY = FY - JA;
		const float* H = R.heightsM.data();
		// Triangles du maillage (diagonale i,j -> i+1,j+1), comme un rendu le ferait.
		const double H00 = H[JA * N + IA], H10 = H[JA * N + IA + 1], H01 = H[(JA + 1) * N + IA], H11 = H[(JA + 1) * N + IA + 1];
		if (TX >= TY) Out = H00 + (H10 - H00) * TX + (H11 - H10) * TY;
		else Out = H00 + (H01 - H00) * TY + (H11 - H01) * TX;
		return true;
	}

	void WriteHillshadePng(const std::string& Path, const PanPatchResult& R, int I0, int J0, int Size, double SunAzDeg, double SunElDeg)
	{
		// PGM binaire (converti en PNG par le script s'il le peut).
		double SA, CA, SE, CE;
		DetMath::SinCos(SunAzDeg * DetMath::kDegToRad, SA, CA);
		DetMath::SinCos(SunElDeg * DetMath::kDegToRad, SE, CE);
		const double L[3] = { SA * CE, CA * CE, SE }; // azimut depuis le nord, vers l'est
		std::vector<unsigned char> Img(size_t(Size) * Size);
		for (int Y = 0; Y < Size; ++Y)
			for (int X = 0; X < Size; ++X)
			{
				const int I = I0 + X, J = J0 + (Size - 1 - Y);
				const float* Nm = &R.normals[(size_t(J) * R.n + I) * 3];
				double Lum = Nm[0] * L[0] + Nm[1] * L[1] + Nm[2] * L[2];
				if (Lum < 0) Lum = 0;
				const double V = 255.0 * std::min(1.0, 0.04 + 0.96 * Lum / std::max(0.2, SE) * 0.6);
				Img[size_t(Y) * Size + X] = (unsigned char)(V);
			}
		FILE* F = std::fopen(Path.c_str(), "wb");
		if (!F) return;
		std::fprintf(F, "P5\n%d %d\n255\n", Size, Size);
		std::fwrite(Img.data(), 1, Img.size(), F);
		std::fclose(F);
	}
}

int main(int Argc, char** Argv)
{
	int Runs = 5;
	bool bQuick = false;
	std::string OutDir;
	for (int K = 1; K < Argc; ++K)
	{
		if (!std::strcmp(Argv[K], "--runs") && K + 1 < Argc) Runs = std::atoi(Argv[++K]);
		else if (!std::strcmp(Argv[K], "--out") && K + 1 < Argc) OutDir = Argv[++K];
		else if (!std::strcmp(Argv[K], "--quick")) bQuick = true;
		else if (!std::strcmp(Argv[K], "--crater-max") && K + 1 < Argc) GCraterMax = std::atof(Argv[++K]);
	}
	const unsigned HW = std::max(1u, std::thread::hardware_concurrency());
	std::printf("Banc GroundPatch : %d executions, %u threads materiels\n\n", Runs, HW);

	const double A11Lat = 0.674, A11Lon = 23.473; // site Apollo 11 du POC
	const uint64_t Seed = 42;

	PanBench::SyntheticSampler Synth;
	Synth.BuildWindow(A11Lat, A11Lon, 0.08);
	PanHeightSampler Sampler = [&Synth](double La, double Lo) { return Synth(La, Lo); };

	PanGroundParams Params;
	if (GCraterMax > 0.0) { Params.craterMaxDiameterM = GCraterMax; std::printf("craterMaxDiameterM = %.0f m\n\n", GCraterMax); }
	PanPatchRequest Req;
	Req.latDeg = A11Lat; Req.lonDeg = A11Lon; Req.seed = Seed;

	// ---------------------------------------------------------- 1. Temps, mono-thread
	std::vector<double> TSerial, TParallel;
	std::vector<uint64_t> Hashes;
	PanPatchResult A;
	for (int K = 0; K < Runs; ++K)
	{
		A = BuildGroundPatch(Req, Sampler, Params);
		if (!A.valid) { std::printf("Erreur : %s\n", A.error.c_str()); return 2; }
		TSerial.push_back(A.stats.totalMs);
		Hashes.push_back(A.hash);
	}
	{
		const Timing T = Stats(TSerial);
		Report("temps mono-thread <= 200 ms", T.Median <= 200.0, Fmt("min %.1f ms, mediane %.1f ms", T.Min, T.Median));
		std::printf("     detail : grille brute %.1f ms (%d appels hauteur), interpolation %.1f ms, crateres %.1f ms, finition %.1f ms, blocs %.1f ms\n",
			A.stats.coarseMs, A.stats.samplerCalls, A.stats.interpMs, A.stats.cratersMs, A.stats.finalizeMs, A.stats.rocksMs);
		std::printf("     n = %d (%d sommets), %zu crateres, %zu blocs, %d cellules de semis, compensation moyenne %.3f m\n",
			A.n, A.n * A.n, A.craters.size(), A.rocks.size(), A.stats.featureCells, A.stats.craterMeanCompensationM);
	}

	// ---------------------------------------------------------- 2. Temps, multi-thread + même hash
	const PanParallelFor Pool = MakeThreadPoolFor(int(HW));
	for (int K = 0; K < Runs; ++K)
	{
		PanPatchResult B = BuildGroundPatch(Req, Sampler, Params, Pool);
		TParallel.push_back(B.stats.totalMs);
		Hashes.push_back(B.hash);
	}
	{
		const Timing T = Stats(TParallel);
		std::printf("TEST %-38s info   min %.1f ms, mediane %.1f ms sur %u threads\n", "temps multi-thread", T.Min, T.Median, HW);
		bool bSame = true;
		for (uint64_t H : Hashes) bSame &= (H == Hashes[0]);
		Report("hash stable (runs + threads)", bSame, Fmt("%.0f patchs identiques", double(Hashes.size())));
	}

	// ---------------------------------------------------------- 3. Raccord : deux patchs qui se chevauchent
	{
		double LatB, LonB;
		LatticeToLatLon(A, 128.0, 64.0, LatB, LonB); // déplacement typique avant reconstruction
		PanPatchRequest ReqB = Req; ReqB.latDeg = LatB; ReqB.lonDeg = LonB;
		PanPatchResult B = BuildGroundPatch(ReqB, Sampler, Params, Pool);
		const bool bSameAnchor = B.frame.anchorCellId == A.frame.anchorCellId;
		const int64_t Fade = int64_t(std::ceil(Params.edgeFadeM / Req.stepM)) + 1; // +1 : normales
		const int64_t CI0 = std::max(A.frame.latticeI0, B.frame.latticeI0) + Fade;
		const int64_t CJ0 = std::max(A.frame.latticeJ0, B.frame.latticeJ0) + Fade;
		const int64_t CI1 = std::min(A.frame.latticeI0, B.frame.latticeI0) + A.n - 1 - Fade;
		const int64_t CJ1 = std::min(A.frame.latticeJ0, B.frame.latticeJ0) + A.n - 1 - Fade;
		const uint64_t HA = HashLatticeRegion(A, CI0, CJ0, CI1, CJ1);
		const uint64_t HB = HashLatticeRegion(B, CI0, CJ0, CI1, CJ1);
		Report("raccord : meme ancre", bSameAnchor, Fmt("decalage B = (%.0f, %.0f) sommets", double(B.frame.latticeI0 - A.frame.latticeI0), double(B.frame.latticeJ0 - A.frame.latticeJ0)));
		Report("raccord : hash zone commune identique", HA != 0 && HA == HB,
			Fmt("zone %.0f x %.0f sommets, hash %.0f", double(CI1 - CI0 + 1), double(CJ1 - CJ0 + 1), double(HA & 0xFFFFFFFF)));

		// Blocs et cratères de la zone commune : mêmes positions dans le réseau.
		auto ToLattice = [&](const PanPatchResult& R, const PanVec3f& Pos, double& X, double& Y)
		{
			X = double(Pos.x) + double(R.frame.latticeI0 + R.n / 2) * R.frame.stepM;
			Y = double(Pos.y) + double(R.frame.latticeJ0 + R.n / 2) * R.frame.stepM;
		};
		const double X0 = CI0 * Req.stepM, X1 = CI1 * Req.stepM, Y0 = CJ0 * Req.stepM, Y1 = CJ1 * Req.stepM;
		std::map<uint64_t, std::vector<double>> RocksA, RocksB;
		for (const Rock& Rk : A.rocks) { double X, Y; ToLattice(A, Rk.pos, X, Y); if (X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1) RocksA[Rk.seed] = { X, Y, Rk.pos.z, Rk.radiusM }; }
		for (const Rock& Rk : B.rocks) { double X, Y; ToLattice(B, Rk.pos, X, Y); if (X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1) RocksB[Rk.seed] = { X, Y, Rk.pos.z, Rk.radiusM }; }
		// Positions en float relatives à l'origine de chaque patch : l'arrondi diffère
		// de quelques 1e-5 m ; identifiants, tailles et hauteurs doivent être égaux.
		auto Compare = [](const std::map<uint64_t, std::vector<double>>& MA, const std::map<uint64_t, std::vector<double>>& MB, double& MaxPos) -> bool
		{
			MaxPos = 0.0;
			if (MA.size() != MB.size() || MA.empty()) return false;
			for (const auto& KV : MA)
			{
				auto It = MB.find(KV.first);
				if (It == MB.end()) return false;
				MaxPos = std::max(MaxPos, std::max(std::fabs(KV.second[0] - It->second[0]), std::fabs(KV.second[1] - It->second[1])));
				if (KV.second[2] != It->second[2] || KV.second[3] != It->second[3]) return false;
			}
			return MaxPos < 1e-4;
		};
		double MaxPosR = 0.0, MaxPosC = 0.0;
		const bool bRocks = Compare(RocksA, RocksB, MaxPosR);
		Report("raccord : memes blocs zone commune", bRocks, Fmt("%.0f blocs, ecart de position max %.1e m", double(RocksA.size()), MaxPosR));
		std::map<uint64_t, std::vector<double>> CrA, CrB;
		for (const Crater& C : A.craters) { double X, Y; ToLattice(A, C.pos, X, Y); if (X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1) CrA[C.id] = { X, Y, C.radiusM, C.depthM }; }
		for (const Crater& C : B.craters) { double X, Y; ToLattice(B, C.pos, X, Y); if (X >= X0 && X <= X1 && Y >= Y0 && Y <= Y1) CrB[C.id] = { X, Y, C.radiusM, C.depthM }; }
		const bool bCr = Compare(CrA, CrB, MaxPosC);
		Report("raccord : memes crateres zone commune", bCr, Fmt("%.0f crateres, ecart de position max %.1e m", double(CrA.size()), MaxPosC));
	}

	// ---------------------------------------------------------- 4. Bord = hauteur brute exacte
	{
		PanGroundParams Raw = Params;
		Raw.noiseOctaves = 0; Raw.craterDensityK = 0.0; Raw.compensateCraterMean = false;
		Raw.rockDensityK = 0.0; Raw.ejectaBlocksAt10m = 0.0;
		const PanPatchResult R = BuildGroundPatch(Req, Sampler, Raw, Pool);
		bool bEdge = R.valid;
		double MaxInner = 0.0;
		const int N = A.n;
		for (int J = 0; J < N; ++J)
			for (int I = 0; I < N; ++I)
			{
				const size_t Idx = size_t(J) * N + I;
				const bool bBorder = (I == 0 || J == 0 || I == N - 1 || J == N - 1);
				if (bBorder) bEdge &= (A.heightsM[Idx] == R.heightsM[Idx]);
				else MaxInner = std::max(MaxInner, double(std::fabs(A.heightsM[Idx] - R.heightsM[Idx])));
			}
		Report("bord : hauteur brute exacte (fondu 32 m)", bEdge, Fmt("detail max a l'interieur %.2f m", MaxInner));

		// Statistiques du détail (patch complet - brut), hors bande de fondu.
		const int Fade = int(Params.edgeFadeM / Req.stepM);
		double Sum = 0, Sum2 = 0; long long Cnt = 0;
		for (int J = Fade; J < N - Fade; ++J)
			for (int I = Fade; I < N - Fade; ++I)
			{
				const double D = double(A.heightsM[size_t(J) * N + I]) - double(R.heightsM[size_t(J) * N + I]);
				Sum += D; Sum2 += D * D; ++Cnt;
			}
		const double Mean = Sum / Cnt, Rms = std::sqrt(Sum2 / Cnt - Mean * Mean);
		Report("detail : moyenne proche de 0", std::fabs(Mean) < 0.15, Fmt("moyenne %.3f m, ecart-type %.3f m", Mean, Rms));
		if (!OutDir.empty()) WriteHillshadePng(OutDir + "/brut_hillshade.pgm", R, 0, 0, N, 90.0, 8.0);
	}

	// ---------------------------------------------------------- 5. Loi des cratères
	{
		// Cratères dont le centre est dans le patch : N(>D) attendu = K * aire * D^-2.
		const double Half = 0.5 * Req.sizeM;
		int N1 = 0, N4 = 0, N10 = 0, N30 = 0;
		for (const Crater& C : A.craters)
		{
			if (std::fabs(C.pos.x) > Half || std::fabs(C.pos.y) > Half) continue;
			const double D = 2.0 * C.radiusM;
			N1 += D >= 1.0; N4 += D >= 4.0; N10 += D >= 10.0; N30 += D >= 30.0;
		}
		const double Area = Req.sizeM * Req.sizeM, K = Params.craterDensityK;
		const double E1 = K * Area * (1.0 - 1.0 / 3600.0), E4 = K * Area * (1.0 / 16 - 1.0 / 3600.0), E10 = K * Area * (1.0 / 100 - 1.0 / 3600.0);
		const bool bOk = std::fabs(N1 - E1) < 4.0 * std::sqrt(E1) + 0.02 * E1 && std::fabs(N10 - E10) < 4.0 * std::sqrt(E10) + 0.1 * E10 + 3;
		Report("crateres : loi cumulee D^-2", bOk, Fmt("N(>1 m) %.0f / attendu %.0f ; N(>4 m) %.0f / %.0f", N1, E1, N4, E4));
		std::printf("     N(>10 m) %d / attendu %.0f ; N(>30 m) %d ; rapport N(>1)/N(>10) = %.0f (loi : ~100)\n", N10, E10, N30, N10 ? double(N1) / N10 : 0.0);
		int Big = 0;
		for (const Rock& Rk : A.rocks) Big += Rk.radiusM >= 0.5f;
		std::printf("     blocs : %zu >= %.2f m de diametre, dont %d >= 1 m\n", A.rocks.size(), Params.rockMinDiameterM, Big);
	}

	// ---------------------------------------------------------- 5b. Densité modulée (GDD §2.5.2)
	{
		// Moitié moins de cratères et de blocs à l'ouest du site (ex. unité géologique plus jeune).
		PanGroundParams Mod = Params;
		Mod.craterDensityAt = [](double, double Lon) { return Lon < 23.473 ? 0.5 : 1.0; };
		Mod.rockDensityAt = Mod.craterDensityAt;
		const PanPatchResult M1 = BuildGroundPatch(Req, Sampler, Mod, Pool);
		const PanPatchResult M2 = BuildGroundPatch(Req, Sampler, Mod);
		int West = 0, East = 0;
		for (const Crater& C : M1.craters)
		{
			if (std::fabs(C.pos.y) > 200.0f || std::fabs(C.pos.x) > 200.0f || std::fabs(C.pos.x) < 40.0f) continue;
			(C.pos.x < 0 ? West : East)++;
		}
		const double Ratio = East ? double(West) / East : 0.0;
		Report("densite modulee (mers = moins)", M1.hash == M2.hash && Ratio > 0.4 && Ratio < 0.6,
			Fmt("rapport ouest/est %.2f (attendu 0,5), hash identique 1 et 4 threads", Ratio));
	}

	// ---------------------------------------------------------- 6. Changement d'ancre
	{
		// Patch C dont le centre tombe dans l'ancre voisine : les réseaux diffèrent,
		// on mesure l'écart des deux surfaces sur la zone commune (hors fondus).
		double S0, T0, S1, T1;
		CubeSphere::CellBounds(A.frame.anchorCellId, S0, T0, S1, T1);
		const int Face = int(A.frame.anchorCellId >> 61);
		const CubeSphere::FaceCoord FC = CubeSphere::DirToFace(A.frame.origin);
		// Point juste de l'autre côté du bord s = S1, à la hauteur du patch A.
		double PA[3], PB[3];
		CubeSphere::FaceToDir(Face, S1 - 1e-6, FC.T, PA);
		CubeSphere::FaceToDir(Face, S1 + 1e-6, FC.T, PB);
		double LatA, LonA, LatB, LonB;
		DetMath::UnitToLatLon(PA, LatA, LonA);
		DetMath::UnitToLatLon(PB, LatB, LonB);
		Synth.BuildWindow(0.5 * (LatA + LatB), 0.5 * (LonA + LonB), 0.05);
		PanPatchRequest RA = Req, RB = Req;
		RA.latDeg = LatA; RA.lonDeg = LonA; RB.latDeg = LatB; RB.lonDeg = LonB;
		const PanPatchResult PAr = BuildGroundPatch(RA, Sampler, Params, Pool);
		const PanPatchResult PBr = BuildGroundPatch(RB, Sampler, Params, Pool);
		double MaxD = 0, Sum2 = 0; long long Cnt = 0;
		const int N = PAr.n;
		const int Margin = int(Params.edgeFadeM / Req.stepM) + 2;
		for (int J = Margin; J < N - Margin; J += 1)
			for (int I = Margin; I < N - Margin; I += 1)
			{
				// Sommet de A en lune-fixe, exprimé dans le repère de B.
				const double DX = (I - N / 2) * Req.stepM, DY = (J - N / 2) * Req.stepM;
				const double H = PAr.heightsM[size_t(J) * N + I];
				double W[3];
				for (int K = 0; K < 3; ++K) W[K] = PAr.frame.origin[K] + DX * PAr.frame.east[K] + DY * PAr.frame.north[K] + H * PAr.frame.up[K];
				double Rel[3];
				for (int K = 0; K < 3; ++K) Rel[K] = W[K] - PBr.frame.origin[K];
				const double BX = Rel[0] * PBr.frame.east[0] + Rel[1] * PBr.frame.east[1] + Rel[2] * PBr.frame.east[2];
				const double BY = Rel[0] * PBr.frame.north[0] + Rel[1] * PBr.frame.north[1] + Rel[2] * PBr.frame.north[2];
				const double BZ = Rel[0] * PBr.frame.up[0] + Rel[1] * PBr.frame.up[1] + Rel[2] * PBr.frame.up[2];
				const double M = double(N / 2 - Margin) * Req.stepM;
				if (std::fabs(BX) > M || std::fabs(BY) > M) continue;
				double HB;
				if (!PatchHeightAt(PBr, BX, BY, HB)) continue;
				const double D = std::fabs(BZ - HB);
				MaxD = std::max(MaxD, D); Sum2 += D * D; ++Cnt;
			}
		const double Rms = Cnt ? std::sqrt(Sum2 / Cnt) : 0.0;
		Report("ancres voisines : ecart de surface", PAr.frame.anchorCellId != PBr.frame.anchorCellId && Cnt > 0 && Rms < 0.02,
			Fmt("%.0f points, ecart RMS %.1f mm, max %.1f mm", double(Cnt), Rms * 1000.0, MaxD * 1000.0));
	}

	// ---------------------------------------------------------- 7. Points difficiles
	if (!bQuick)
	{
		struct Spot { const char* Name; double Lat, Lon; };
		const Spot Spots[] = {
			{ "pole nord (89.99, 0)", 89.99, 0.0 },
			{ "pole sud (-89.995, 137)", -89.995, 137.0 },
			{ "arete de face (0, 45)", 0.0, 45.0 },
			{ "coin de cube (35.264, 45)", 35.26439, 45.0 },
			{ "antimeridien (10, 180)", 10.0, 180.0 },
		};
		for (const Spot& Sp : Spots)
		{
			PanPatchRequest R = Req; R.latDeg = Sp.Lat; R.lonDeg = Sp.Lon;
			const PanPatchResult P1 = BuildGroundPatch(R, Sampler, Params, Pool);
			const PanPatchResult P2 = BuildGroundPatch(R, Sampler, Params);
			bool bFinite = P1.valid;
			for (float V : P1.heightsM) bFinite &= std::isfinite(V) && std::fabs(V) < 20000.0f;
			Report(Sp.Name, bFinite && P1.hash == P2.hash,
				Fmt("%.0f ms (multi), %.0f crateres, %.0f blocs", P1.stats.totalMs, double(P1.craters.size()), double(P1.rocks.size())));
			std::printf("HASH spot_%.3f_%.3f=%016llx\n", Sp.Lat, Sp.Lon, (unsigned long long)P1.hash);
		}
	}

	if (!OutDir.empty())
	{
		WriteHillshadePng(OutDir + "/patch_hillshade_soleil8deg.pgm", A, 0, 0, A.n, 90.0, 8.0);
		WriteHillshadePng(OutDir + "/patch_zoom128m_soleil8deg.pgm", A, A.n / 2 - 128, A.n / 2 - 128, 256, 90.0, 8.0);
		WriteHillshadePng(OutDir + "/patch_hillshade_soleil30deg.pgm", A, 0, 0, A.n, 120.0, 30.0);
	}

	std::printf("\nHASH apollo11_seed42=%016llx\n", (unsigned long long)A.hash);
	std::printf("\n%s (%d echec(s))\n", GFailures ? "ECHEC" : "TOUT OK", GFailures);
	return GFailures ? 1 : 0;
}

PAN_FP_STRICT_END
