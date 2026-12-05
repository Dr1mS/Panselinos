#include "PanPrecisionSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Math/RandomStream.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanPrecision, Log, All);

namespace
{
	constexpr double Apollo11Lat = 0.67416;
	constexpr double Apollo11Lon = 23.47314;
	constexpr double MoonRadiusM = 1737400.0;
	constexpr double MinWaitSeconds = 3.0;
	constexpr double StableSeconds = 2.0;
	constexpr double TimeoutSeconds = 90.0;
	constexpr int32 StaticFrames = 60;
	constexpr double NudgeCm = 0.05; // 0,5 mm
	constexpr double ControlNudgeCm = 10.0; // témoin positif
	constexpr int32 PixelTolerance = 2; // écart toléré par canal, sur 255
	constexpr int32 MireSteps = 16;
	constexpr double MireStepMm = 0.25;
	constexpr double MireDistanceCm = 100.0;
	constexpr double MireSizeScale = 0.2; // cube de 20 cm
	constexpr int32 MireLumaThreshold = 12;
}

bool UPanPrecisionSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPanPrecisionSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPanPrecisionSubsystem, STATGROUP_Tickables);
}

void UPanPrecisionSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (!FParse::Param(FCommandLine::Get(), TEXT("PanPrecision")))
	{
		return;
	}

	for (TActorIterator<ACesiumGeoreference> It(&InWorld); It; ++It) { Georeference = *It; break; }
	for (TActorIterator<ACesium3DTileset> It(&InWorld); It; ++It) { Tileset = *It; break; }
	for (TActorIterator<ADirectionalLight> It(&InWorld); It; ++It) { Sun = *It; break; }
	if (Sun) { Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable); }
	if (!Georeference || !Tileset)
	{
		UE_LOG(LogPanPrecision, Error, TEXT("Georeference ou tileset introuvable."));
		return;
	}

	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	CsvPath = Dir / TEXT("precision.csv");
	FFileHelper::SaveStringToFile(TEXT("test,site,valeur,unite,detail\n"), *CsvPath);

	RunRoundTripTest();

	// Sites : origine (Apollo 11), 1 000 km à l'est, pôle Nord, antipodes de l'origine.
	const double Lon1000 = Apollo11Lon + FMath::RadiansToDegrees(1000000.0 / MoonRadiusM);
	struct FBase { const TCHAR* Name; double Lat; double Lon; };
	const FBase Bases[] = {
		{ TEXT("origine_apollo11"), Apollo11Lat, Apollo11Lon },
		{ TEXT("a_1000km"), Apollo11Lat, Lon1000 },
		{ TEXT("pole_nord"), 89.5, 0.0 },
		{ TEXT("antipodes"), -Apollo11Lat, Apollo11Lon - 180.0 },
	};
	for (const FBase& B : Bases)
	{
		Sites.Add({ FString(B.Name) + TEXT("_sol"), B.Lat, B.Lon, 1.8, 60.0 });
		Sites.Add({ FString(B.Name) + TEXT("_1km"), B.Lat, B.Lon, 1000.0, 30.0 });
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Camera = InWorld.SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;
	Camera->GetCameraComponent()->SetFieldOfView(70.f);

	if (APlayerController* PC = InWorld.GetFirstPlayerController())
	{
		PC->bAutoManageActiveCameraTarget = false;
		PC->SetViewTarget(Camera);
		// Sans anticrénelage temporel, une image fixe doit rester identique au pixel près.
		PC->ConsoleCommand(TEXT("r.AntiAliasingMethod 0"));
		PC->ConsoleCommand(TEXT("r.MotionBlurQuality 0"));
	}

	if (GEngine && GEngine->GameViewport)
	{
		ScreenshotHandle = GEngine->GameViewport->OnScreenshotCaptured().AddUObject(this, &UPanPrecisionSubsystem::OnScreenshot);
	}

	bActive = true;
	Index = 0;
	StartSite();
}

