#include "PanGameMode.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/Canvas.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/PostProcessVolume.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MoonFlyer.h"
#include "PanDrivable.h"
#include "PanGroundPatchActor.h"
#include "PanMoon.h"
#include "PanPlayerController.h"
#include "Sky/PanSky.h"

APanGameMode::APanGameMode()
{
	PlayerControllerClass = APanPlayerController::StaticClass();
	HUDClass = APanHUD::StaticClass();
	DefaultPawnClass = AMoonFlyer::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
}

void APanGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	// Paramètres du matériau régolithe (contrat MPC_Lune du lot A) : direction et éclairement du soleil.
	if (!MoonParameters)
	{
		MoonParameters = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Regolith/MPC_Lune.MPC_Lune"));
		if (!MoonParameters)
		{
			return;
		}
		// Réglages du régolithe depuis la ligne de commande : -PanReg_AntiTiling=0, -PanReg_CesiumReference=0.12...
		for (const TCHAR* Name : { TEXT("CesiumWeight"), TEXT("CesiumReference"), TEXT("AntiTiling"), TEXT("LowFreqAlbedo"),
			TEXT("MesoStrength"), TEXT("DistanceScale"), TEXT("CleanDarken"), TEXT("ShadowFill"), TEXT("ColorAccent") })
		{
			float Value = 0.f;
			if (FParse::Value(FCommandLine::Get(), *FString::Printf(TEXT("PanReg_%s="), Name), Value))
			{
				UKismetMaterialLibrary::SetScalarParameterValue(this, MoonParameters, *FString::Printf(TEXT("Regolith_%s"), Name), Value);
				UE_LOG(LogTemp, Display, TEXT("Régolithe : Regolith_%s = %g"), Name, Value);
			}
		}
	}
	if (!SunActor)
	{
		for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
		{
			if (Cast<UDirectionalLightComponent>(It->GetLightComponent())->CastShadows) { SunActor = *It; break; }
		}
		if (!SunActor)
		{
			return;
		}
	}
	UpdateNightLighting();

	// Lumière principale pour la photométrie du régolithe : le soleil, ou de nuit le clair de Terre.
	const bool bNight = SunElevationDeg < 0.f && EarthshineActor;
	const ADirectionalLight* Main = bNight ? EarthshineActor.Get() : SunActor.Get();
	const FVector ToLight = -Main->GetActorForwardVector();
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("SunDirection"), FLinearColor(ToLight.X, ToLight.Y, ToLight.Z, 0.f));
	UKismetMaterialLibrary::SetScalarParameterValue(this, MoonParameters, TEXT("SunIlluminance"), Main->GetLightComponent()->Intensity);
}

