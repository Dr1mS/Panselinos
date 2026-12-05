// Pansélinos - GroundPatch (lot B)
//
// Étapes de BuildGroundPatch :
//  1. Ancre : cellule cube-sphère (niveau anchorLevel) qui contient le point demandé.
//     Son plan tangent porte un réseau de sommets commun à tous les patchs de
//     l'ancre ; le centre du patch est calé sur ce réseau.
//  2. Grille grossière (pas rawStepM) : hauteur brute lue à l'intersection exacte
//     de la colonne verticale du plan avec la surface, plus le bruit fractal 3D
//     évalué en coordonnées lune-fixes (continu d'une ancre à l'autre).
//  3. Interpolation Catmull-Rom séparable vers le pas fin.
//  4. Cratères : semés par cellule cube-sphère (niveau featureLevel), triés par
//     identifiant global, ajoutés au champ de détail dans cet ordre.
//  5. Fondu de bord vers la hauteur brute, normales, blocs, hash.
//
// Tout calcul passe par des opérations IEEE exactes (+ - * / sqrt floor) et
// PanDetMath, dans un ordre qui ne dépend ni du patch ni du découpage en tâches.
#include "GroundPatch/PanGroundPatch.h"
#include "GroundPatch/PanCubeSphere.h"
#include "GroundPatch/PanDetMath.h"
#include "PanFloatModel.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>

PAN_FP_STRICT_BEGIN

namespace PanGround
{
namespace PatchImpl
{
	using DetMath::Floor;
	using DetMath::Sqrt;

	struct Vec3d
	{
		double X, Y, Z;
	};

