// Pansélinos - Détails du sol proche : cailloux semés (chantier 1).
#include "GroundDetail/PanPebbles.h"

#include "PanGroundDetailCommon.h"

#include "GroundPatch/PanCubeSphere.h"
#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

#include <algorithm>

PAN_FP_STRICT_BEGIN

namespace Pan::GroundDetail
{
	using namespace Pan::GroundDetail::Detail;
	using PanGround::PanRng;
	using PanGround::PanMix64;
	namespace DetMath = PanGround::DetMath;
	namespace CubeSphere = PanGround::CubeSphere;

	namespace
	{
		constexpr uint64_t kPebbleSalt = 0x5045424C45535331ull; // "PEBLESS1"
		constexpr int kMaxPerCell = 4096;
		constexpr double kFaceSizeM = 2729000.0; // côté d'une face au centre (~ pi/2 * R)

		/** Repère d'ancre du patch, relu depuis PanPatchFrame. */
		struct PatchPlane
		{
			V3 O, E, N, U;
			double Rref = 0.0, XO = 0.0, YO = 0.0, Step = 0.5;
			int Count = 0;      // sommets par côté
			double Half = 0.0;  // demi-côté (m)
		};

		PatchPlane MakePlane(const PanGround::PanPatchResult& Patch)
		{
			PatchPlane P;
			P.O = FromArray(Patch.frame.origin);
			P.E = FromArray(Patch.frame.east);
			P.N = FromArray(Patch.frame.north);
			P.U = FromArray(Patch.frame.up);
			P.Rref = Dot(P.O, P.U);
			P.XO = Dot(P.O, P.E);
			P.YO = Dot(P.O, P.N);
			P.Step = Patch.frame.stepM;
			P.Count = Patch.n;
			P.Half = double((Patch.n - 1) / 2) * P.Step;
			return P;
		}

		/** Direction unitaire -> (X, Y) du repère du patch (projection centrale sur le plan). */
		bool DirToPatchXY(const PatchPlane& P, const V3& Dir, double& OutX, double& OutY)
		{
			const double DU = Dot(Dir, P.U);
			if (!(DU > 0.5)) return false;
			const double T = P.Rref / DU;
			OutX = T * Dot(Dir, P.E) - P.XO;
			OutY = T * Dot(Dir, P.N) - P.YO;
			return true;
		}

		V3 PatchXYToDir(const PatchPlane& P, double X, double Y)
		{
			const V3 Q = Add(Add(Mul(P.U, P.Rref), Mul(P.E, X + P.XO)), Mul(P.N, Y + P.YO));
			return Normalize(Q);
		}

		double CellNominalSizeM(int Level)
		{
			double S = kFaceSizeM;
			for (int I = 0; I < Level; ++I) S *= 0.5;
			return S;
		}

		bool Excluded(const PebbleParams& Params, const V3& Dir, double RadiusM)
		{
			for (const PanGround::PanExclusionDisc& D : Params.Exclusions)
			{
				const V3 C = Normalize(FromArray(D.dir));
				// Distance sur la sphère approchée par la corde (disques de quelques dizaines de mètres).
				const double Chord = Length(Sub(Dir, C)) * Params.MoonRadiusM;
				if (Chord < D.radiusM + RadiusM) return true;
			}
			return false;
		}

		double CraterFactor(const PanGround::PanPatchResult& Patch, const PebbleParams& Params, double X, double Y)
		{
			if (!(Params.FreshCraterBoost > 0.0)) return 1.0;
			double F = 1.0;
			for (const PanGround::Crater& C : Patch.craters)
			{
				if (!(double(C.degradation) <= Params.FreshCraterMaxDegradation) || !(C.radiusM > 0.f)) continue;
				const double R = double(C.radiusM);
				const double DX = X - double(C.pos.x), DY = Y - double(C.pos.y);
				const double D2 = DX * DX + DY * DY;
				const double Range = R * Params.FreshCraterRangeRadii;
				if (D2 >= Range * Range) continue;
				const double Fresh = 1.0 - double(C.degradation) / Params.FreshCraterMaxDegradation;
				const double Rel2 = D2 / (R * R);
				F += Params.FreshCraterBoost * Fresh * (Rel2 < 1.0 ? 0.5 : 1.0 / Rel2);
			}
			return F;
		}
	}

	double PebbleBandDensityPerM2(const PebbleParams& Params, int BandIndex)
	{
		if (BandIndex < 0 || BandIndex >= int(Params.Bands.size())) return 0.0;
		const PebbleBand& B = Params.Bands[size_t(BandIndex)];
		if (!(B.MinDiameterM > 0.0) || !(B.MaxDiameterM > B.MinDiameterM)) return 0.0;
		const double G = Params.Exponent;
		return Params.DensityK * (DetMath::Pow(B.MinDiameterM, -G) - DetMath::Pow(B.MaxDiameterM, -G));
	}