void APanGameMode::UpdateNightLighting()
{
	if (!Sky || !SunActor)
	{
		return;
	}
	if (!EarthshineActor)
	{
		// Clair de Terre : lumière directionnelle avec ombres, venant de la Terre, toujours présente
		// (négligeable de jour, seule source de nuit). Intensité physique fournie par le ciel.
		EarthshineActor = GetWorld()->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(), FTransform::Identity);
		if (!EarthshineActor)
		{
			return;
		}
		EarthshineActor->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(EarthshineActor->GetLightComponent());
		L->SetAtmosphereSunLight(false);
		L->SetLightColor(FLinearColor(0.85f, 0.9f, 1.f));
		L->ForwardShadingPriority = 0;
	}
	const bool bNight = SunElevationDeg < 0.f;
	const float EarthshineRaw = Sky->IsEarthAboveHorizon() ? Sky->GetEarthshineLux() : 0.f;
	// Rapport soleil / clair de Terre (~13 000), indépendant de l'échelle d'éclairement du ciel.
	const float SunToEarthshine = EarthshineRaw > 0.f ? Sky->SunIlluminanceLux / EarthshineRaw : 0.f;

	// Unités de nuit : une lumière de 0,001 lux est ignorée par le moteur (couleur « presque noire »).
	// De nuit, tout est donc remonté du rapport soleil / clair de Terre : le clair de Terre vaut
	// l'éclairement du soleil de jour et l'exposition reste celle du jour (+ réglage de DA).
	// La Terre, éclairée par le vrai soleil, devrait alors être ~13 000 fois plus lumineuse que le sol :
	// on la plafonne à NightEarthMaxGainStops diaphragmes de plus que de jour (sinon halo géant).
	const float NightEarthMaxGainStops = 4.f;
	const float Earthshine = bNight ? (EarthshineRaw > 0.f ? SunIntensityLux : 0.f) : EarthshineRaw;
	Sky->SunIlluminanceLux = bNight && SunToEarthshine > 0.f
		? SunIntensityLux * FMath::Min(SunToEarthshine, FMath::Pow(2.f, NightEarthMaxGainStops))
		: SunIntensityLux;
	EarthshineActor->SetActorRotation((-Sky->GetEarthDirection()).Rotation());
	UDirectionalLightComponent* EarthLight = Cast<UDirectionalLightComponent>(EarthshineActor->GetLightComponent());
	EarthLight->SetIntensity(Earthshine);
	EarthLight->SetCastShadows(bNight);

	// De nuit, le soleil (sous l'horizon) est éteint et l'appoint suit le clair de Terre.
	UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(SunActor->GetLightComponent());
	SunLight->SetIntensity(bNight ? 0.f : SunIntensityLux);
	if (FillActor)
	{
		Cast<UDirectionalLightComponent>(FillActor->GetLightComponent())->SetIntensity(
			(bNight ? Earthshine : SunIntensityLux) * FillFraction);
	}

	if (PostVolume)
	{
		const float Bias = ExposureBias + (bNight ? NightExposureOffset : 0.f);
		PostVolume->Settings.AutoExposureBias = Bias;
		static double LastLog = -10.0;
		const double Now = GetWorld()->GetTimeSeconds();
		if (Now - LastLog > 5.0)
		{
			LastLog = Now;
			UE_LOG(LogTemp, Display, TEXT("Éclairage : %s, clair de Terre réel / soleil = 1/%.0f, lumière %.4f lux (Terre %s, phase %.0f°), exposition %+.2f"),
				bNight ? TEXT("nuit") : TEXT("jour"), SunToEarthshine, Earthshine, Sky->IsEarthAboveHorizon() ? TEXT("levée") : TEXT("couchée"),
				Sky->GetEarthPhaseDeg(), Bias);
		}
	}
}

void APanGameMode::StartPlay()
{
	const TCHAR* Cmd = FCommandLine::Get();
	FParse::Value(Cmd, TEXT("PanSunElevation="), SunElevationDeg);
	FParse::Value(Cmd, TEXT("PanSunAzimuth="), SunAzimuthDeg);
	FParse::Value(Cmd, TEXT("PanFill="), FillFraction);
	FParse::Value(Cmd, TEXT("PanExposure="), ExposureBias);
	FParse::Value(Cmd, TEXT("PanSunLux="), SunIntensityLux);
	FParse::Value(Cmd, TEXT("PanNightExposure="), NightExposureOffset);

	// Finesse des tuiles Cesium (erreur d'écran max en pixels ; Cesium : 16 par défaut).
	float CesiumSSE = CesiumMaxScreenSpaceError;
	FParse::Value(Cmd, TEXT("PanCesiumSSE="), CesiumSSE);
	for (TActorIterator<ACesium3DTileset> It(GetWorld()); It; ++It)
	{
		It->SetMaximumScreenSpaceError(CesiumSSE);
		UE_LOG(LogTemp, Display, TEXT("Cesium : erreur d'écran max %.1f px"), CesiumSSE);
	}
	SetupLighting();

	// Ciel lunaire (lot C) : étoiles, Terre et disque solaire, à 40 000 km autour de la caméra.
	if (!FParse::Param(Cmd, TEXT("PanNoSky")))
	{
		Sky = GetWorld()->SpawnActor<APanSky>();
		if (Sky)
		{
			Sky->SunIlluminanceLux = SunIntensityLux;
			ADirectionalLight* Sun = nullptr;
			for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
			{
				if (Cast<UDirectionalLightComponent>(It->GetLightComponent())->CastShadows) { Sun = *It; break; }
			}
			Sky->Init(FPanMoon::Find(GetWorld()), Sun ? -Sun->GetActorForwardVector() : FVector::UpVector);
		}
	}
	SetupPostProcess();
	// Patch de sol local autour du joueur (désactivable par -PanNoPatch pour comparer).
	if (!FParse::Param(Cmd, TEXT("PanNoPatch")))
	{
		GetWorld()->SpawnActor<APanGroundPatchActor>();
	}
	Super::StartPlay();
}