void UPanPrecisionSubsystem::RunRoundTripTest()
{
	FRandomStream Rng(1737);
	double MaxHorizontalM = 0.0, MaxVerticalM = 0.0, SumHorizontalM = 0.0, MaxUnrealKm = 0.0;
	constexpr int32 N = 1000;
	for (int32 I = 0; I < N; ++I)
	{
		const double Lat = FMath::RadiansToDegrees(FMath::Asin(Rng.FRandRange(-1.0, 1.0)));
		const double Lon = Rng.FRandRange(-180.0, 180.0);
		const double H = Rng.FRandRange(-10000.0, 100000.0);
		const FVector U = LlhToUnreal(Lat, Lon, H);
		const FVector Back = Georeference->TransformUnrealPositionToLongitudeLatitudeHeight(U);

		const double R = MoonRadiusM + H;
		const double DLat = FMath::DegreesToRadians(Back.Y - Lat) * R;
		double DLonDeg = Back.X - Lon;
		DLonDeg = FMath::Fmod(DLonDeg + 540.0, 360.0) - 180.0;
		const double DLon = FMath::DegreesToRadians(DLonDeg) * R * FMath::Cos(FMath::DegreesToRadians(Lat));
		const double Horizontal = FMath::Sqrt(DLat * DLat + DLon * DLon);
		const double Vertical = FMath::Abs(Back.Z - H);

		MaxHorizontalM = FMath::Max(MaxHorizontalM, Horizontal);
		MaxVerticalM = FMath::Max(MaxVerticalM, Vertical);
		SumHorizontalM += Horizontal;
		MaxUnrealKm = FMath::Max(MaxUnrealKm, U.Length() / 100000.0);
	}

	Append(FString::Printf(TEXT("P4,1000_points,%.9f,mm,erreur horizontale max\n"), MaxHorizontalM * 1000.0));
	Append(FString::Printf(TEXT("P4,1000_points,%.9f,mm,erreur horizontale moyenne\n"), SumHorizontalM / N * 1000.0));
	Append(FString::Printf(TEXT("P4,1000_points,%.9f,mm,erreur verticale max\n"), MaxVerticalM * 1000.0));
	Append(FString::Printf(TEXT("P4,1000_points,%.1f,km,distance max a l'origine Unreal\n"), MaxUnrealKm));
	UE_LOG(LogPanPrecision, Display, TEXT("P4 : erreur max %.6f mm horizontale, %.6f mm verticale, jusqu'à %.0f km de l'origine"),
		MaxHorizontalM * 1000.0, MaxVerticalM * 1000.0, MaxUnrealKm);
}

FVector UPanPrecisionSubsystem::LlhToUnreal(double Latitude, double Longitude, double Height) const
{
	return Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Longitude, Latitude, Height));
}

FVector UPanPrecisionSubsystem::UpAt(const FVector& UnrealLocation) const
{
	const FVector Center = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector::ZeroVector);
	return (UnrealLocation - Center).GetSafeNormal();
}

bool UPanPrecisionSubsystem::TraceGroundHeight(double Latitude, double Longitude, double& OutHeight) const
{
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PanPrecisionTrace), true);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, LlhToUnreal(Latitude, Longitude, 20000.0),
		LlhToUnreal(Latitude, Longitude, -20000.0), ECC_Visibility, Query))
	{
		return false;
	}
	OutHeight = Georeference->TransformUnrealPositionToLongitudeLatitudeHeight(Hit.ImpactPoint).Z;
	return true;
}

void UPanPrecisionSubsystem::StartSite()
{
	const FSite& S = Sites[Index];
	const FVector Above = LlhToUnreal(S.Latitude, S.Longitude, 5000.0);
	const FVector Below = LlhToUnreal(S.Latitude, S.Longitude, -5000.0);
	const FVector Down = (Below - Above).GetSafeNormal();
	const FVector Hint = FMath::Abs(Down.X) > 0.9 ? FVector::RightVector : FVector::ForwardVector;
	Camera->SetActorLocationAndRotation(Above, FRotationMatrix::MakeFromXZ(Down, Hint).Rotator());
	Phase = EPhase::Preload;
	PhaseTime = 0.0;
	StableTime = 0.0;
	UE_LOG(LogPanPrecision, Display, TEXT("Site %s"), *S.Name);
}

void UPanPrecisionSubsystem::RequestFrame(TArray<FColor>& Out)
{
	Out.Reset();
	PendingFrame = &Out;
	bFrameReady = false;
	FScreenshotRequest::RequestScreenshot(false);
}

void UPanPrecisionSubsystem::OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Colors)
{
	FrameWidth = Width;
	if (PendingFrame)
	{
		*PendingFrame = Colors;
		PendingFrame = nullptr;
		bFrameReady = true;
	}
}