	bool PatchHeightAt(const PanGround::PanPatchResult& Patch, double X, double Y, double& OutZ)
	{
		if (!Patch.valid || Patch.n < 2) return false;
		const int N = Patch.n;
		const double Step = Patch.frame.stepM;
		const double Half = double((N - 1) / 2);
		const double FX = X / Step + Half, FY = Y / Step + Half;
		if (!(FX >= 0.0) || !(FY >= 0.0) || FX > double(N - 1) || FY > double(N - 1)) return false;
		int IA = int(DetMath::Floor(FX)), JA = int(DetMath::Floor(FY));
		if (IA > N - 2) IA = N - 2;
		if (JA > N - 2) JA = N - 2;
		const double TX = FX - double(IA), TY = FY - double(JA);
		const float* H = Patch.heightsM.data();
		const double H00 = H[size_t(JA) * size_t(N) + size_t(IA)], H10 = H[size_t(JA) * size_t(N) + size_t(IA + 1)];
		const double H01 = H[size_t(JA + 1) * size_t(N) + size_t(IA)], H11 = H[size_t(JA + 1) * size_t(N) + size_t(IA + 1)];
		const double A = H00 + (H10 - H00) * TX;
		const double B = H01 + (H11 - H01) * TX;
		OutZ = A + (B - A) * TY;
		return true;
	}

	void PebbleCellsNear(const PanGround::PanPatchResult& Patch, double CenterX, double CenterY,
		double RadiusM, int CellLevel, std::vector<uint64_t>& OutCells)
	{
		OutCells.clear();
		if (!Patch.valid || CellLevel < 1 || CellLevel > CubeSphere::kMaxLevel) return;
		const PatchPlane P = MakePlane(Patch);
		const double Nominal = CellNominalSizeM(CellLevel);
		const double Spacing = Nominal / 3.0;
		const double Reach = RadiusM + 1.5 * Nominal;
		const int K = int(DetMath::Floor(Reach / Spacing)) + 1;
		for (int J = -K; J <= K; ++J)
		{
			for (int I = -K; I <= K; ++I)
			{
				const double DX = double(I) * Spacing, DY = double(J) * Spacing;
				if (DX * DX + DY * DY > Reach * Reach) continue;
				const V3 Dir = PatchXYToDir(P, CenterX + DX, CenterY + DY);
				const double A[3] = { Dir.X, Dir.Y, Dir.Z };
				OutCells.push_back(CubeSphere::CellIdAt(A, CellLevel));
			}
		}
		std::sort(OutCells.begin(), OutCells.end());
		OutCells.erase(std::unique(OutCells.begin(), OutCells.end()), OutCells.end());
	}