APawn* APanGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	// Départ en vol à 1,5 km au-dessus de l'ellipsoïde (~900 m au-dessus du sol d'Apollo 11).
	const ACesiumGeoreference* Geo = FPanMoon::Find(GetWorld());
	if (!Geo)
	{
		return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	}
	const FVector At = FPanMoon::LlhToUnreal(Geo, FPanMoon::Apollo11Lat, FPanMoon::Apollo11Lon, 1500.0);
	// Regard vers l'ouest : le soleil (à l'est) est dans le dos, le sol est éclairé.
	const FVector Heading = -FPanMoon::EastAt(Geo, At);
	FActorSpawnParameters Params;
	Params.Instigator = GetInstigator();
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AMoonFlyer* Flyer = GetWorld()->SpawnActor<AMoonFlyer>(AMoonFlyer::StaticClass(), At,
		FRotationMatrix::MakeFromXZ(Heading, FPanMoon::UpAt(Geo, At)).Rotator(), Params);
	if (Flyer)
	{
		Flyer->PanSetHeading(Heading);
	}
	return Flyer;
}

void APanGameMode::SetupLighting()
{
	const ACesiumGeoreference* Geo = FPanMoon::Find(GetWorld());
	if (!Geo)
	{
		return;
	}

	// Direction du soleil vue d'Apollo 11, calculée en repère centré Lune (droitier).
	const FVector Site = FPanMoon::LlhToUnreal(Geo, FPanMoon::Apollo11Lat, FPanMoon::Apollo11Lon, 0.0);
	const FVector UpE = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(Site).GetSafeNormal();
	const FVector EastE = FVector::CrossProduct(FVector::UnitZ(), UpE).GetSafeNormal();
	const FVector NorthE = FVector::CrossProduct(UpE, EastE).GetSafeNormal();
	auto Direction = [&](double AzimuthDeg, double ElevationDeg)
	{
		const double Az = FMath::DegreesToRadians(AzimuthDeg), El = FMath::DegreesToRadians(ElevationDeg);
		const FVector E = (NorthE * FMath::Cos(Az) + EastE * FMath::Sin(Az)) * FMath::Cos(El) + UpE * FMath::Sin(El);
		return Geo->TransformEarthCenteredEarthFixedDirectionToUnreal(E).GetSafeNormal();
	};

	ADirectionalLight* Sun = nullptr;
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It) { Sun = *It; break; }
	if (!Sun)
	{
		return;
	}
	Sun->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	Sun->SetActorRotation((-Direction(SunAzimuthDeg, SunElevationDeg)).Rotation());
	UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent());
	if (SunLight)
	{
		SunLight->SetIntensity(SunIntensityLux);
	}

	// Lumière d'appoint sans ombre, à l'opposé du soleil : ombres légèrement débouchées (choix de DA).
	FActorSpawnParameters Params;
	ADirectionalLight* Fill = GetWorld()->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
		FVector::ZeroVector, (-Direction(SunAzimuthDeg + 180.0, 35.0)).Rotation(), Params);
	FillActor = Fill;
	if (Fill && SunLight)
	{
		Fill->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		UDirectionalLightComponent* FillLight = Cast<UDirectionalLightComponent>(Fill->GetLightComponent());
		FillLight->SetIntensity(SunLight->Intensity * FillFraction);
		FillLight->SetCastShadows(false);
		FillLight->SetAtmosphereSunLight(false);
		FillLight->SetAffectTranslucentLighting(false);
		FillLight->SetLightingChannels(true, false, false);
		// Le soleil reste la lumière principale (ombrage avant, brouillard, translucides).
		FillLight->ForwardShadingPriority = 0;
		SunLight->ForwardShadingPriority = 1;
		FillLight->MarkRenderStateDirty();
		SunLight->MarkRenderStateDirty();
	}
}

