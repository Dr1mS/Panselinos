// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Géométrie du pylône (voir PanPylon.h). Maths de DetMath (lot B) plutôt que
// le CRT, par habitude du projet.
#include "Depot/PanPylon.h"

#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

PAN_FP_STRICT_BEGIN

namespace Pan::Depot
{
	double HorizonDistanceM(double HeightM)
	{
		if (!(HeightM > 0.0)) return 0.0;
		const double R = kMoonRadiusM;
		return PanGround::DetMath::Sqrt(2.0 * R * HeightM + HeightM * HeightM);
	}

	double MinVisibleHeightM(double DistanceM, double EyeHeightM)
	{
		const double Beyond = DistanceM - HorizonDistanceM(EyeHeightM);
		if (!(Beyond > 0.0)) return 0.0;
		// Tangente de longueur Beyond depuis un point de hauteur h : (R + h)² = R² + Beyond².
		const double R = kMoonRadiusM;
		// Forme sans soustraction de deux grands nombres : b² / (sqrt(R² + b²) + R).
		return Beyond * Beyond / (PanGround::DetMath::Sqrt(R * R + Beyond * Beyond) + R);
	}

	double MaxVisibleDistanceM(double HeightM, double EyeHeightM)
	{
		return HorizonDistanceM(EyeHeightM) + HorizonDistanceM(HeightM);
	}

	double BeamWidthForPixelsM(double DistanceM, double FovDeg, double ScreenWidthPx, double MinPixels)
	{
		if (!(DistanceM > 0.0) || !(ScreenWidthPx > 0.0)) return 0.0;
		const double HalfFovRad = 0.5 * FovDeg * (3.14159265358979323846 / 180.0);
		const double ViewWidthM = 2.0 * DistanceM * PanGround::DetMath::Tan(HalfFovRad);
		return ViewWidthM * MinPixels / ScreenWidthPx;
	}

	BeamTube MakeBeamTube(int Sides)
	{
		BeamTube T;
		if (Sides < 3) Sides = 3;
		const double TwoPi = 2.0 * 3.14159265358979323846;
		// Une colonne de plus que de côtés : la couture a ses propres U (0 et 1).
		for (int I = 0; I <= Sides; ++I)
		{
			const double A = TwoPi * double(I % Sides) / double(Sides);
			const double C = PanGround::DetMath::Cos(A), S = PanGround::DetMath::Sin(A);
			for (int Level = 0; Level < 2; ++Level)
			{
				T.Positions.push_back(Vec3d{ 0.5 * C, 0.5 * S, double(Level) });
				T.Normals.push_back(Vec3d{ C, S, 0.0 });
				T.U.push_back(double(I) / double(Sides));
				T.V.push_back(Level == 0 ? 1.0 : 0.0);
			}
		}
		for (int I = 0; I < Sides; ++I)
		{
			const int32_t B0 = 2 * I, T0 = 2 * I + 1, B1 = 2 * I + 2, T1 = 2 * I + 3;
			// Faces tournées vers l'extérieur (le matériau est à deux faces de toute façon).
			T.Triangles.insert(T.Triangles.end(), { B0, T1, T0, B0, B1, T1 });
		}
		return T;
	}
}

PAN_FP_STRICT_END
