#include "PanDem.h"

#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanDem, Log, All);

TSharedPtr<const FPanDem> FPanDem::Load(const FString& BasePath)
{
	FString Json;
	if (!FFileHelper::LoadFileToString(Json, *(BasePath + TEXT(".json"))))
	{
		return nullptr;
	}
	TSharedPtr<FJsonObject> Meta;
	if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Meta) || !Meta)
	{
		UE_LOG(LogPanDem, Warning, TEXT("JSON illisible : %s.json"), *BasePath);
		return nullptr;
	}

	TSharedPtr<FPanDem> Dem = MakeShared<FPanDem>();
	Dem->Width = Meta->GetIntegerField(TEXT("width"));
	Dem->Height = Meta->GetIntegerField(TEXT("height"));
	Dem->RadiusM = Meta->GetNumberField(TEXT("radius_m"));
	Dem->CenterLatDeg = Meta->GetNumberField(TEXT("center_lat_deg"));
	Dem->CenterLonDeg = Meta->GetNumberField(TEXT("center_lon_deg"));
	Dem->ScaleM = Meta->GetNumberField(TEXT("scale_m"));
	Dem->LineOffset = Meta->GetNumberField(TEXT("line_offset"));
	Dem->SampleOffset = Meta->GetNumberField(TEXT("sample_offset"));
	Dem->NoData = Meta->GetNumberField(TEXT("nodata"));

	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *(BasePath + TEXT(".f32"))) ||
		Bytes.Num() != static_cast<int64>(Dem->Width) * Dem->Height * 4)
	{
		UE_LOG(LogPanDem, Warning, TEXT("Données absentes ou de mauvaise taille : %s.f32"), *BasePath);
		return nullptr;
	}
	Dem->Data.SetNumUninitialized(Dem->Width * Dem->Height);
	FMemory::Memcpy(Dem->Data.GetData(), Bytes.GetData(), Bytes.Num());
	UE_LOG(LogPanDem, Display, TEXT("MNT chargé : %s (%d x %d, %.2f m/px)"), *BasePath, Dem->Width, Dem->Height, Dem->ScaleM);
	return Dem;
}

bool FPanDem::ToPixel(double LatDeg, double LonDeg, double& OutSample, double& OutLine) const
{
	// Équirectangulaire PDS : x = R (lon - lon0) cos(lat0), y = R lat ; pixel = offset ± x/scale.
	double DLon = LonDeg - CenterLonDeg;
	DLon = FMath::Fmod(DLon + 540.0, 360.0) - 180.0;
	const double X = RadiusM * FMath::DegreesToRadians(DLon) * FMath::Cos(FMath::DegreesToRadians(CenterLatDeg));
	const double Y = RadiusM * FMath::DegreesToRadians(LatDeg);
	// Centres de pixel en indices 0 : les offsets PDS repèrent le bord, d'où le -0,5.
	OutSample = X / ScaleM + SampleOffset - 0.5;
	OutLine = LineOffset - Y / ScaleM - 0.5;
	return true;
}

bool FPanDem::Covers(double LatDeg, double LonDeg, double HalfSizeM) const
{
	double S, L;
	ToPixel(LatDeg, LonDeg, S, L);
	const double H = HalfSizeM / ScaleM + 2.0;
	return S - H >= 0.0 && L - H >= 0.0 && S + H < Width - 1 && L + H < Height - 1;
}

double FPanDem::HeightAt(double LatDeg, double LonDeg) const
{
	double S, L;
	ToPixel(LatDeg, LonDeg, S, L);
	const int32 S0 = FMath::FloorToInt32(S), L0 = FMath::FloorToInt32(L);
	if (S0 < 1 || L0 < 1 || S0 + 2 >= Width || L0 + 2 >= Height)
	{
		return std::numeric_limits<double>::quiet_NaN();
	}
	const double Tx = S - S0, Ty = L - L0;
	auto Cubic = [](double P0, double P1, double P2, double P3, double T)
	{
		return P1 + 0.5 * T * (P2 - P0 + T * (2.0 * P0 - 5.0 * P1 + 4.0 * P2 - P3 + T * (3.0 * (P1 - P2) + P3 - P0)));
	};
	double Rows[4];
	for (int32 K = 0; K < 4; ++K)
	{
		double P[4];
		for (int32 M = 0; M < 4; ++M)
		{
			const float V = At(S0 - 1 + M, L0 - 1 + K);
			if (V < -1e30f)
			{
				return std::numeric_limits<double>::quiet_NaN();
			}
			P[M] = V;
		}
		Rows[K] = Cubic(P[0], P[1], P[2], P[3], Tx);
	}
	return Cubic(Rows[0], Rows[1], Rows[2], Rows[3], Ty);
}
