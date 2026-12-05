#include "PanWalkSubsystem.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "MoonCharacter.h"
#include "RadialGravityComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanWalk, Log, All);

namespace
{
	constexpr double Apollo11Lat = 0.67416;
	constexpr double Apollo11Lon = 23.47314;
	constexpr double MoonRadiusKm = 1737.4;
	constexpr double MinWaitSeconds = 3.0;
	constexpr double StableSeconds = 2.0;
	constexpr double TimeoutSeconds = 90.0;
	constexpr double FallThroughMeters = -1.0;
}

bool UPanWalkSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPanWalkSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPanWalkSubsystem, STATGROUP_Tickables);
}

void UPanWalkSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FParse::Param(Cmd, TEXT("PanWalk")))
	{
		return;
	}

	for (TActorIterator<ACesiumGeoreference> It(&InWorld); It; ++It) { Georeference = *It; break; }
	for (TActorIterator<ACesium3DTileset> It(&InWorld); It; ++It) { Tileset = *It; break; }
	if (!Georeference || !Tileset)
	{
		UE_LOG(LogPanWalk, Error, TEXT("Georeference ou tileset introuvable."));
		return;
	}

	FString Site = TEXT("origine");
	FParse::Value(Cmd, TEXT("PanWalkSite="), Site);
	FParse::Value(Cmd, TEXT("PanWalkKm="), WalkKm);
	FParse::Value(Cmd, TEXT("PanIdleSeconds="), IdleSeconds);
	FParse::Value(Cmd, TEXT("PanWalkSpeed="), WalkSpeed);
	SiteLat = Apollo11Lat;
	SiteLon = Apollo11Lon;
	if (Site == TEXT("antipodes"))
	{
		SiteLat = -Apollo11Lat;
		SiteLon = Apollo11Lon - 180.0;
	}
	else if (Site == TEXT("pole"))
	{
		SiteLat = 89.5;
		SiteLon = 0.0;
	}

	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	CsvPath = Dir / FString::Printf(TEXT("marche_%s.csv"), *Site);
	SummaryPath = Dir / FString::Printf(TEXT("marche_%s_resume.csv"), *Site);
	FFileHelper::SaveStringToFile(
		TEXT("t_s,phase,latitude,longitude,hauteur_sur_sol_m,vitesse_m_s,angle_verticale_deg,angle_gravite_deg,mode,distance_km\n"),
		*CsvPath);

	// Le personnage apparaît à 5 km d'altitude, mouvement coupé, le temps de charger le terrain.
	const FVector Spawn = LlhToUnreal(SiteLat, SiteLon, 5000.0);
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Character = InWorld.SpawnActor<AMoonCharacter>(AMoonCharacter::StaticClass(), Spawn,
		FRotationMatrix::MakeFromZX(UpAt(Spawn), EastAt(Spawn)).Rotator(), Params);
	if (!Character)
	{
		UE_LOG(LogPanWalk, Error, TEXT("Impossible de faire apparaître le personnage."));
		return;
	}
	Character->GetCharacterMovement()->DisableMovement();
	Character->GetCharacterMovement()->MaxWalkSpeed = WalkSpeed;

	if (APlayerController* PC = InWorld.GetFirstPlayerController())
	{
		if (APawn* Old = PC->GetPawn())
		{
			PC->UnPossess();
			Old->Destroy();
		}
		PC->Possess(Character);
	}

	bActive = true;
	Phase = EPhase::Preload;
	UE_LOG(LogPanWalk, Display, TEXT("Banc de marche : site %s, %.1f km, repos %.0f s, vitesse %.0f cm/s"), *Site, WalkKm, IdleSeconds, WalkSpeed);
}

FVector UPanWalkSubsystem::LlhToUnreal(double Latitude, double Longitude, double Height) const
{
	return Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Longitude, Latitude, Height));
}

FVector UPanWalkSubsystem::UnrealToLlh(const FVector& Location) const
{
	return Georeference->TransformUnrealPositionToLongitudeLatitudeHeight(Location);
}

FVector UPanWalkSubsystem::UpAt(const FVector& Location) const
{
	const FVector Center = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector::ZeroVector);
	return (Location - Center).GetSafeNormal();
}

