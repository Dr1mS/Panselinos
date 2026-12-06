#include "PanCaptureSubsystem.h"
#include "Engine/Engine.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Components/LightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformFileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanCapture, Log, All);

namespace
{
	// Étage de descente d'Apollo 11 (coordonnées LROC, à revérifier au critère T2).
	constexpr double Apollo11Lat = 0.67416;
	constexpr double Apollo11Lon = 23.47314;

	constexpr double MinWaitSeconds = 3.0;
	constexpr double StableSeconds = 1.5;
	constexpr double TimeoutSeconds = 90.0;
	constexpr double AfterShotSeconds = 1.0;
}

bool UPanCaptureSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPanCaptureSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPanCaptureSubsystem, STATGROUP_Tickables);
}

void UPanCaptureSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	if (!FParse::Param(FCommandLine::Get(), TEXT("PanCapture")))
	{
		return;
	}

	for (TActorIterator<ACesiumGeoreference> It(&InWorld); It; ++It)
	{
		Georeference = *It;
		break;
	}
	for (TActorIterator<ACesium3DTileset> It(&InWorld); It; ++It)
	{
		Tileset = *It;
		break;
	}
	for (TActorIterator<ADirectionalLight> It(&InWorld); It; ++It)
	{
		Sun = *It;
		break;
	}

	if (!Georeference || !Tileset)
	{
		UE_LOG(LogPanCapture, Error, TEXT("Georeference ou tileset introuvable : captures annulées."));
		return;
	}

	OutputDir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Captures"));
	IFileManager::Get().MakeDirectory(*OutputDir, true);
	CsvPath = OutputDir / TEXT("captures.csv");
	FFileHelper::SaveStringToFile(
		TEXT("nom,latitude,longitude,hauteur_m,au_dessus_du_sol,sol_trouve,altitude_sol_m,chargement_s,progression_pct\n"),
		*CsvPath);

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Camera = InWorld.SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	Camera->GetCameraComponent()->bConstrainAspectRatio = false;

	BuildViewpoints();
	PlaceSun();

	bActive = true;
	Index = 0;
	StartViewpoint();
	UE_LOG(LogPanCapture, Display, TEXT("Banc de captures : %d points de vue, sortie %s"), Viewpoints.Num(), *OutputDir);
}

void UPanCaptureSubsystem::BuildViewpoints()
{
	auto Add = [this](const TCHAR* Name, double Lat, double Lon, double Height, bool bAboveGround,
	                  double TLat, double TLon, double THeight, bool bCenter, float Fov)
	{
		FViewpoint V;
		V.Name = Name;
		V.Latitude = Lat;
		V.Longitude = Lon;
		V.Height = Height;
		V.bAboveGround = bAboveGround;
		V.TargetLatitude = TLat;
		V.TargetLongitude = TLon;
		V.TargetHeightAboveGround = THeight;
		V.bLookAtCenter = bCenter;
		V.FieldOfView = Fov;
		Viewpoints.Add(V);
	};

	// -PanCaptureDepot (lot E0-3) : pylône du dépôt vu de près, à 1 km et à 3 km, depuis le nord (carte VS_Ere0).
	if (FParse::Param(FCommandLine::Get(), TEXT("PanCaptureDepot")))
	{
		const double DepotLat = Apollo11Lat;      // 0,67416
		const double DepotLon = 23.478087;        // 150 m à l'est de l'étage de descente
		Add(TEXT("20_depot_15m"), 0.674655, DepotLon, 1.8, true, DepotLat, DepotLon, 8.0, false, 90.f);
		Add(TEXT("21_depot_1km"), 0.707138, DepotLon, 1.8, true, DepotLat, DepotLon, 50.0, false, 60.f);
		Add(TEXT("22_depot_3km"), 0.773094, DepotLon, 1.8, true, DepotLat, DepotLon, 60.0, false, 60.f);
		return;
	}

	// -PanCaptureSky : vues du ciel seules. Vue d'Apollo 11, la Terre est à ~66° de hauteur à
	// l'ouest (azimut 268°) : cible à 0,01° de longitude (≈ 303 m) et 680 m au-dessus du sol.
	if (FParse::Param(FCommandLine::Get(), TEXT("PanCaptureSky")))
	{
		Add(TEXT("07_ciel_terre_zoom"), Apollo11Lat, Apollo11Lon, 1.8, true,
		    Apollo11Lat - 0.0003, Apollo11Lon - 0.01, 680.0, false, 12.f);
		Add(TEXT("08_ciel_large_ouest"), Apollo11Lat, Apollo11Lon, 1.8, true,
		    Apollo11Lat, Apollo11Lon - 0.01, 300.0, false, 100.f);
		Add(TEXT("09_ciel_zenith"), Apollo11Lat, Apollo11Lon, 1.8, true,
		    Apollo11Lat + 0.00001, Apollo11Lon, 3000.0, false, 100.f);
		Add(TEXT("10_ciel_sol_vers_terre"), Apollo11Lat, Apollo11Lon, 1.8, true,
		    Apollo11Lat, Apollo11Lon - 0.01, 110.0, false, 90.f);
		// Soleil levé à l'est (12°) : trois prises pour juger un éventuel scintillement du disque.
		for (const TCHAR* Name : { TEXT("11_soleil_a"), TEXT("11_soleil_b"), TEXT("11_soleil_c") })
		{
			Add(Name, Apollo11Lat, Apollo11Lon, 1.8, true, Apollo11Lat, Apollo11Lon + 0.01, 66.0, false, 60.f);
		}
		return;
	}

	// 1. La Lune entière, vue de 6 000 km au-dessus d'Apollo 11.
	Add(TEXT("01_lune_entiere"), Apollo11Lat, Apollo11Lon, 6000000.0, false, 0, 0, 0, true, 40.f);
	// 2. Orbite basse : 100 km au-dessus du site, regard vers le nord-est.
	Add(TEXT("02_orbite_100km"), Apollo11Lat - 1.0, Apollo11Lon - 1.0, 100000.0, false,
	    Apollo11Lat + 4.0, Apollo11Lon + 4.0, 0.0, false, 70.f);
	// 3. Survol à 1 km du sol, soleil dans le dos (regard vers l'ouest).
	Add(TEXT("03_survol_1km"), Apollo11Lat, Apollo11Lon, 1000.0, true,
	    Apollo11Lat, Apollo11Lon - 0.6, 0.0, false, 70.f);
	// 4. Au sol, hauteur d'yeux (1,8 m), soleil dans le dos.
	Add(TEXT("04_sol_apollo11"), Apollo11Lat, Apollo11Lon, 1.8, true,
	    Apollo11Lat, Apollo11Lon - 0.01, 1.8, false, 70.f);
	// 5. Au sol, lumière rasante de côté (regard vers le nord) : ombres longues.
	Add(TEXT("05_sol_lumiere_rasante"), Apollo11Lat, Apollo11Lon, 1.8, true,
	    Apollo11Lat + 0.01, Apollo11Lon, 1.8, false, 70.f);
	// 6. Vue plongeante à 150 m : le patch de sol local (cratères creux, blocs) en entier.
	Add(TEXT("06_vue_plongeante_150m"), Apollo11Lat, Apollo11Lon, 150.0, true,
	    Apollo11Lat + 0.0001, Apollo11Lon, 0.0, false, 90.f);
}

