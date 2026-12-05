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
}

PAN_FP_STRICT_END