void UPanPrecisionSubsystem::CompareFrames(const TArray<FColor>& A, const TArray<FColor>& B, int32& OutChanged, int32& OutMaxDiff)
{
	OutChanged = 0;
	OutMaxDiff = 0;
	if (A.Num() != B.Num())
	{
		OutChanged = -1;
		return;
	}
	for (int32 I = 0; I < A.Num(); ++I)
	{
		const int32 D = FMath::Max3(FMath::Abs(A[I].R - B[I].R), FMath::Abs(A[I].G - B[I].G), FMath::Abs(A[I].B - B[I].B));
		OutMaxDiff = FMath::Max(OutMaxDiff, D);
		if (D > PixelTolerance)
		{
			++OutChanged;
		}
	}
}

void UPanPrecisionSubsystem::Tick(float DeltaTime)
{
	if (!bActive || Phase == EPhase::Done)
	{
		return;
	}

	PhaseTime += DeltaTime;
	const FSite& S = Sites[Index];
	StableTime = Tileset->GetLoadProgress() >= 99.99f ? StableTime + DeltaTime : 0.0;
	const bool bReady = (PhaseTime >= MinWaitSeconds && StableTime >= StableSeconds) || PhaseTime >= TimeoutSeconds;

	auto Go = [this](EPhase P) { Phase = P; PhaseTime = 0.0; FrameCounter = 0; bFrameRequested = false; };
	// Capture en deux temps : demande, puis réception par OnScreenshotCaptured.
	auto WaitFrame = [this](TArray<FColor>& Out) -> bool
	{
		if (!bFrameRequested)
		{
			RequestFrame(Out);
			bFrameRequested = true;
			return false;
		}
		return bFrameReady;
	};

	switch (Phase)
	{
	case EPhase::Preload:
		if (bReady)
		{
			GroundHeight = 0.0;
			const bool bFound = TraceGroundHeight(S.Latitude, S.Longitude, GroundHeight);
			CameraLocation = LlhToUnreal(S.Latitude, S.Longitude, GroundHeight + S.HeightAboveGround);
			const FVector Up = UpAt(CameraLocation);
			const FVector West = LlhToUnreal(S.Latitude, S.Longitude - 0.01, GroundHeight + S.HeightAboveGround) - CameraLocation;
			const FVector Horizontal = (West - Up * FVector::DotProduct(West, Up)).GetSafeNormal();
			const double Pitch = FMath::DegreesToRadians(S.PitchDown);
			CameraForward = (Horizontal * FMath::Cos(Pitch) - Up * FMath::Sin(Pitch)).GetSafeNormal();
			Camera->SetActorLocationAndRotation(CameraLocation, FRotationMatrix::MakeFromXZ(CameraForward, Up).Rotator());
			if (Sun)
			{
				// Soleil à 30° au-dessus de l'horizon, dans le dos de la caméra : chaque site est éclairé.
				const double SunElevation = FMath::DegreesToRadians(30.0);
				const FVector ToSun = (-Horizontal * FMath::Cos(SunElevation) + Up * FMath::Sin(SunElevation)).GetSafeNormal();
				Sun->SetActorRotation((-ToSun).Rotation());
			}
			Append(FString::Printf(TEXT("sol,%s,%.2f,m,%s\n"), *S.Name, GroundHeight, bFound ? TEXT("trouve") : TEXT("NON trouve")));
			StableTime = 0.0;
			Go(EPhase::WaitLoad);
		}
		break;

	case EPhase::WaitLoad:
		if (bReady)
		{
			Go(EPhase::FrameA);
		}
		break;

	case EPhase::FrameA:
		if (!WaitFrame(FrameA)) { break; }
		Go(EPhase::WaitStatic);
		break;

	case EPhase::WaitStatic:
		if (++FrameCounter >= StaticFrames)
		{
			Go(EPhase::FrameB);
		}
		break;

	case EPhase::FrameB:
	{
		if (!WaitFrame(FrameB)) { break; }
		int32 Changed = 0, MaxDiff = 0;
		CompareFrames(FrameA, FrameB, Changed, MaxDiff);
		Append(FString::Printf(TEXT("P1P2_fixe,%s,%d,pixels,ecart max %d/255 sur %d pixels\n"), *S.Name, Changed, MaxDiff, FrameA.Num()));
		Camera->SetActorLocation(CameraLocation + CameraForward * NudgeCm);
		Go(EPhase::NudgeForward);
		break;
	}

	case EPhase::NudgeForward:
		if (++FrameCounter >= 5)
		{
			Go(EPhase::FrameC);
		}
		break;

	case EPhase::FrameC:
	{
		if (!WaitFrame(FrameC)) { break; }
		int32 Changed = 0, MaxDiff = 0;
		CompareFrames(FrameA, FrameC, Changed, MaxDiff);
		Append(FString::Printf(TEXT("P1P2_avance_0.5mm,%s,%d,pixels,ecart max %d/255\n"), *S.Name, Changed, MaxDiff));
		Camera->SetActorLocation(CameraLocation);
		Go(EPhase::NudgeBack);
		break;
	}

	case EPhase::NudgeBack:
		if (++FrameCounter >= 5)
		{
			Go(EPhase::FrameD);
		}
		break;

	case EPhase::FrameD:
	{
		if (!WaitFrame(FrameD)) { break; }
		int32 Changed = 0, MaxDiff = 0;
		CompareFrames(FrameA, FrameD, Changed, MaxDiff);
		Append(FString::Printf(TEXT("P1P2_retour,%s,%d,pixels,ecart max %d/255\n"), *S.Name, Changed, MaxDiff));
		UE_LOG(LogPanPrecision, Display, TEXT("  %s : retour à la position initiale, %d pixels différents"), *S.Name, Changed);
		// Témoin positif : un déplacement de 10 cm doit, lui, changer l'image.
		Camera->SetActorLocation(CameraLocation + CameraForward * ControlNudgeCm);
		Go(EPhase::NudgeControl);
		break;
	}

	case EPhase::NudgeControl:
		if (++FrameCounter >= 5)
		{
			Go(EPhase::FrameE);
		}
		break;

	case EPhase::FrameE:
	{
		if (!WaitFrame(FrameE)) { break; }
		int32 Changed = 0, MaxDiff = 0;
		CompareFrames(FrameA, FrameE, Changed, MaxDiff);
		double Luma = 0.0;
		for (const FColor& P : FrameA) { Luma += (P.R + P.G + P.B) / 3.0; }
		Luma /= FMath::Max(1, FrameA.Num());
		Append(FString::Printf(TEXT("temoin_avance_10cm,%s,%d,pixels,ecart max %d/255 ; luminance moyenne image A %.1f/255\n"), *S.Name, Changed, MaxDiff, Luma));
		Camera->SetActorLocation(CameraLocation);
		if (S.HeightAboveGround < 10.0)
		{
			StartMire();
			Go(EPhase::MireStep);
		}
		else
		{
			Go(EPhase::Next);
		}
		break;
	}

	case EPhase::MireStep:
		if (FrameCounter == 0)
		{
			const double OffsetMm = MireIndex * MireStepMm;
			Camera->SetActorLocationAndRotation(MireCameraBase + MireRight * (OffsetMm / 10.0), MireRotation);
		}
		if (++FrameCounter >= 4)
		{
			Go(EPhase::MireFrame);
		}
		break;

	case EPhase::MireFrame:
	{
		if (!WaitFrame(MireImage)) { break; }
		double X = 0.0;
		int32 Count = 0;
		if (MaskCentroidX(MireImage, FrameWidth, X, Count))
		{
			MireOffsetsMm.Add(MireIndex * MireStepMm);
			MireCentroidsPx.Add(X);
		}
		++MireIndex;
		if (MireIndex <= MireSteps)
		{
			Go(EPhase::MireStep);
		}
		else
		{
			FinishMire();
			Go(EPhase::Next);
		}
		break;
	}

	case EPhase::Next:
		++Index;
		if (Index >= Sites.Num())
		{
			Finish();
		}
		else
		{
			StartSite();
		}
		break;

	default:
		break;
	}
}