FVector UPanCaptureSubsystem::LlhToUnreal(double Latitude, double Longitude, double Height) const
{
	return Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Longitude, Latitude, Height));
}

FVector UPanCaptureSubsystem::UpAt(const FVector& UnrealLocation) const
{
	const FVector Center = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector::ZeroVector);
	return (UnrealLocation - Center).GetSafeNormal();
}

void UPanCaptureSubsystem::PlaceSun()
{
	if (!Sun)
	{
		return;
	}

	// Soleil bas sur l'horizon est du site (20° au-dessus de l'horizon est).
	// Calcul en repère « centré Lune » (droitier), puis conversion vers Unreal (gaucher).
	const FVector SiteEcef = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(LlhToUnreal(Apollo11Lat, Apollo11Lon, 0.0));
	const FVector UpEcef = SiteEcef.GetSafeNormal();
	const FVector EastEcef = FVector::CrossProduct(FVector::UnitZ(), UpEcef).GetSafeNormal();
	double ElevationDeg = 20.0;
	FParse::Value(FCommandLine::Get(), TEXT("PanCaptureSunElevation="), ElevationDeg);
	const double Elevation = FMath::DegreesToRadians(ElevationDeg);
	const FVector ToSunEcef = EastEcef * FMath::Cos(Elevation) + UpEcef * FMath::Sin(Elevation);
	const FVector ToSun = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(ToSunEcef).GetSafeNormal();

	Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	Sun->SetActorRotation((-ToSun).Rotation());
}

bool UPanCaptureSubsystem::TraceGroundHeight(double Latitude, double Longitude, double& OutHeight) const
{
	const FVector Start = LlhToUnreal(Latitude, Longitude, 20000.0);
	const FVector End = LlhToUnreal(Latitude, Longitude, -20000.0);
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PanGroundTrace), true);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query))
	{
		return false;
	}
	OutHeight = Georeference->TransformUnrealPositionToLongitudeLatitudeHeight(Hit.ImpactPoint).Z;
	return true;
}

void UPanCaptureSubsystem::PlaceCamera(const FVector& Location, const FVector& LookAt, float Fov)
{
	const FVector Forward = (LookAt - Location).GetSafeNormal();
	const FVector Up = UpAt(Location);
	Camera->SetActorLocationAndRotation(Location, FRotationMatrix::MakeFromXZ(Forward, Up).Rotator());
	Camera->GetCameraComponent()->SetFieldOfView(Fov);

	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->bAutoManageActiveCameraTarget = false;
		PC->SetViewTarget(Camera);
	}
}

