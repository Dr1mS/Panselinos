// Pansélinos - GroundPatch
#include "GroundPatch/PanCubeSphere.h"
#include "GroundPatch/PanDetMath.h"
#include "PanFloatModel.h"

PAN_FP_STRICT_BEGIN

namespace PanGround
{
namespace CubeSphere
{
	// Repère de chaque face : normale N, axes U (s) et V (t), avec U x V = N.
	static const double PanFaceN[6][3] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
	static const double PanFaceU[6][3] = { {0,1,0}, {0,-1,0}, {-1,0,0}, {1,0,0}, {0,1,0}, {0,1,0} };
	static const double PanFaceV[6][3] = { {0,0,1}, {0,0,1}, {0,0,1}, {0,0,1}, {-1,0,0}, {1,0,0} };

	static double PanDot3(const double A[3], const double B[3]) { return A[0] * B[0] + A[1] * B[1] + A[2] * B[2]; }

	FaceCoord DirToFace(const double V[3])
	{
		const double AX = V[0] < 0 ? -V[0] : V[0];
		const double AY = V[1] < 0 ? -V[1] : V[1];
		const double AZ = V[2] < 0 ? -V[2] : V[2];
		FaceCoord Out;
		// Égalités départagées dans l'ordre X, Y, Z (déterministe).
		if (AX >= AY && AX >= AZ) Out.Face = V[0] >= 0 ? 0 : 1;
		else if (AY >= AZ) Out.Face = V[1] >= 0 ? 2 : 3;
		else Out.Face = V[2] >= 0 ? 4 : 5;
		const double DN = PanDot3(V, PanFaceN[Out.Face]);
		const double A = PanDot3(V, PanFaceU[Out.Face]) / DN;
		const double B = PanDot3(V, PanFaceV[Out.Face]) / DN;
		Out.S = DetMath::Atan(A) * (4.0 / DetMath::kPi);
		Out.T = DetMath::Atan(B) * (4.0 / DetMath::kPi);
		return Out;
	}

	void FaceToDir(int Face, double S, double T, double OutDir[3])
	{
		const double A = DetMath::Tan(S * (DetMath::kPi / 4.0));
		const double B = DetMath::Tan(T * (DetMath::kPi / 4.0));
		double P[3];
		for (int K = 0; K < 3; ++K)
		{
			P[K] = PanFaceN[Face][K] + A * PanFaceU[Face][K] + B * PanFaceV[Face][K];
		}
		const double InvLen = 1.0 / DetMath::Sqrt(P[0] * P[0] + P[1] * P[1] + P[2] * P[2]);
		OutDir[0] = P[0] * InvLen;
		OutDir[1] = P[1] * InvLen;
		OutDir[2] = P[2] * InvLen;
	}

	uint64_t MakeCellId(int Face, int Level, uint32_t I, uint32_t J)
	{
		return (uint64_t(Face & 7) << 61) | (uint64_t(Level & 31) << 56) | (uint64_t(I & 0xFFFFFFu) << 24) | uint64_t(J & 0xFFFFFFu);
	}

	void DecodeCellId(uint64_t Id, int& OutFace, int& OutLevel, uint32_t& OutI, uint32_t& OutJ)
	{
		OutFace = int((Id >> 61) & 7);
		OutLevel = int((Id >> 56) & 31);
		OutI = uint32_t((Id >> 24) & 0xFFFFFFu);
		OutJ = uint32_t(Id & 0xFFFFFFu);
	}

	uint64_t CellIdAt(const double V[3], int Level)
	{
		const FaceCoord FC = DirToFace(V);
		const int64_t Count = int64_t(1) << Level;
		int64_t I = int64_t(DetMath::Floor((FC.S + 1.0) * 0.5 * double(Count)));
		int64_t J = int64_t(DetMath::Floor((FC.T + 1.0) * 0.5 * double(Count)));
		if (I < 0) I = 0;
		if (I >= Count) I = Count - 1;
		if (J < 0) J = 0;
		if (J >= Count) J = Count - 1;
		return MakeCellId(FC.Face, Level, uint32_t(I), uint32_t(J));
	}

	void CellBounds(uint64_t Id, double& OutS0, double& OutT0, double& OutS1, double& OutT1)
	{
		int Face, Level;
		uint32_t I, J;
		DecodeCellId(Id, Face, Level, I, J);
		const double Inv = 2.0 / double(int64_t(1) << Level);
		OutS0 = -1.0 + double(I) * Inv;
		OutS1 = -1.0 + double(I + 1) * Inv;
		OutT0 = -1.0 + double(J) * Inv;
		OutT1 = -1.0 + double(J + 1) * Inv;
	}

	void CellCenterDir(uint64_t Id, double OutDir[3])
	{
		double S0, T0, S1, T1;
		CellBounds(Id, S0, T0, S1, T1);
		FaceToDir(int((Id >> 61) & 7), 0.5 * (S0 + S1), 0.5 * (T0 + T1), OutDir);
	}

	double CellAreaM2(uint64_t Id, double RadiusM)
	{
		double S0, T0, S1, T1;
		CellBounds(Id, S0, T0, S1, T1);
		const int Face = int((Id >> 61) & 7);
		double P00[3], P11[3], P10[3], P01[3];
		FaceToDir(Face, S0, T0, P00);
		FaceToDir(Face, S1, T1, P11);
		FaceToDir(Face, S1, T0, P10);
		FaceToDir(Face, S0, T1, P01);
		// Quadrilatère plan : aire = |D1 x D2| / 2 (écart à l'aire sphérique < 1e-6 pour L >= 9).
		const double D1[3] = { P11[0] - P00[0], P11[1] - P00[1], P11[2] - P00[2] };
		const double D2[3] = { P01[0] - P10[0], P01[1] - P10[1], P01[2] - P10[2] };
		const double C[3] = { D1[1] * D2[2] - D1[2] * D2[1], D1[2] * D2[0] - D1[0] * D2[2], D1[0] * D2[1] - D1[1] * D2[0] };
		return 0.5 * DetMath::Sqrt(C[0] * C[0] + C[1] * C[1] + C[2] * C[2]) * RadiusM * RadiusM;
	}
}
}

PAN_FP_STRICT_END