FVector UPanWalkSubsystem::EastAt(const FVector& Location) const
{
	// Calcul dans le repère centré Lune (droitier), puis conversion vers Unreal (gaucher).
	const FVector Ecef = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Location);
	const FVector EastEcef = FVector::CrossProduct(FVector::UnitZ(), Ecef.GetSafeNormal()).GetSafeNormal();
	return Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(EastEcef).GetSafeNormal();
}

bool UPanWalkSubsystem::TraceGroundHeight(const FVector& Location, double& OutHeight) const
{
	const FVector Up = UpAt(Location);
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PanWalkTrace), true, Character);
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Location + Up * 2000000.0, Location - Up * 2000000.0, ECC_Visibility, Query))
	{
		return false;
	}
	OutHeight = UnrealToLlh(Hit.ImpactPoint).Z;
	return true;
}

double UPanWalkSubsystem::GreatCircleKm(const FVector& A, const FVector& B) const
{
	const double Lat1 = FMath::DegreesToRadians(A.Y), Lat2 = FMath::DegreesToRadians(B.Y);
	const double DLat = Lat2 - Lat1, DLon = FMath::DegreesToRadians(B.X - A.X);
	const double H = FMath::Square(FMath::Sin(DLat / 2)) + FMath::Cos(Lat1) * FMath::Cos(Lat2) * FMath::Square(FMath::Sin(DLon / 2));
	return 2.0 * MoonRadiusKm * FMath::Asin(FMath::Min(1.0, FMath::Sqrt(H)));
}

void UPanWalkSubsystem::Tick(float DeltaTime)
{
	if (!bActive || Phase == EPhase::Done || !Character)
	{
		return;
	}

	PhaseTime += DeltaTime;
	TotalTime += DeltaTime;
	StableTime = Tileset->GetLoadProgress() >= 99.99f ? StableTime + DeltaTime : 0.0;
	const bool bLoaded = PhaseTime >= MinWaitSeconds && StableTime >= StableSeconds;
	UCharacterMovementComponent* Move = Character->GetCharacterMovement();

	switch (Phase)
	{
	case EPhase::Preload:
		if (bLoaded || PhaseTime >= TimeoutSeconds)
		{
			double Ground = 0.0;
			if (!TraceGroundHeight(Character->GetActorLocation(), Ground))
			{
				Finish(TEXT("sol introuvable sous le point d'apparition"));
				return;
			}
			const double HalfHeightM = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() / 100.0;
			const FVector Start = LlhToUnreal(SiteLat, SiteLon, Ground + HalfHeightM + 0.5);
			Character->SetActorLocationAndRotation(Start, FRotationMatrix::MakeFromZX(UpAt(Start), EastAt(Start)).Rotator());
			Move->SetMovementMode(MOVE_Falling);
			UE_LOG(LogPanWalk, Display, TEXT("Sol à %.2f m : le personnage est posé à 0,5 m au-dessus."), Ground);
			Phase = EPhase::Land;
			PhaseTime = 0.0;
			StableTime = 0.0;
		}
		break;

	case EPhase::Land:
		if (Move->IsMovingOnGround() && bLoaded && PhaseTime >= 5.0)
		{
			IdleStartLocation = Character->GetActorLocation();
			{
				const URadialGravityComponent* G = Character->GetRadialGravity();
				const FVector OurCenter = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector::ZeroVector);
				UE_LOG(LogPanWalk, Display, TEXT("Diag : position %s ; centre (banc) %s ; centre (gravité) %s ; gravité CMC %s ; gravité composant %s ; origine georef %s"),
					*IdleStartLocation.ToString(), *OurCenter.ToString(), *G->GetMoonCenter().ToString(),
					*Move->GetGravityDirection().ToString(), *G->GetGravityDirection().ToString(),
					*Georeference->GetOriginLongitudeLatitudeHeight().ToString());
			}
			Phase = EPhase::Idle;
			PhaseTime = 0.0;
			UE_LOG(LogPanWalk, Display, TEXT("Posé : début du repos de %.0f s."), IdleSeconds);
		}
		else if (PhaseTime >= TimeoutSeconds)
		{
			Finish(TEXT("le personnage ne s'est jamais posé"));
			return;
		}
		break;

	case EPhase::Idle:
		if (PhaseTime >= IdleSeconds)
		{
			const double DriftMm = (Character->GetActorLocation() - IdleStartLocation).Length() * 10.0;
			IdleDriftMm = DriftMm;
			UE_LOG(LogPanWalk, Display, TEXT("P3 : dérive %.4f mm en %.0f s."), DriftMm, IdleSeconds);
			WalkStartLlh = UnrealToLlh(Character->GetActorLocation());
			Phase = EPhase::Walk;
			PhaseTime = 0.0;
		}
		break;

	case EPhase::Walk:
	{
		Character->AddMovementInput(EastAt(Character->GetActorLocation()), 1.0f);
		const double Km = GreatCircleKm(WalkStartLlh, UnrealToLlh(Character->GetActorLocation()));
		const double MaxSeconds = WalkKm * 100000.0 / WalkSpeed * 2.0 + 60.0;
		if (Km >= WalkKm)
		{
			Finish(FString::Printf(TEXT("%.2f km parcourus en %.0f s"), Km, PhaseTime));
			return;
		}
		if (PhaseTime >= MaxSeconds)
		{
			Finish(FString::Printf(TEXT("temps dépassé après %.2f km"), Km));
			return;
		}
		break;
	}

	default:
		break;
	}

	if (Phase == EPhase::Idle || Phase == EPhase::Walk)
	{
		if (Move->IsFalling())
		{
			FallingSeconds += DeltaTime;
		}
		SampleTimer += DeltaTime;
		if (SampleTimer >= 1.0)
		{
			SampleTimer = 0.0;
			Sample();
		}
	}
}