	void GeneratePebbleCell(const PanGround::PanPatchResult& Patch, uint64_t Seed, uint64_t Cell,
		int BandIndex, const PebbleParams& Params, std::vector<PebbleInstance>& Out)
	{
		if (!Patch.valid || BandIndex < 0 || BandIndex >= int(Params.Bands.size())) return;
		const PebbleBand& Band = Params.Bands[size_t(BandIndex)];
		const PatchPlane P = MakePlane(Patch);

		double CenterArr[3];
		CubeSphere::CellCenterDir(Cell, CenterArr);
		const V3 CenterDir = FromArray(CenterArr);
		double Density = PebbleBandDensityPerM2(Params, BandIndex) * Params.DensityScale;
		if (Params.DensityAt)
		{
			double Lat, Lon;
			DetMath::UnitToLatLon(CenterArr, Lat, Lon);
			const double M = Params.DensityAt(Lat, Lon);
			Density *= M > 0.0 ? M : 0.0;
		}
		double CX = 0.0, CY = 0.0;
		if (DirToPatchXY(P, CenterDir, CX, CY)) Density *= CraterFactor(Patch, Params, CX, CY);
		if (!(Density > 0.0)) return;

		const double Area = CubeSphere::CellAreaM2(Cell, Params.MoonRadiusM);
		PanRng Rng(PanMix64(Seed ^ PanMix64(Cell ^ (kPebbleSalt + static_cast<uint64_t>(static_cast<uint32_t>(BandIndex)) * uint64_t(0x9E3779B97F4A7C15)))));
		const int Count = PoissonDraw(Rng, Area * Density, kMaxPerCell);

		double S0, T0, S1, T1;
		CubeSphere::CellBounds(Cell, S0, T0, S1, T1);
		int Face, Level;
		uint32_t CI, CJ;
		CubeSphere::DecodeCellId(Cell, Face, Level, CI, CJ);
		const double G = Params.Exponent;
		const double AMin = DetMath::Pow(Band.MinDiameterM, -G);
		const double AMax = DetMath::Pow(Band.MaxDiameterM, -G);
		const int Variants = Params.VariantCount > 0 ? (Params.VariantCount > 255 ? 255 : Params.VariantCount) : 1;

		for (int K = 0; K < Count; ++K)
		{
			// Tous les tirages d'un caillou, toujours dans le même ordre, même s'il est omis.
			const double US = Rng.Uniform01(), UT = Rng.Uniform01(), UD = Rng.Uniform01();
			const double UYaw = Rng.Uniform01(), UTx = Rng.Uniform01(), UTy = Rng.Uniform01();
			const double UBur = Rng.Uniform01(), USq = Rng.Uniform01(), UAlb = Rng.Uniform01();
			const uint64_t UVar = Rng.Next();

			double Dir[3];
			CubeSphere::FaceToDir(Face, S0 + (S1 - S0) * US, T0 + (T1 - T0) * UT, Dir);
			const V3 D = FromArray(Dir);
			const double Diam = DetMath::Pow(AMin - UD * (AMin - AMax), -1.0 / G);
			double X, Y;
			if (!DirToPatchXY(P, D, X, Y)) continue;
			if (X < -P.Half || X > P.Half || Y < -P.Half || Y > P.Half) continue;
			if (!Params.Exclusions.empty() && Excluded(Params, D, 0.5 * Diam)) continue;
			double Z;
			if (!PatchHeightAt(Patch, X, Y, Z)) continue;

			PebbleInstance I;
			I.X = float(X);
			I.Y = float(Y);
			I.Z = float(Z);
			I.DiameterM = float(Diam);
			I.YawRad = float(DetMath::kTwoPi * UYaw);
			I.TiltXRad = float((UTx - 0.5) * 0.3);
			I.TiltYRad = float((UTy - 0.5) * 0.3);
			I.Burial = float(0.2 + 0.3 * UBur);
			I.Squash = float(0.5 + 0.4 * USq);
			I.Albedo = float(1.0 + 0.35 * UAlb);
			I.Variant = uint8_t(UVar % uint64_t(Variants));
			I.Band = uint8_t(BandIndex);
			I.Flags = Diam < Params.HideWhenCleanBelowM ? uint8_t(Pebble_HideWhenClean) : uint8_t(Pebble_None);
			I.Id = PanMix64(Cell ^ (uint64_t(BandIndex) << 56) ^ PanMix64(uint64_t(K) + kPebbleSalt));
			Out.push_back(I);
		}
	}

	void ScatterPebbles(const PanGround::PanPatchResult& Patch, uint64_t Seed, double CenterX, double CenterY,
		const PebbleParams& Params, std::vector<PebbleInstance>& Out)
	{
		std::vector<uint64_t> Cells;
		std::vector<PebbleInstance> Tmp;
		for (int B = 0; B < int(Params.Bands.size()); ++B)
		{
			const PebbleBand& Band = Params.Bands[size_t(B)];
			PebbleCellsNear(Patch, CenterX, CenterY, Band.VisibleRadiusM, Band.CellLevel, Cells);
			const double R2 = Band.VisibleRadiusM * Band.VisibleRadiusM;
			for (uint64_t C : Cells)
			{
				Tmp.clear();
				GeneratePebbleCell(Patch, Seed, C, B, Params, Tmp);
				for (const PebbleInstance& I : Tmp)
				{
					const double DX = double(I.X) - CenterX, DY = double(I.Y) - CenterY;
					if (DX * DX + DY * DY <= R2) Out.push_back(I);
				}
			}
		}
	}

	uint64_t HashPebbles(const std::vector<PebbleInstance>& Pebbles)
	{
		uint64_t H = HashU64(kFnvOffset, Pebbles.size());
		for (const PebbleInstance& I : Pebbles)
		{
			H = HashF32(H, I.X); H = HashF32(H, I.Y); H = HashF32(H, I.Z);
			H = HashF32(H, I.DiameterM); H = HashF32(H, I.YawRad);
			H = HashF32(H, I.TiltXRad); H = HashF32(H, I.TiltYRad);
			H = HashF32(H, I.Burial); H = HashF32(H, I.Squash); H = HashF32(H, I.Albedo);
			H = HashU64(H, uint64_t(I.Variant) | (uint64_t(I.Band) << 8) | (uint64_t(I.Flags) << 16));
			H = HashU64(H, I.Id);
		}
		return H;
	}
}

PAN_FP_STRICT_END