void UPanCaptureSubsystem::StartViewpoint()
{
	PhaseTime = 0.0;
	ViewpointTime = 0.0;
	StableTime = 0.0;
	bGroundFound = false;
	GroundHeight = 0.0;

	const FViewpoint& V = Viewpoints[Index];
	if (V.bAboveGround)
	{
		// D'abord une vue plongeante à 5 km pour charger les tuiles fines et leur collision.
		const FVector Above = LlhToUnreal(V.Latitude, V.Longitude, 5000.0);
		const FVector Below = LlhToUnreal(V.Latitude, V.Longitude, -5000.0);
		PlaceCamera(Above, Below, 90.f);
		Phase = EPhase::PreloadForGround;
	}
	else
	{
		const FVector Location = LlhToUnreal(V.Latitude, V.Longitude, V.Height);
		const FVector LookAt = V.bLookAtCenter
			? Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector::ZeroVector)
			: LlhToUnreal(V.TargetLatitude, V.TargetLongitude, V.TargetHeightAboveGround);
		PlaceCamera(Location, LookAt, V.FieldOfView);
		Phase = EPhase::WaitLoad;
	}
	UE_LOG(LogPanCapture, Display, TEXT("Point de vue %s"), *V.Name);
}

void UPanCaptureSubsystem::Tick(float DeltaTime)
{
	if (!bActive || Phase == EPhase::Done)
	{
		return;
	}

	PhaseTime += DeltaTime;
	ViewpointTime += DeltaTime;
	const FViewpoint& V = Viewpoints[Index];
	const bool bLoaded = Tileset->GetLoadProgress() >= 99.99f;
	StableTime = bLoaded ? StableTime + DeltaTime : 0.0;
	const bool bReady = (PhaseTime >= MinWaitSeconds && StableTime >= StableSeconds) || PhaseTime >= TimeoutSeconds;

	switch (Phase)
	{
	case EPhase::PreloadForGround:
		if (bReady)
		{
			bGroundFound = TraceGroundHeight(V.Latitude, V.Longitude, GroundHeight);
			double TargetGround = GroundHeight;
			TraceGroundHeight(V.TargetLatitude, V.TargetLongitude, TargetGround);
			const FVector Location = LlhToUnreal(V.Latitude, V.Longitude, GroundHeight + V.Height);
			const FVector LookAt = LlhToUnreal(V.TargetLatitude, V.TargetLongitude, TargetGround + V.TargetHeightAboveGround);
			PlaceCamera(Location, LookAt, V.FieldOfView);
			UE_LOG(LogPanCapture, Display, TEXT("  sol %s à %.1f m"), bGroundFound ? TEXT("trouvé") : TEXT("NON trouvé"), GroundHeight);
			Phase = EPhase::WaitLoad;
			PhaseTime = 0.0;
			StableTime = 0.0;
		}
		break;

	case EPhase::WaitLoad:
		if (bReady)
		{
			Phase = EPhase::Shoot;
		}
		break;

	case EPhase::Shoot:
	{
		const FString File = OutputDir / (V.Name + TEXT(".png"));
		FScreenshotRequest::RequestScreenshot(File, false, false);
		// -PanCaptureProfileGPU : arbre des passes GPU de cette image dans le journal (coût du matériau).
		if (FParse::Param(FCommandLine::Get(), TEXT("PanCaptureProfileGPU")))
		{
			UE_LOG(LogPanCapture, Display, TEXT("  ProfileGPU pour %s"), *V.Name);
			GEngine->Exec(GetWorld(), TEXT("ProfileGPU"));
		}
		WriteCsvLine(FString::Printf(TEXT("%s,%.6f,%.6f,%.2f,%d,%d,%.2f,%.2f,%.2f\n"),
			*V.Name, V.Latitude, V.Longitude, V.Height, V.bAboveGround ? 1 : 0, bGroundFound ? 1 : 0,
			GroundHeight, ViewpointTime, Tileset->GetLoadProgress()));
		UE_LOG(LogPanCapture, Display, TEXT("  capture %s après %.1f s (chargement %.1f %%)"), *File, ViewpointTime, Tileset->GetLoadProgress());
		Phase = EPhase::AfterShot;
		PhaseTime = 0.0;
		break;
	}

	case EPhase::AfterShot:
		if (PhaseTime >= AfterShotSeconds)
		{
			++Index;
			if (Index >= Viewpoints.Num())
			{
				Finish();
			}
			else
			{
				StartViewpoint();
			}
		}
		break;

	default:
		break;
	}
}

void UPanCaptureSubsystem::WriteCsvLine(const FString& Line)
{
	FFileHelper::SaveStringToFile(Line, *CsvPath, FFileHelper::EEncodingOptions::AutoDetect,
		&IFileManager::Get(), FILEWRITE_Append);
}

void UPanCaptureSubsystem::Finish()
{
	Phase = EPhase::Done;
	bActive = false;
	UE_LOG(LogPanCapture, Display, TEXT("Banc de captures terminé."));
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
}