void UPanWalkSubsystem::Sample()
{
	const FVector Location = Character->GetActorLocation();
	const FVector Up = UpAt(Location);
	const FVector Llh = UnrealToLlh(Location);
	UCharacterMovementComponent* Move = Character->GetCharacterMovement();

	const double UpAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Character->GetActorUpVector(), Up), -1.0, 1.0)));
	const double GravityAngle = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Move->GetGravityDirection(), -Up), -1.0, 1.0)));
	MaxUpAngleDeg = FMath::Max(MaxUpAngleDeg, UpAngle);
	MaxGravityAngleDeg = FMath::Max(MaxGravityAngleDeg, GravityAngle);

	double Ground = 0.0;
	double AboveGround = 0.0;
	if (TraceGroundHeight(Location, Ground))
	{
		const double HalfHeightM = Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() / 100.0;
		AboveGround = Llh.Z - HalfHeightM - Ground;
		MinHeightAboveGroundM = FMath::Min(MinHeightAboveGroundM, AboveGround);
		if (AboveGround < FallThroughMeters)
		{
			++FallThroughCount;
		}
	}

	const double Km = Phase == EPhase::Walk ? GreatCircleKm(WalkStartLlh, Llh) : 0.0;
	Append(FString::Printf(TEXT("%.1f,%s,%.7f,%.7f,%.3f,%.2f,%.4f,%.6f,%s,%.3f\n"),
		TotalTime, Phase == EPhase::Walk ? TEXT("marche") : TEXT("repos"), Llh.Y, Llh.X, AboveGround,
		Character->GetVelocity().Length() / 100.0, UpAngle, GravityAngle,
		Move->IsMovingOnGround() ? TEXT("sol") : (Move->IsFalling() ? TEXT("chute") : TEXT("autre")), Km));
}

void UPanWalkSubsystem::Append(const FString& Line) const
{
	FFileHelper::SaveStringToFile(Line, *CsvPath, FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);
}

void UPanWalkSubsystem::Finish(const FString& Reason)
{
	Phase = EPhase::Done;
	bActive = false;
	const FString Summary = FString::Printf(
		TEXT("critere,valeur,unite\nfin,%s,\nP3_derive_au_repos,%.4f,mm sur %.0f s\nM1_angle_verticale_max,%.4f,deg\nM1_angle_gravite_max,%.6f,deg\nM2_hauteur_min_sur_sol,%.3f,m\nM2_echantillons_sous_le_sol,%d,\nM2_temps_en_chute,%.1f,s\n"),
		*Reason, IdleDriftMm, IdleSeconds, MaxUpAngleDeg, MaxGravityAngleDeg,
		MinHeightAboveGroundM == TNumericLimits<double>::Max() ? -9999.0 : MinHeightAboveGroundM,
		FallThroughCount, FallingSeconds);
	FFileHelper::SaveStringToFile(Summary, *SummaryPath);
	UE_LOG(LogPanWalk, Display, TEXT("Banc de marche terminé : %s"), *Reason);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
}