void APanGameMode::SetupPostProcess()
{
	// Exposition fixe (pas d'adaptation automatique qui délaverait le sol), réglable par -PanExposure=.
	FActorSpawnParameters Params;
	APostProcessVolume* Volume = GetWorld()->SpawnActor<APostProcessVolume>(APostProcessVolume::StaticClass(), FTransform::Identity, Params);
	if (!Volume)
	{
		return;
	}
	PostVolume = Volume;
	Volume->bUnbound = true;
	Volume->Priority = 10.f;
	FPostProcessSettings& S = Volume->Settings;
	S.bOverride_AutoExposureMethod = true;
	S.AutoExposureMethod = AEM_Manual;
	S.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	S.AutoExposureApplyPhysicalCameraExposure = false;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = ExposureBias;
	// Pas de flou de mouvement ni de vignettage : lisibilité d'abord.
	S.bOverride_MotionBlurAmount = true;
	S.MotionBlurAmount = 0.f;
	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = 0.f;
}

void APanHUD::DrawHUD()
{
	Super::DrawHUD();
	APanPlayerController* PC = Cast<APanPlayerController>(GetOwningPlayerController());
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!PC || !Pawn || !PC->GetGeoreference() || !Canvas)
	{
		return;
	}
	const ACesiumGeoreference* Geo = PC->GetGeoreference();
	const double Dt = FMath::Max(1e-4, (double)GetWorld()->GetDeltaSeconds());
	const FVector Location = Pawn->GetActorLocation();
	if (bHasLast)
	{
		const double Speed = (Location - LastLocation).Length() / 100.0 / Dt;
		SmoothedSpeedMs = FMath::Lerp(SmoothedSpeedMs, Speed, 0.1);
	}
	LastLocation = Location;
	bHasLast = true;
	SmoothedFrameMs = FMath::Lerp(SmoothedFrameMs, Dt * 1000.0, 0.05);

	double AboveGround = -1.0;
	FVector Ground, Normal;
	if (FPanMoon::TraceGround(GetWorld(), Geo, Location, Ground, Normal, Pawn))
	{
		AboveGround = (Location - Ground).Length() / 100.0;
	}
	const FVector Llh = FPanMoon::UnrealToLlh(Geo, Location);
	const FVector Site = FPanMoon::LlhToUnreal(Geo, FPanMoon::Apollo11Lat, FPanMoon::Apollo11Lon, Llh.Z);
	const double SiteKm = (Location - Site).Length() / 100000.0;
	const IPanDrivable* Drivable = Cast<IPanDrivable>(Pawn);

	// Au-delà de 20 km le sol n'est plus tracé : on affiche la hauteur au-dessus de la sphère de référence.
	FString AltitudeText;
	if (AboveGround >= 0.0)
	{
		AltitudeText = AboveGround < 10000.0 ? FString::Printf(TEXT("%.1f m"), AboveGround) : FString::Printf(TEXT("%.2f km"), AboveGround / 1000.0);
	}
	else
	{
		AltitudeText = FString::Printf(TEXT("%.0f km (au-dessus du rayon moyen)"), Llh.Z / 1000.0);
	}

	UFont* Font = GEngine->GetMediumFont();
	const FLinearColor Text(0.9f, 0.9f, 0.85f);
	const FLinearColor Dim(0.6f, 0.6f, 0.6f);
	float Y = 20.f;
	auto Line = [&](const FString& S, const FLinearColor& C)
	{
		DrawText(S, C, 24.f, Y, Font, 1.2f);
		Y += 26.f;
	};

	Line(FString::Printf(TEXT("Mode : %s    Vitesse : %.0f km/h    Altitude : %s"),
		Drivable ? *Drivable->PanModeName() : TEXT("?"), SmoothedSpeedMs * 3.6,
		*AltitudeText), Text);
	Line(FString::Printf(TEXT("%.5f° %s  %.5f° %s    Apollo 11 à %.2f km    %.0f img/s (%.1f ms)"),
		FMath::Abs(Llh.Y), Llh.Y >= 0 ? TEXT("N") : TEXT("S"), FMath::Abs(Llh.X), Llh.X >= 0 ? TEXT("E") : TEXT("O"),
		SiteKm, 1000.0 / SmoothedFrameMs, SmoothedFrameMs), Text);
	Y = Canvas->ClipY - 40.f;
	Line(TEXT("1 à pied   2 rover   3 vol   ZQSD/WASD bouger   souris regarder   Espace sauter/freiner/monter   Ctrl descendre   Maj accélérer   R retour à Apollo 11   Échap quitter"), Dim);
}