void UPanPrecisionSubsystem::StartMire()
{
	// Caméra tournée 25° au-dessus de l'horizon : le fond est le ciel noir, seul le cube est éclairé.
	const FVector Up = UpAt(CameraLocation);
	const FVector Horizontal = (CameraForward - Up * FVector::DotProduct(CameraForward, Up)).GetSafeNormal();
	const double Pitch = FMath::DegreesToRadians(25.0);
	const FVector Forward = (Horizontal * FMath::Cos(Pitch) + Up * FMath::Sin(Pitch)).GetSafeNormal();
	MireRotation = FRotationMatrix::MakeFromXZ(Forward, Up).Rotator();
	MireRight = FRotationMatrix(MireRotation).GetUnitAxis(EAxis::Y);
	MireCameraBase = CameraLocation;

	if (!Mire)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Mire = GetWorld()->SpawnActor<AStaticMeshActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		Mire->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
		Mire->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
		Mire->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mire->SetActorScale3D(FVector(MireSizeScale));
	}
	Mire->SetActorHiddenInGame(false);
	Mire->SetActorLocationAndRotation(CameraLocation + Forward * MireDistanceCm, MireRotation);

	MireIndex = 0;
	MireOffsetsMm.Reset();
	MireCentroidsPx.Reset();
}

