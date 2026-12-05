#pragma once

#include "CoreMinimal.h"

/**
 * MNT local en projection équirectangulaire (produit LROC NAC converti par tools/dem/nac_to_raw.py).
 * Lecture seule après chargement : HeightAt est sûr en multi-thread et déterministe.
 */
class PANSELINOSPOC_API FPanDem
{
public:
	/** Charge <Base>.json et <Base>.f32. Renvoie nullptr en cas d'échec. */
	static TSharedPtr<const FPanDem> Load(const FString& BasePath);

	/** Hauteur en m au-dessus de la sphère de référence (rayon RadiusM), interpolée en bicubique.
	 *  NaN si le point est hors du MNT ou touche une valeur manquante. */
	double HeightAt(double LatDeg, double LonDeg) const;

	/** Vrai si un carré de HalfSizeM autour du point est entièrement couvert. */
	bool Covers(double LatDeg, double LonDeg, double HalfSizeM) const;

	double RadiusM = 1737400.0;

private:
	bool ToPixel(double LatDeg, double LonDeg, double& OutSample, double& OutLine) const;
	float At(int32 S, int32 L) const { return Data[static_cast<int64>(L) * Width + S]; }

	TArray<float> Data;
	int32 Width = 0;
	int32 Height = 0;
	double CenterLatDeg = 0.0;
	double CenterLonDeg = 0.0;
	double ScaleM = 1.0;
	double LineOffset = 0.0;
	double SampleOffset = 0.0;
	double NoData = -1e30;
};