	inline Vec3d Add(const Vec3d& A, const Vec3d& B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
	inline Vec3d Scale(const Vec3d& A, double S) { return { A.X * S, A.Y * S, A.Z * S }; }
	inline double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	inline Vec3d Cross(const Vec3d& A, const Vec3d& B)
	{
		return { A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X };
	}
	inline Vec3d Normalize(const Vec3d& A)
	{
		const double Inv = 1.0 / Sqrt(Dot(A, A));
		return { A.X * Inv, A.Y * Inv, A.Z * Inv };
	}

	inline double SmoothStep01(double T)
	{
		if (T <= 0.0) return 0.0;
		if (T >= 1.0) return 1.0;
		return T * T * (3.0 - 2.0 * T);
	}

	// ---------------------------------------------------------------- Hash
	struct Fnv64
	{
		uint64_t H = 0xCBF29CE484222325ull;
		void Word(uint32_t W) { H ^= W; H *= 0x100000001B3ull; }
		void U64(uint64_t V) { Word(uint32_t(V)); Word(uint32_t(V >> 32)); }
		void F32(float F) { uint32_t W; std::memcpy(&W, &F, 4); Word(W); }
		void F64(double D) { uint64_t W; std::memcpy(&W, &D, 8); U64(W); }
	};

	// ---------------------------------------------------------------- Bruit
	inline double LatticeValue(uint64_t Seed, int64_t IX, int64_t IY, int64_t IZ)
	{
		const uint64_t H = PanMix64(Seed ^ (uint64_t(IX) * 0x9E3779B97F4A7C15ull)
			^ (uint64_t(IY) * 0xC2B2AE3D27D4EB4Full) ^ (uint64_t(IZ) * 0x165667B19E3779F9ull));
		return double(H >> 11) * (2.0 / 9007199254740992.0) - 1.0;
	}

	inline double Quintic(double T) { return T * T * T * (T * (T * 6.0 - 15.0) + 10.0); }

	/** Bruit de valeur 3D, une octave, P en unités de longueur d'onde. */
	double ValueNoise3(uint64_t Seed, double PX, double PY, double PZ)
	{
		const double FX = Floor(PX), FY = Floor(PY), FZ = Floor(PZ);
		const int64_t IX = int64_t(FX), IY = int64_t(FY), IZ = int64_t(FZ);
		const double TX = Quintic(PX - FX), TY = Quintic(PY - FY), TZ = Quintic(PZ - FZ);
		const double V000 = LatticeValue(Seed, IX, IY, IZ);
		const double V100 = LatticeValue(Seed, IX + 1, IY, IZ);
		const double V010 = LatticeValue(Seed, IX, IY + 1, IZ);
		const double V110 = LatticeValue(Seed, IX + 1, IY + 1, IZ);
		const double V001 = LatticeValue(Seed, IX, IY, IZ + 1);
		const double V101 = LatticeValue(Seed, IX + 1, IY, IZ + 1);
		const double V011 = LatticeValue(Seed, IX, IY + 1, IZ + 1);
		const double V111 = LatticeValue(Seed, IX + 1, IY + 1, IZ + 1);
		const double A00 = V000 + (V100 - V000) * TX;
		const double A10 = V010 + (V110 - V010) * TX;
		const double A01 = V001 + (V101 - V001) * TX;
		const double A11 = V011 + (V111 - V011) * TX;
		const double B0 = A00 + (A10 - A00) * TY;
		const double B1 = A01 + (A11 - A01) * TY;
		return B0 + (B1 - B0) * TZ;
	}

	// ---------------------------------------------------------------- Cratères
	struct CraterShape
	{
		double Depth;
		double Rim;
		double Blend; // 0 = profil frais, 1 = profil usé
	};

	CraterShape MakeShape(double DiameterM, double Degradation, const PanGroundParams& P)
	{
		const double Keep = 1.0 - Degradation;
		CraterShape S;
		S.Depth = DiameterM * (P.oldDepthRatio + (P.freshDepthRatio - P.oldDepthRatio) * Keep * Sqrt(Keep));
		S.Rim = DiameterM * P.freshRimRatio * Keep * Keep;
		S.Blend = Degradation;
		return S;
	}

	/** Profil d'un cratère. R = distance au centre / rayon. Nul pour R >= 2.
	 *  Frais : cuvette parabolique, rempart vif, éjectas en R^-3.
	 *  Usé : cuvette en smoothstep jusqu'à 1,5 R et rempart arrondi.
	 *  PROPOSITION : formes à étalonner sur le MNT NAC Apollo 11. */
	inline double CraterProfile(double R, const CraterShape& S)
	{
		double Fresh = 0.0;
		if (R < 1.0)
		{
			Fresh = -S.Depth + (S.Depth + S.Rim) * R * R;
		}
		else if (R < 2.0)
		{
			Fresh = S.Rim * (1.0 / (R * R * R) - 0.125) * (1.0 / 0.875);
		}
		double Old = 0.0;
		const double U = R * (1.0 / 1.5);
		if (U < 1.0)
		{
			Old = -S.Depth * (1.0 - U * U * (3.0 - 2.0 * U));
		}
		const double V = (R - 1.05) * (1.0 / 0.55);
		if (V > -1.0 && V < 1.0)
		{
			const double Q = 1.0 - V * V;
			Old += S.Rim * Q * Q;
		}
		return Fresh + (Old - Fresh) * S.Blend;
	}

	/** Moyenne attendue (m) du relief ajouté par la population de cratères.
	 *  Calcul déterministe par quadrature, soustrait pour ne pas déplacer la
	 *  basse fréquence de la donnée réelle (GDD §2.5.1). */
	double CraterMeanDrift(const PanGroundParams& P)
	{
		// Volume moyen d'un cratère de diamètre 1 m (rayon 0,5 m), dégradation uniforme.
		const int NA = 64;
		const int NR = 512;
		double SumA = 0.0;
		for (int IA = 0; IA < NA; ++IA)
		{
			const double A = (double(IA) + 0.5) / double(NA);
			const CraterShape S = MakeShape(1.0, A, P);
			double SumR = 0.0;
			for (int IR = 0; IR < NR; ++IR)
			{
				const double R = 2.0 * (double(IR) + 0.5) / double(NR);
				SumR += CraterProfile(R, S) * R;
			}
			// Intégrale de z sur le disque de rayon 2*0,5 m : 2*pi * 0,5^2 * somme(z r dr).
			SumA += SumR * (2.0 / double(NR)) * DetMath::kTwoPi * 0.25;
		}
		const double MeanVolumeUnitD = SumA / double(NA); // V(D) = D^3 * MeanVolumeUnitD
		// Somme attendue de D^3 par m² pour N(>D) = K D^-2 tronquée : 2 K (Dmax - Dmin).
		return MeanVolumeUnitD * 2.0 * P.craterDensityK * P.craterDensityScale * (P.craterMaxDiameterM - P.craterMinDiameterM);
	}

	struct CraterCand
	{
		Vec3d Dir;
		double DiameterM;
		double Degradation;
		uint64_t Id;
		// rempli après lecture exacte
		double X, Y, ZRaw;
	};

	struct RockCand
	{
		Vec3d Dir;
		double RadiusM;
		uint64_t Seed;
	};

	constexpr uint64_t kSaltCrater = 0x435241544552ull;   // "CRATER"
	constexpr uint64_t kSaltRock = 0x424F554C444552ull;   // "BOULDER"
	constexpr uint64_t kSaltEjecta = 0x454A45435441ull;   // "EJECTA"
	constexpr uint64_t kSaltNoise = 0x4E4F495345ull;      // "NOISE"

	double NowMs()
	{
		using namespace std::chrono;
		return double(duration_cast<microseconds>(steady_clock::now().time_since_epoch()).count()) * 1e-3;
	}

	/** Catmull-Rom : poids des 4 échantillons pour t dans [0, 1). t = 0 => (0, 1, 0, 0) exactement. */
	void CatmullRomWeights(double T, double W[4])
	{
		const double T2 = T * T;
		const double T3 = T2 * T;
		W[0] = 0.5 * (-T3 + 2.0 * T2 - T);
		W[1] = 0.5 * (3.0 * T3 - 5.0 * T2 + 2.0);
		W[2] = 0.5 * (-3.0 * T3 + 4.0 * T2 + T);
		W[3] = 0.5 * (T3 - T2);
	}
}

using namespace PatchImpl;

PanPatchResult BuildGroundPatch(const PanPatchRequest& Request, const PanHeightSampler& Sampler,
	const PanGroundParams& P, const PanParallelFor& ParallelFor)
{
	PanPatchResult Out;
	const double T0 = NowMs();

	// ------------------------------------------------------------ Validation
	if (!Sampler) { Out.error = "Echantillonneur de hauteur absent"; return Out; }
	if (!(Request.stepM > 0.0) || !(Request.sizeM > 0.0)) { Out.error = "sizeM et stepM doivent etre > 0"; return Out; }
	const double Step = Request.stepM;
	const int64_t Cells = int64_t(Floor(Request.sizeM / Step + 0.5));
	const int64_t Ratio = int64_t(Floor(P.rawStepM / Step + 0.5));
	if (Ratio < 1 || Cells < 2 * Ratio) { Out.error = "rawStepM doit etre un multiple de stepM, et sizeM >= 2*rawStepM"; return Out; }
	{
		const double ErrSize = double(Cells) * Step - Request.sizeM;
		const double ErrRaw = double(Ratio) * Step - P.rawStepM;
		if (ErrSize * ErrSize > 1e-12 * Request.sizeM * Request.sizeM || ErrRaw * ErrRaw > 1e-12 * P.rawStepM * P.rawStepM)
		{
			Out.error = "sizeM et rawStepM doivent etre des multiples entiers de stepM"; return Out;
		}
	}
	if ((Cells / 2) % Ratio != 0 || Cells % 2 != 0) { Out.error = "sizeM/stepM/2 doit etre un multiple de rawStepM/stepM"; return Out; }
	if (Cells > 8192) { Out.error = "Patch trop grand (max 8192 mailles par cote)"; return Out; }
	if (P.anchorLevel < 1 || P.anchorLevel > CubeSphere::kMaxLevel || P.featureLevel < 1 || P.featureLevel > CubeSphere::kMaxLevel)
	{
		Out.error = "Niveaux cube-sphere invalides"; return Out;
	}

	const int N = int(Cells + 1);
	const int64_t Half = Cells / 2;
	const double Rm = P.moonRadiusM;

	auto Run = [&](int NumTasks, const std::function<void(int)>& Task)
	{
		if (ParallelFor && NumTasks > 1) ParallelFor(NumTasks, Task);
		else for (int TaskIndex = 0; TaskIndex < NumTasks; ++TaskIndex) Task(TaskIndex);
	};

	std::atomic<int> SamplerCalls(0);
	auto RawHeight = [&](const Vec3d& Dir) -> double
	{
		const double V[3] = { Dir.X, Dir.Y, Dir.Z };
		double Lat, Lon;
		DetMath::UnitToLatLon(V, Lat, Lon);
		SamplerCalls.fetch_add(1, std::memory_order_relaxed);
		return Sampler(Lat, Lon);
	};

	auto DensityAt = [](const PanDensitySampler& Fn, const Vec3d& Dir) -> double
	{
		if (!Fn) return 1.0;
		const double V[3] = { Dir.X, Dir.Y, Dir.Z };
		double Lat, Lon;
		DetMath::UnitToLatLon(V, Lat, Lon);
		const double M = Fn(Lat, Lon);
		return M > 0.0 ? M : 0.0;
	};
	auto CellDensity = [&](const PanDensitySampler& Fn, uint64_t CellId) -> double
	{
		if (!Fn) return 1.0;
		double C[3];
		CubeSphere::CellCenterDir(CellId, C);
		return DensityAt(Fn, { C[0], C[1], C[2] });
	};
	// Relief moyen ajouté par les cratères, retiré au niveau de la grille grossière
	// (et modulé comme la densité) pour ne pas déplacer la basse fréquence réelle.
	const double BaseDrift = P.compensateCraterMean ? CraterMeanDrift(P) : 0.0;

	// ------------------------------------------------------------ 1. Ancre
	double CenterArr[3];
	DetMath::LatLonToUnit(Request.latDeg, Request.lonDeg, CenterArr);
	const uint64_t AnchorId = CubeSphere::CellIdAt(CenterArr, P.anchorLevel);
	double AnchorArr[3];
	CubeSphere::CellCenterDir(AnchorId, AnchorArr);
	const Vec3d Up = { AnchorArr[0], AnchorArr[1], AnchorArr[2] };
	Vec3d East = { -Up.Y, Up.X, 0.0 }; // Z x Up
	if (Dot(East, East) < 1e-20) East = { 0.0, 1.0, 0.0 };
	East = Normalize(East);
	const Vec3d North = Cross(Up, East);

	const double RefHeight = Floor(RawHeight(Up) + 0.5);
	const double Rref = Rm + RefHeight;

	const Vec3d CenterDir = { CenterArr[0], CenterArr[1], CenterArr[2] };
	const double CU = Dot(CenterDir, Up);
	if (!(CU > 0.5)) { Out.error = "Point hors de son ancre (erreur interne)"; return Out; }
	const double CoarseStep = double(Ratio) * Step;
	const int64_t KC = int64_t(Floor(Rref * Dot(CenterDir, East) / CU / CoarseStep + 0.5));
	const int64_t LC = int64_t(Floor(Rref * Dot(CenterDir, North) / CU / CoarseStep + 0.5));
	const int64_t IC = KC * Ratio, JC = LC * Ratio;
	const int64_t I0 = IC - Half, J0 = JC - Half;
	const int64_t I1 = IC + Half, J1 = JC + Half;
	const double XO = double(IC) * Step, YO = double(JC) * Step;

	Out.n = N;
	Out.frame.anchorCellId = AnchorId;
	Out.frame.anchorRefHeightM = RefHeight;
	Out.frame.latticeI0 = I0;
	Out.frame.latticeJ0 = J0;
	Out.frame.stepM = Step;
	{
		const Vec3d O = Add(Add(Scale(Up, Rref), Scale(East, XO)), Scale(North, YO));
		const double OA[3] = { O.X, O.Y, O.Z };
		const double EA[3] = { East.X, East.Y, East.Z };
		const double NA[3] = { North.X, North.Y, North.Z };
		const double UA[3] = { Up.X, Up.Y, Up.Z };
		std::memcpy(Out.frame.origin, OA, sizeof(OA));
		std::memcpy(Out.frame.east, EA, sizeof(EA));
		std::memcpy(Out.frame.north, NA, sizeof(NA));
		std::memcpy(Out.frame.up, UA, sizeof(UA));
	}

	// Plan -> direction lune-fixe d'un point (X, Y, Rref + Z) du repère d'ancre.
	auto LocalToWorld = [&](double X, double Y, double ZFromCenter) -> Vec3d
	{
		return Add(Add(Scale(East, X), Scale(North, Y)), Scale(Up, ZFromCenter));
	};

	// Position exacte sur le plan d'un point de surface dans la direction Dir.
	auto ExactPlanePos = [&](const Vec3d& Dir, double& OutX, double& OutY, double& OutZ)
	{
		const double H = RawHeight(Dir);
		const Vec3d Q = Scale(Dir, Rm + H);
		OutX = Dot(Q, East);
		OutY = Dot(Q, North);
		OutZ = Dot(Q, Up) - Rref;
	};

	// ------------------------------------------------------------ 2. Grille grossière
	const double TCoarse0 = NowMs();
	const int64_t K0 = I0 / Ratio - 1, L0 = J0 / Ratio - 1;
	const int NC = int(Cells / Ratio + 4);
	std::vector<double> CoarseRaw(size_t(NC) * size_t(NC));
	std::vector<double> CoarseNoise(size_t(NC) * size_t(NC));

	std::vector<uint64_t> OctaveSeeds(size_t(P.noiseOctaves > 0 ? P.noiseOctaves : 0));
	std::vector<double> OctaveInvLambda(OctaveSeeds.size()), OctaveAmp(OctaveSeeds.size());
	{
		double Lambda = P.noiseBaseWavelengthM, Amp = P.noiseAmplitudeM;
		for (size_t O = 0; O < OctaveSeeds.size(); ++O)
		{
			OctaveSeeds[O] = PanMix64(Request.seed ^ PanMix64(kSaltNoise + O));
			OctaveInvLambda[O] = 1.0 / Lambda;
			OctaveAmp[O] = Amp;
			Lambda *= 0.5;
			Amp *= P.noiseGain;
		}
	}

	{
		const int Tasks = ParallelFor ? NC : 1;
		Run(Tasks, [&](int Task)
		{
			const int LBegin = ParallelFor ? Task : 0;
			const int LEnd = ParallelFor ? Task + 1 : NC;
			for (int LIdx = LBegin; LIdx < LEnd; ++LIdx)
			{
				const double Y = double((L0 + LIdx) * Ratio) * Step;
				for (int KIdx = 0; KIdx < NC; ++KIdx)
				{
					const double X = double((K0 + KIdx) * Ratio) * Step;
					const double Rho2 = X * X + Y * Y;
					// Colonne verticale du plan (parallèle à Up) : on cherche Z tel que
					// |(X, Y, Rref + Z)| = Rm + H(direction de ce point).
					Vec3d Dir = Normalize(LocalToWorld(X, Y, Rref));
					double H = RawHeight(Dir);
					for (int It = 0; It < P.columnIterations; ++It)
					{
						const double R = Rm + H;
						const double Z = Sqrt(R * R - Rho2) - Rref;
						Dir = Scale(LocalToWorld(X, Y, Rref + Z), 1.0 / R);
						H = RawHeight(Dir);
					}
					const double R = Rm + H;
					const double Z = Sqrt(R * R - Rho2) - Rref;
					Dir = Scale(LocalToWorld(X, Y, Rref + Z), 1.0 / R);
					const size_t Idx = size_t(LIdx) * size_t(NC) + size_t(KIdx);
					CoarseRaw[Idx] = Z;

					// Bruit 3D sur la sphère de référence : continu entre ancres.
					const double PX = Dir.X * Rm, PY = Dir.Y * Rm, PZ = Dir.Z * Rm;
					double Noise = 0.0;
					for (size_t O = 0; O < OctaveSeeds.size(); ++O)
					{
						const double IL = OctaveInvLambda[O];
						Noise += OctaveAmp[O] * ValueNoise3(OctaveSeeds[O], PX * IL, PY * IL, PZ * IL);
					}
					CoarseNoise[Idx] = Noise - BaseDrift * (P.craterDensityAt ? DensityAt(P.craterDensityAt, Dir) : 1.0);
				}
			}
		});
	}
	Out.stats.coarseMs = NowMs() - TCoarse0;

	// ------------------------------------------------------------ 3. Interpolation
	const double TInterp0 = NowMs();
	const size_t NN = size_t(N) * size_t(N);
	std::vector<double> FineRaw(NN), FineDetail(NN);
	{
		std::vector<double> Weights(size_t(Ratio) * 4);
		for (int64_t F = 0; F < Ratio; ++F) CatmullRomWeights(double(F) / double(Ratio), &Weights[size_t(F) * 4]);

		std::vector<double> TmpRaw(size_t(NC) * size_t(N)), TmpNoise(size_t(NC) * size_t(N));
		const int Tasks = ParallelFor ? 32 : 1;
		// Passe horizontale : lignes grossières -> colonnes fines.
		Run(Tasks, [&](int Task)
		{
			const int RowsPer = (NC + Tasks - 1) / Tasks;
			const int LBegin = Task * RowsPer;
			const int LEnd = std::min(NC, LBegin + RowsPer);
			for (int LIdx = LBegin; LIdx < LEnd; ++LIdx)
			{
				const double* SrcR = &CoarseRaw[size_t(LIdx) * size_t(NC)];
				const double* SrcN = &CoarseNoise[size_t(LIdx) * size_t(NC)];
				double* DstR = &TmpRaw[size_t(LIdx) * size_t(N)];
				double* DstN = &TmpNoise[size_t(LIdx) * size_t(N)];
				for (int I = 0; I < N; ++I)
				{
					const int K = I / int(Ratio);
					const double* W = &Weights[size_t(I % int(Ratio)) * 4];
					DstR[I] = W[0] * SrcR[K] + W[1] * SrcR[K + 1] + W[2] * SrcR[K + 2] + W[3] * SrcR[K + 3];
					DstN[I] = W[0] * SrcN[K] + W[1] * SrcN[K + 1] + W[2] * SrcN[K + 2] + W[3] * SrcN[K + 3];
				}
			}
		});
		// Passe verticale.
		Run(Tasks, [&](int Task)
		{
			const int RowsPer = (N + Tasks - 1) / Tasks;
			const int JBegin = Task * RowsPer;
			const int JEnd = std::min(N, JBegin + RowsPer);
			for (int J = JBegin; J < JEnd; ++J)
			{
				const int L = J / int(Ratio);
				const double* W = &Weights[size_t(J % int(Ratio)) * 4];
				const double* R0 = &TmpRaw[size_t(L) * size_t(N)];
				const double* R1 = R0 + N;
				const double* R2 = R1 + N;
				const double* R3 = R2 + N;
				const double* N0 = &TmpNoise[size_t(L) * size_t(N)];
				const double* N1 = N0 + N;
				const double* N2 = N1 + N;
				const double* N3 = N2 + N;
				double* DR = &FineRaw[size_t(J) * size_t(N)];
				double* DN = &FineDetail[size_t(J) * size_t(N)];
				for (int I = 0; I < N; ++I)
				{
					DR[I] = W[0] * R0[I] + W[1] * R1[I] + W[2] * R2[I] + W[3] * R3[I];
					DN[I] = W[0] * N0[I] + W[1] * N1[I] + W[2] * N2[I] + W[3] * N3[I];
				}
			}
		});
	}
	Out.stats.interpMs = NowMs() - TInterp0;

	// ------------------------------------------------------------ 4. Cratères
	const double TCrater0 = NowMs();
	const double PatchX0 = double(I0) * Step, PatchX1 = double(I1) * Step;
	const double PatchY0 = double(J0) * Step, PatchY1 = double(J1) * Step;
	const double MaxCraterR = 0.5 * P.craterMaxDiameterM;
	const double RockReach = P.ejectaMaxRangeRadii * MaxCraterR;
	const double Influence = std::max(2.0 * MaxCraterR, RockReach);
	const double NominalCell = Rm * DetMath::kPi / double(int64_t(2) << P.featureLevel);
	const double Slack = 10.0; // écart max entre position approchée et exacte (m), large

	// Cellules de semis qui peuvent toucher le patch : échantillonnage dense
	// d'une zone élargie (marge d'influence + une cellule et demie).
	std::vector<uint64_t> FeatureCells;
	{
		const double Margin = Influence + Slack + 1.5 * NominalCell;
		const double Spacing = 0.25 * NominalCell;
		const int Count = int(Floor((PatchX1 - PatchX0 + 2.0 * Margin) / Spacing)) + 2;
		FeatureCells.reserve(size_t(Count) * size_t(Count) / 16 + 16);
		for (int B = 0; B < Count; ++B)
		{
			const double Y = PatchY0 - Margin + double(B) * Spacing;
			for (int A = 0; A < Count; ++A)
			{
				const double X = PatchX0 - Margin + double(A) * Spacing;
				const Vec3d W = LocalToWorld(X, Y, Rref);
				const double V[3] = { W.X, W.Y, W.Z };
				FeatureCells.push_back(CubeSphere::CellIdAt(V, P.featureLevel));
			}
		}
		std::sort(FeatureCells.begin(), FeatureCells.end());
		FeatureCells.erase(std::unique(FeatureCells.begin(), FeatureCells.end()), FeatureCells.end());
	}
	Out.stats.featureCells = int(FeatureCells.size());

	// Approximation de position sur le plan (sans lecture de hauteur).
	auto ApproxPlane = [&](const Vec3d& Dir, double& OutX, double& OutY) -> bool
	{
		const double DU = Dot(Dir, Up);
		if (!(DU > 0.5)) return false;
		OutX = Rref * Dot(Dir, East) / DU;
		OutY = Rref * Dot(Dir, North) / DU;
		return true;
	};
	auto BoxTouchesPatch = [&](double X, double Y, double Reach) -> bool
	{
		return X + Reach >= PatchX0 && X - Reach <= PatchX1 && Y + Reach >= PatchY0 && Y - Reach <= PatchY1;
	};

	std::vector<CraterCand> Craters;      // touchent le relief du patch (ordre global)
	std::vector<CraterCand> BlockyCraters; // frais et assez grands pour semer des blocs
	{
		const double DMin = P.craterMinDiameterM, DMax = P.craterMaxDiameterM;
		const double Trunc = 1.0 - (DMin / DMax) * (DMin / DMax);
		int Candidates = 0;
		for (uint64_t CellId : FeatureCells)
		{
			PanRng Rng(PanMix64(Request.seed ^ PanMix64(CellId ^ kSaltCrater)));
			const double Area = CubeSphere::CellAreaM2(CellId, Rm);
			const double Lambda = P.craterDensityK * P.craterDensityScale * CellDensity(P.craterDensityAt, CellId) * Area * (1.0 / (DMin * DMin) - 1.0 / (DMax * DMax));
			const int64_t Count = int64_t(Floor(Lambda + Rng.Uniform01()));
			double S0, T0c, S1, T1c;
			CubeSphere::CellBounds(CellId, S0, T0c, S1, T1c);
			const int Face = int((CellId >> 61) & 7);
			for (int64_t K = 0; K < Count; ++K)
			{
				const double S = S0 + (S1 - S0) * Rng.Uniform01();
				const double T = T0c + (T1c - T0c) * Rng.Uniform01();
				const double D = DMin / Sqrt(1.0 - Rng.Uniform01() * Trunc);
				const double Deg = Rng.Uniform01();
				const uint64_t Id = PanMix64(CellId ^ PanMix64(uint64_t(K) + kSaltCrater));
				const double R = 0.5 * D;
				const bool bBlocky = D >= P.blockyCraterMinDiameterM && Deg <= P.blockyCraterMaxDegradation;
				const double Reach = bBlocky ? std::max(2.0 * R, P.ejectaMaxRangeRadii * R) : 2.0 * R;
				// Le centre n'est calculé que pour les cratères assez proches.
				double Dir3[3];
				CubeSphere::FaceToDir(Face, S, T, Dir3);
				const Vec3d Dir = { Dir3[0], Dir3[1], Dir3[2] };
				double AX, AY;
				if (!ApproxPlane(Dir, AX, AY) || !BoxTouchesPatch(AX, AY, Reach + Slack)) continue;
				++Candidates;
				CraterCand C;
				C.Dir = Dir;
				C.DiameterM = D;
				C.Degradation = Deg;
				C.Id = Id;
				ExactPlanePos(Dir, C.X, C.Y, C.ZRaw);
				if (BoxTouchesPatch(C.X, C.Y, 2.0 * R)) Craters.push_back(C);
				if (bBlocky && BoxTouchesPatch(C.X, C.Y, Reach)) BlockyCraters.push_back(C);
			}
		}
		Out.stats.craterCandidates = Candidates;
	}

	// Ajout au champ de détail, bande de lignes par tâche ; chaque sommet reçoit
	// les cratères dans l'ordre global, quel que soit le découpage.
	{
		const int Tasks = ParallelFor ? 64 : 1;
		Run(Tasks, [&](int Task)
		{
			const int RowsPer = (N + Tasks - 1) / Tasks;
			const int64_t BandJ0 = J0 + int64_t(Task) * RowsPer;
			const int64_t BandJ1 = std::min(J1, BandJ0 + RowsPer - 1);
			if (BandJ0 > BandJ1) return;
			for (const CraterCand& C : Craters)
			{
				const double R = 0.5 * C.DiameterM;
				const double Reach = 2.0 * R;
				const double Reach2 = Reach * Reach;
				const double InvR = 1.0 / R;
				const CraterShape Shape = MakeShape(C.DiameterM, C.Degradation, P);
				int64_t IA = int64_t(Floor((C.X - Reach) / Step)), IB = int64_t(Floor((C.X + Reach) / Step)) + 1;
				int64_t JA = int64_t(Floor((C.Y - Reach) / Step)), JB = int64_t(Floor((C.Y + Reach) / Step)) + 1;
				IA = std::max(IA, I0); IB = std::min(IB, I1);
				JA = std::max(JA, BandJ0); JB = std::min(JB, BandJ1);
				for (int64_t J = JA; J <= JB; ++J)
				{
					const double DY = double(J) * Step - C.Y;
					const double DY2 = DY * DY;
					if (DY2 >= Reach2) continue;
					double* Row = &FineDetail[size_t(J - J0) * size_t(N)];
					for (int64_t I = IA; I <= IB; ++I)
					{
						const double DX = double(I) * Step - C.X;
						const double D2 = DX * DX + DY2;
						if (D2 >= Reach2) continue;
						Row[I - I0] += CraterProfile(Sqrt(D2) * InvR, Shape);
					}
				}
			}
		});
	}
	Out.stats.cratersMs = NowMs() - TCrater0;

	// ------------------------------------------------------------ 5. Fondu, hauteurs, normales
	const double TFinal0 = NowMs();
	Out.stats.craterMeanCompensationM = BaseDrift;
	Out.heightsM.resize(NN);
	Out.normals.resize(NN * 3);
	{
		const int Tasks = ParallelFor ? 32 : 1;
		const double InvFade = P.edgeFadeM > 0.0 ? 1.0 / P.edgeFadeM : 0.0;
		Run(Tasks, [&](int Task)
		{
			const int RowsPer = (N + Tasks - 1) / Tasks;
			const int JBegin = Task * RowsPer;
			const int JEnd = std::min(N, JBegin + RowsPer);
			for (int J = JBegin; J < JEnd; ++J)
			{
				const int DJ = std::min(J, N - 1 - J);
				for (int I = 0; I < N; ++I)
				{
					const int DI = std::min(I, N - 1 - I);
					const double Edge = double(std::min(DI, DJ)) * Step;
					const double W = P.edgeFadeM > 0.0 ? SmoothStep01(Edge * InvFade) : 1.0;
					const size_t Idx = size_t(J) * size_t(N) + size_t(I);
					Out.heightsM[Idx] = float(FineRaw[Idx] + W * FineDetail[Idx]);
				}
			}
		});
		Run(Tasks, [&](int Task)
		{
			const int RowsPer = (N + Tasks - 1) / Tasks;
			const int JBegin = Task * RowsPer;
			const int JEnd = std::min(N, JBegin + RowsPer);
			const float* H = Out.heightsM.data();
			for (int J = JBegin; J < JEnd; ++J)
			{
				const int JA = J > 0 ? J - 1 : J, JB = J < N - 1 ? J + 1 : J;
				for (int I = 0; I < N; ++I)
				{
					const int IA = I > 0 ? I - 1 : I, IB = I < N - 1 ? I + 1 : I;
					const double DZDX = (double(H[size_t(J) * N + IB]) - double(H[size_t(J) * N + IA])) / (double(IB - IA) * Step);
					const double DZDY = (double(H[size_t(JB) * N + I]) - double(H[size_t(JA) * N + I])) / (double(JB - JA) * Step);
					const double InvLen = 1.0 / Sqrt(DZDX * DZDX + DZDY * DZDY + 1.0);
					float* Nrm = &Out.normals[(size_t(J) * size_t(N) + size_t(I)) * 3];
					Nrm[0] = float(-DZDX * InvLen);
					Nrm[1] = float(-DZDY * InvLen);
					Nrm[2] = float(InvLen);
				}
			}
		});
	}
	Out.stats.finalizeMs = NowMs() - TFinal0;

	// ------------------------------------------------------------ Cratères en sortie
	Out.craters.reserve(Craters.size());
	for (const CraterCand& C : Craters)
	{
		const CraterShape S = MakeShape(C.DiameterM, C.Degradation, P);
		Crater OutC;
		OutC.pos = { float(C.X - XO), float(C.Y - YO), float(C.ZRaw) };
		OutC.radiusM = float(0.5 * C.DiameterM);
		OutC.depthM = float(S.Depth);
		OutC.rimHeightM = float(S.Rim);
		OutC.degradation = float(C.Degradation);
		OutC.id = C.Id;
		Out.craters.push_back(OutC);
	}

	// ------------------------------------------------------------ 6. Blocs
	const double TRock0 = NowMs();
	{
		auto HeightAt = [&](double X, double Y) -> double
		{
			// Bilinéaire sur les hauteurs du patch (X, Y dans le repère d'ancre).
			double FX = (X - PatchX0) / Step, FY = (Y - PatchY0) / Step;
			if (FX < 0.0) FX = 0.0;
			if (FY < 0.0) FY = 0.0;
			if (FX > double(N - 1)) FX = double(N - 1);
			if (FY > double(N - 1)) FY = double(N - 1);
			int IA = int(Floor(FX)), JA = int(Floor(FY));
			if (IA > N - 2) IA = N - 2;
			if (JA > N - 2) JA = N - 2;
			const double TX = FX - double(IA), TY = FY - double(JA);
			const float* H = Out.heightsM.data();
			const double H00 = H[size_t(JA) * N + IA], H10 = H[size_t(JA) * N + IA + 1];
			const double H01 = H[size_t(JA + 1) * N + IA], H11 = H[size_t(JA + 1) * N + IA + 1];
			const double A = H00 + (H10 - H00) * TX;
			const double B = H01 + (H11 - H01) * TX;
			return A + (B - A) * TY;
		};
		auto EmitRock = [&](const Vec3d& Dir, double RadiusM, uint64_t Seed)
		{
			double AX, AY;
			if (!ApproxPlane(Dir, AX, AY) || !BoxTouchesPatch(AX, AY, Slack)) return;
			double X, Y, Z;
			ExactPlanePos(Dir, X, Y, Z);
			if (X < PatchX0 || X > PatchX1 || Y < PatchY0 || Y > PatchY1) return;
			Rock R;
			R.pos = { float(X - XO), float(Y - YO), float(HeightAt(X, Y)) };
			R.radiusM = float(RadiusM);
			R.seed = Seed;
			Out.rocks.push_back(R);
		};

		// Fond : loi de puissance cumulée N(>D) = K D^-gamma.
		const double G = P.rockExponent;
		const double AMin = DetMath::Pow(P.rockMinDiameterM, -G);
		const double AMax = DetMath::Pow(P.rockMaxDiameterM, -G);
		const double InvG = -1.0 / G;
		for (uint64_t CellId : FeatureCells)
		{
			const uint64_t CellSeed = PanMix64(Request.seed ^ PanMix64(CellId ^ kSaltRock));
			PanRng Rng(CellSeed);
			const double Area = CubeSphere::CellAreaM2(CellId, Rm);
			const double Lambda = P.rockDensityK * P.rockDensityScale * CellDensity(P.rockDensityAt, CellId) * Area * (AMin - AMax);
			const int64_t Count = int64_t(Floor(Lambda + Rng.Uniform01()));
			double S0, T0c, S1, T1c;
			CubeSphere::CellBounds(CellId, S0, T0c, S1, T1c);
			const int Face = int((CellId >> 61) & 7);
			for (int64_t K = 0; K < Count; ++K)
			{
				const double S = S0 + (S1 - S0) * Rng.Uniform01();
				const double T = T0c + (T1c - T0c) * Rng.Uniform01();
				const double D = DetMath::Pow(AMin - Rng.Uniform01() * (AMin - AMax), InvG);
				double Dir3[3];
				CubeSphere::FaceToDir(Face, S, T, Dir3);
				EmitRock({ Dir3[0], Dir3[1], Dir3[2] }, 0.5 * D, PanMix64(CellSeed + uint64_t(K)));
			}
		}

		// Champs de blocs autour des cratères frais (densité en r^-3 de 0,9 R à ejectaMaxRangeRadii R).
		for (const CraterCand& C : BlockyCraters)
		{
			const double R = 0.5 * C.DiameterM;
			const double Freshness = 1.0 - C.Degradation / P.blockyCraterMaxDegradation;
			const double BlockMax = std::min(P.rockMaxDiameterM, 0.25 * DetMath::Cbrt(C.DiameterM * C.DiameterM));
			if (BlockMax <= P.rockMinDiameterM) continue;
			const double BMin = DetMath::Pow(P.rockMinDiameterM, -G);
			const double BMax = DetMath::Pow(BlockMax, -G);
			PanRng Rng(PanMix64(C.Id ^ kSaltEjecta));
			const double Scale10 = C.DiameterM * 0.1;
			const double Expected = P.ejectaBlocksAt10m * Scale10 * Scale10 * Freshness * P.rockDensityScale;
			const int64_t Count = int64_t(Floor(Expected + Rng.Uniform01()));
			Vec3d Ec = { -C.Dir.Y, C.Dir.X, 0.0 };
			if (Dot(Ec, Ec) < 1e-20) Ec = { 0.0, 1.0, 0.0 };
			Ec = Normalize(Ec);
			const Vec3d Nc = Cross(C.Dir, Ec);
			const double RIn = 0.9, ROut = P.ejectaMaxRangeRadii;
			const double QIn = 1.0 / (RIn * RIn), QOut = 1.0 / (ROut * ROut);
			for (int64_t K = 0; K < Count; ++K)
			{
				const double Dist = R / Sqrt(QIn - Rng.Uniform01() * (QIn - QOut));
				double SA, CA;
				DetMath::SinCos(DetMath::kTwoPi * Rng.Uniform01(), SA, CA);
				const double D = DetMath::Pow(BMin - Rng.Uniform01() * (BMin - BMax), InvG);
				const Vec3d Pnt = Add(Add(Scale(C.Dir, Rm), Scale(Ec, Dist * CA)), Scale(Nc, Dist * SA));
				EmitRock(Normalize(Pnt), 0.5 * D, PanMix64(C.Id ^ PanMix64(uint64_t(K) + kSaltEjecta)));
			}
		}
	}
	Out.stats.rocksMs = NowMs() - TRock0;

	// ------------------------------------------------------------ Hash
	{
		Fnv64 H;
		H.Word(uint32_t(N));
		H.U64(AnchorId);
		H.U64(uint64_t(I0));
		H.U64(uint64_t(J0));
		H.F64(RefHeight);
		for (float V : Out.heightsM) H.F32(V);
		for (float V : Out.normals) H.F32(V);
		for (const Crater& C : Out.craters)
		{
			H.F32(C.pos.x); H.F32(C.pos.y); H.F32(C.pos.z);
			H.F32(C.radiusM); H.F32(C.depthM); H.F32(C.rimHeightM); H.F32(C.degradation);
			H.U64(C.id);
		}
		for (const Rock& R : Out.rocks)
		{
			H.F32(R.pos.x); H.F32(R.pos.y); H.F32(R.pos.z); H.F32(R.radiusM);
			H.U64(R.seed);
		}
		Out.hash = H.H;
	}

	Out.stats.samplerCalls = SamplerCalls.load();
	Out.stats.totalMs = NowMs() - T0;
	Out.valid = true;
	return Out;
}

uint64_t HashLatticeRegion(const PanPatchResult& Result, int64_t I0, int64_t J0, int64_t I1, int64_t J1)
{
	if (!Result.valid) return 0;
	const int64_t N = Result.n;
	const int64_t A0 = I0 - Result.frame.latticeI0, A1 = I1 - Result.frame.latticeI0;
	const int64_t B0 = J0 - Result.frame.latticeJ0, B1 = J1 - Result.frame.latticeJ0;
	if (A0 < 0 || B0 < 0 || A1 >= N || B1 >= N || A0 > A1 || B0 > B1) return 0;
	Fnv64 H;
	H.U64(Result.frame.anchorCellId);
	for (int64_t B = B0; B <= B1; ++B)
	{
		for (int64_t A = A0; A <= A1; ++A)
		{
			const size_t Idx = size_t(B * N + A);
			H.F32(Result.heightsM[Idx]);
			H.F32(Result.normals[Idx * 3 + 0]);
			H.F32(Result.normals[Idx * 3 + 1]);
			H.F32(Result.normals[Idx * 3 + 2]);
		}
	}
	return H.H;
}
}

PAN_FP_STRICT_END