bool UPanPrecisionSubsystem::MaskCentroidX(const TArray<FColor>& Image, int32 Width, double& OutX, int32& OutCount)
{
	OutCount = 0;
	double Sum = 0.0;
	if (Width <= 0)
	{
		return false;
	}
	for (int32 I = 0; I < Image.Num(); ++I)
	{
		const FColor& P = Image[I];
		if ((P.R + P.G + P.B) / 3 > MireLumaThreshold)
		{
			Sum += I % Width;
			++OutCount;
		}
	}
	if (OutCount < 100)
	{
		return false;
	}
	OutX = Sum / OutCount;
	return true;
}

void UPanPrecisionSubsystem::FinishMire()
{
	const FSite& S = Sites[Index];
	Mire->SetActorHiddenInGame(true);
	Camera->SetActorLocationAndRotation(CameraLocation, FRotationMatrix::MakeFromXZ(CameraForward, UpAt(CameraLocation)).Rotator());

	const int32 N = MireOffsetsMm.Num();
	if (N < 4)
	{
		Append(FString::Printf(TEXT("P1_mire,%s,-1,mm,mire non visible (%d images)\n"), *S.Name, N));
		return;
	}

	// Régression linéaire centre du cube (px) ~ décalage caméra (mm) ; le résidu est le tremblement.
	double MX = 0, MY = 0;
	for (int32 I = 0; I < N; ++I) { MX += MireOffsetsMm[I]; MY += MireCentroidsPx[I]; }
	MX /= N; MY /= N;
	double Sxy = 0, Sxx = 0;
	for (int32 I = 0; I < N; ++I) { Sxy += (MireOffsetsMm[I] - MX) * (MireCentroidsPx[I] - MY); Sxx += FMath::Square(MireOffsetsMm[I] - MX); }
	const double Slope = Sxx > 0 ? Sxy / Sxx : 0.0; // px par mm
	double MaxResidualPx = 0, SumSq = 0;
	for (int32 I = 0; I < N; ++I)
	{
		const double Residual = MireCentroidsPx[I] - (MY + Slope * (MireOffsetsMm[I] - MX));
		MaxResidualPx = FMath::Max(MaxResidualPx, FMath::Abs(Residual));
		SumSq += Residual * Residual;
	}
	const double RmsPx = FMath::Sqrt(SumSq / N);
	// Conversion en mm « vus à 1 m » : la pente donne combien de pixels vaut 1 mm de déplacement.
	const double MmPerPx = FMath::Abs(Slope) > 1e-6 ? 1.0 / FMath::Abs(Slope) : -1.0;
	Append(FString::Printf(TEXT("P1_mire,%s,%.4f,mm,residu max (rms %.4f mm) ; pente %.3f px/mm ; %d images\n"),
		*S.Name, MaxResidualPx * MmPerPx, RmsPx * MmPerPx, Slope, N));
	UE_LOG(LogPanPrecision, Display, TEXT("  mire %s : résidu max %.4f mm, pente %.3f px/mm"), *S.Name, MaxResidualPx * MmPerPx, Slope);
}

void UPanPrecisionSubsystem::Append(const FString& Line) const
{
	FFileHelper::SaveStringToFile(Line, *CsvPath, FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
}

void UPanPrecisionSubsystem::Finish()
{
	Phase = EPhase::Done;
	bActive = false;
	UE_LOG(LogPanPrecision, Display, TEXT("Banc de précision terminé : %s"), *CsvPath);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->OnScreenshotCaptured().Remove(ScreenshotHandle);
	}
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
}
