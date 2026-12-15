#include "PanNetBenchSubsystem.h"
#include "Contracts/PanContracts.h"
#include "Materials/MaterialParameterCollection.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Depot/PanDepotActor.h"
#include "Slice/PanEra0Subsystem.h"
#include "Economy/PanEconomyAuthority.h"
#include "CleaningTools/PanCleaningToolComponent.h"
#include "CleaningTools/PanPlayerTools.h"
#include "UI/PanVisorHUD.h"
#include "DynamicRHI.h"
#include "RenderTimer.h"
#include <algorithm>
#include "UI/PanVisorModel.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerState.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "MoonCharacter.h"
#include "PanDrivable.h"
#include "PanMoon.h"
#include "PanPlayerController.h"
#include "Cleaning/PanCleaningNet.h"
#include "UnrealClient.h"
#include "Hub/PanHubActor.h"
#include "Heritage/PanHeritageSiteActor.h"
#include "Map/PanMapComponent.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanNet, Log, All);

namespace
{
	constexpr double SiteLat = 0.67416;
	constexpr double SiteLon = 23.47314;
	constexpr double AntiLat = -0.67416;
	constexpr double AntiLon = 23.47314 - 180.0;
	constexpr double RadiusM = 1737400.0;

	double LonOffsetDeg(double Meters, double LatDeg)
	{
		return Meters / (RadiusM * FMath::Cos(FMath::DegreesToRadians(LatDeg))) * 180.0 / PI;
	}
}

bool UPanNetBenchSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UPanNetBenchSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPanNetBenchSubsystem, STATGROUP_Tickables);
}

void UPanNetBenchSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const TCHAR* Cmd = FCommandLine::Get();
	if (!FParse::Param(Cmd, TEXT("PanNet")))
	{
		return;
	}
	for (TActorIterator<ACesiumGeoreference> It(&InWorld); It; ++It)
	{
		if (It->ActorHasTag(TEXT("DEFAULT_GEOREFERENCE"))) { Georeference = *It; break; }
	}
	for (TActorIterator<ACesium3DTileset> It(&InWorld); It; ++It) { Tileset = *It; break; }
	if (!Georeference || !Tileset)
	{
		// Carte d'entrée du client avant la connexion : rien à faire ici.
		return;
	}
	FString Role = TEXT("A");
	FParse::Value(Cmd, TEXT("PanNetRole="), Role);
	bIsA = Role.Equals(TEXT("A"), ESearchCase::IgnoreCase);
	RoleName = Role.ToUpper();
	RoleIndex = FMath::Clamp(int32(RoleName.Len() > 0 ? RoleName[0] - TEXT('A') : 0), 0, 3);
	FParse::Value(Cmd, TEXT("PanNetScenario="), Scenario);
	FParse::Value(Cmd, TEXT("PanNetHold="), HoldSeconds);
	FParse::Value(Cmd, TEXT("PanNetWalkKm="), WalkKm);
	FParse::Value(Cmd, TEXT("PanNetSpeed="), SpeedMs);
	FParse::Value(Cmd, TEXT("PanNetDuration="), DurationSeconds);

	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements"));
	IFileManager::Get().MakeDirectory(*Dir, true);
	CsvPath = Dir / FString::Printf(TEXT("net_%s_%s.csv"), *Scenario, *Role);
	GridPath = Dir / FString::Printf(TEXT("net_%s_%s_sol.csv"), *Scenario, *Role);
	FFileHelper::SaveStringToFile(TEXT("utc_ms,role,phase,joueur,est_moi,lat,lon,h_m,x_m,y_m,z_m,sol_local_h_m,au_dessus_sol_m,mode,vitesse_ms,attente_sol,octets_recus_s,octets_envoyes_s,ping_ms,sol_objet\n"), *CsvPath);
	FFileHelper::SaveStringToFile(TEXT("utc_ms,role,repere,i,j,lat,lon,sol_h_m,touche\n"), *GridPath);
	bActive = true;
	UE_LOG(LogPanNet, Display, TEXT("Banc réseau : rôle %s, scénario %s, %s"), *Role, *Scenario, *CsvPath);
}

void UPanNetBenchSubsystem::Enter(EPhase NewPhase)
{
	Phase = NewPhase;
	PhaseTime = 0.0;
}

FVector UPanNetBenchSubsystem::GroundLlhOr(const FVector& Location, bool& bHit) const
{
	FVector Ground, Normal;
	bHit = FPanMoon::TraceGround(GetWorld(), Georeference, Location, Ground, Normal);
	return bHit ? FPanMoon::UnrealToLlh(Georeference, Ground) : FVector(0, 0, TNumericLimits<double>::Lowest());
}

void UPanNetBenchSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	TotalTime += DeltaTime;
	PhaseTime += DeltaTime;
	APanPlayerController* PC = Cast<APanPlayerController>(World->GetFirstPlayerController());
	AMoonCharacter* Me = PC ? Cast<AMoonCharacter>(PC->GetPawn()) : nullptr;

	if (TotalTime > DurationSeconds && Phase != EPhase::Done)
	{
		Finish(TEXT("durée écoulée"));
		return;
	}

	// Autres personnages (pour R6 : apparition et disparition chez soi).
	int32 Others = 0;
	for (TActorIterator<AMoonCharacter> It(World); It; ++It)
	{
		if (*It != Me) { ++Others; }
	}
	if (Others > 0 && OtherSeenAt < 0.0 && VisitStartedAt >= 0.0) { OtherSeenAt = TotalTime; }
	if (Others == 0 && OtherSeenAt >= 0.0 && LeaveStartedAt >= 0.0 && OtherLostAt < 0.0) { OtherLostAt = TotalTime; }

	switch (Phase)
	{
	case EPhase::Connect:
	{
		StableTime = Tileset->GetLoadProgress() >= 99.99f ? StableTime + DeltaTime : 0.0;
		const bool bConnected = bIsA || (PC && PC->PlayerState && World->GetNetMode() == NM_Client);
		if (PC && PC->GetPawn() && bConnected && StableTime > 2.0)
		{
			Enter(EPhase::Place);
		}
		break;
	}
	case EPhase::Place:
	{
		double Lat = SiteLat, Lon = SiteLon;
		if (bIsA)
		{
			if (Scenario == TEXT("R5")) { Lat = AntiLat; Lon = AntiLon; }
			// C : hors de la zone patrimoniale (75 m autour du module), où les outils se coupent.
			if (Scenario == TEXT("C")) { Lon = SiteLon + LonOffsetDeg(100.0, SiteLat); }
			// S : partie solo de l'ère 0 (E0-12), depuis le point de départ des joueurs.
			if (Scenario == TEXT("S") || Scenario == TEXT("F") || Scenario == TEXT("P") || Scenario == TEXT("H") || Scenario == TEXT("G") || Scenario == TEXT("J")) { Lat = FPanMoon::StartLat; Lon = FPanMoon::StartLon; }
		}
		else
		{
			if (Scenario == TEXT("R1")) { Lon = SiteLon + LonOffsetDeg(3.0, SiteLat); }
			// C : 3 m au nord de l'hôte, pour que les deux bandes parallèles ne se croisent pas (sinon le
			// client bute sur l'hôte arrêté au bout de sa bande).
			else if (Scenario == TEXT("C")) { Lon = SiteLon + LonOffsetDeg(100.0, SiteLat); Lat = SiteLat + FMath::RadiansToDegrees(3.0 / Pan::Contracts::kMoonRadiusM); }
			else if (Scenario == TEXT("R2") || Scenario == TEXT("R4") || Scenario == TEXT("R6") || Scenario == TEXT("R9")) { Lat = AntiLat; Lon = AntiLon; }
		}
		if (Scenario == TEXT("E"))
		{
			// E : empreintes de pas ; A marche depuis le départ, les autres regardent 4 m plus au nord.
			Lat = FPanMoon::StartLat + FMath::RadiansToDegrees(4.0 * RoleIndex / Pan::Contracts::kMoonRadiusM);
			Lon = FPanMoon::StartLon;
		}
		if (Scenario == TEXT("J"))
		{
			// J : partie automatique ; tout le monde part du chantier, 3 m au nord l'un de l'autre.
			Lat = FPanMoon::StartLat + FMath::RadiansToDegrees(3.0 * RoleIndex / Pan::Contracts::kMoonRadiusM);
			Lon = FPanMoon::StartLon;
		}
		if (Scenario == TEXT("Q") || Scenario == TEXT("V"))
		{
			// Q : quatre joueurs côte à côte, 3 m au nord l'un de l'autre, hors de la zone patrimoniale.
			Lon = SiteLon + LonOffsetDeg(100.0, SiteLat);
			Lat = SiteLat + FMath::RadiansToDegrees(3.0 * RoleIndex / Pan::Contracts::kMoonRadiusM);
		}
		// -PanNetNordM=m : départ décalé de m mètres vers le nord (la bande du scénario C passe sinon
		// par le socle du dépôt, à 48 m à l'est du départ de l'hôte).
		double NorthM = 0.0;
		if (FParse::Value(FCommandLine::Get(), TEXT("PanNetNordM="), NorthM)) { Lat += FMath::RadiansToDegrees(NorthM / Pan::Contracts::kMoonRadiusM); }
		PC->TeleportOnFoot(Lat, Lon);
		UE_LOG(LogPanNet, Display, TEXT("Placement en %.5f, %.5f"), Lat, Lon);
		Enter(EPhase::Ground);
		break;
	}
	case EPhase::Ground:
		if (Me && !Me->IsWaitingForGround() && PhaseTime > 0.5)
		{
			UE_LOG(LogPanNet, Display, TEXT("Au sol après %.1f s d'attente"), Me->GetLastGroundWaitSeconds());
			Append(CsvPath, FString::Printf(TEXT("%lld,%s,evenement,sol_pret,%.2f,,,,,,,,,,,,,,\n"),
				FDateTime::UtcNow().ToUnixTimestamp() * 1000 + FDateTime::UtcNow().GetMillisecond(), *RoleName, Me->GetLastGroundWaitSeconds()));
			Enter(EPhase::Hold);
		}
		break;
	case EPhase::Hold:
		if (Me && !bGridDone && PhaseTime > 10.0)
		{
			// R3 : hauteur du sol sous B, vue par chaque machine, aux mêmes 100 points.
			for (TActorIterator<AMoonCharacter> It(World); It; ++It)
			{
				const bool bIsMine = (*It == Me);
				const bool bIsB = bIsA ? !bIsMine : bIsMine;
				if (bIsB && !bGridDone)
				{
					SampleGrid(It->GetActorLocation(), TEXT("B"));
					bGridDone = true;
				}
			}
		}
		if (Scenario == TEXT("S") && PhaseTime > HoldSeconds && Me)
		{
			WalkStart = Me->GetActorLocation();
			PC->bBenchClean = true;
			Me->SetBenchPitch(-25.f);
			Enter(EPhase::Walk);
			break;
		}
		if (Scenario == TEXT("H") && PhaseTime > HoldSeconds && Me)
		{
			// H : hub de l'ère 0 (vague 3) : QG, achat au mur, capsule, fusée, carte, visière ; captures.
			SessionStartedAt = TotalTime;
			SessionStep = 0;
			SessionStepAt = TotalTime;
			Enter(EPhase::Visit);
			break;
		}
		if (Scenario == TEXT("G") && PhaseTime > HoldSeconds && Me)
		{
			// G : équipement du joueur (PR 33) : bottes, saut, amortisseurs, lampe, mesurés avant et après achat.
			SessionStartedAt = TotalTime;
			SessionStep = 0;
			SessionStepAt = TotalTime;
			Enter(EPhase::Visit);
			break;
		}
		if (Scenario == TEXT("P") && PhaseTime > HoldSeconds && Me)
		{
			// P : session de la brosse au premier achat (critère 8 du POC), en solo sur la tranche.
			FeelBaseFwd = Me->GetActorForwardVector();
			PC->bBenchClean = true;
			SessionStartedAt = TotalTime;
			Enter(EPhase::Visit);
			break;
		}
		if ((Scenario == TEXT("Q") || Scenario == TEXT("V")) && PhaseTime > HoldSeconds && Me)
		{
			// Q : chacun frotte sur place (même geste que F), puis attend la fin.
			FeelBaseFwd = Me->GetActorForwardVector();
			PC->bBenchClean = true;
			Enter(EPhase::Visit);
			break;
		}
		if ((Scenario == TEXT("F") || Scenario == TEXT("E")) && PhaseTime > HoldSeconds && Me)
		{
			// F : debout, regard vers le sol devant soi, la brosse frotte le même rang (passages répétés).
			// Le soleil vient de côté (60° du dos) : l'ombre du personnage ne couvre pas le rang, et les
			// parois du sillon prennent la lumière rasante d'un côté et font ombre de l'autre.
			if (UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Regolith/MPC_Lune.MPC_Lune")))
			{
				const FLinearColor Sun = UKismetMaterialLibrary::GetVectorParameterValue(World, MPC, TEXT("SunDirection"));
				const FVector Up = -Me->GetGravityDirection();
				const FVector SunH = FVector::VectorPlaneProject(FVector(Sun.R, Sun.G, Sun.B), Up).GetSafeNormal();
				if (!SunH.IsNearlyZero())
				{
					const FVector Fwd = (-SunH).RotateAngleAxis(60.f, Up);
					Me->PanSetHeading(Fwd);
					FeelBaseFwd = Fwd;
					const FRotator Turned = FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator();
					Me->SetActorRotation(Turned);
					PC->SetControlRotation(Turned);
					UE_LOG(LogPanNet, Display, TEXT("Creusé : soleil à %.1f° au-dessus de l'horizon"), FMath::RadiansToDegrees(FMath::Asin(FVector::DotProduct(FVector(Sun.R, Sun.G, Sun.B).GetSafeNormal(), Up))));
				}
			}
			PC->bBenchClean = true;
			Me->SetBenchPitch(-55.f);
			Enter(EPhase::Visit);
			break;
		}
		if (Scenario == TEXT("C") && PhaseTime > HoldSeconds && Me)
		{
			WalkStart = Me->GetActorLocation();
			PC->bBenchClean = true;
			Enter(EPhase::Walk);
			break;
		}
		if (Scenario == TEXT("J") && PhaseTime > HoldSeconds && Me)
		{
			SessionStartedAt = TotalTime;
			SessionTrips = 0;
			Bot = FBotState();
			Enter(EPhase::Visit);
			break;
		}
		if ((!bIsA || Scenario == TEXT("W")) && PhaseTime > HoldSeconds)
		{
			// W : marche en solo de l'hôte au site (franchissement des échanges de patch).
			if (Scenario == TEXT("R2") || Scenario == TEXT("R4") || Scenario == TEXT("R9") || Scenario == TEXT("W"))
			{
				WalkStart = Me ? Me->GetActorLocation() : FVector::ZeroVector;
				Enter(EPhase::Walk);
			}
			else if (Scenario == TEXT("R6"))
			{
				PC->TeleportOnFoot(SiteLat, SiteLon + LonOffsetDeg(5.0, SiteLat));
				VisitStartedAt = TotalTime;
				Enter(EPhase::Visit);
			}
		}
		break;
	case EPhase::Walk:
		if (Me)
		{
			// Nettoyage en marchant : bilan toutes les 10 s (correctif de résidence E0-1 : au-delà de 160 m
			// du départ, les tuiles doivent se charger pour que les passages comptent encore).
			if (PC->bBenchClean && FMath::Fmod(PhaseTime, 10.0) < DeltaTime && PhaseTime > 1.0)
			{
				const APanCleaningNet* WalkNet = APanCleaningNet::Get(World);
				const FVector Llh = FPanMoon::UnrealToLlh(Georeference, Me->GetActorLocation());
				const UCharacterMovementComponent* Move = Me->GetCharacterMovement();
				// Ce qui est devant le pion (balayage de sa capsule sur 1 m), pour un arrêt inexpliqué.
				FString Ahead = TEXT("rien");
				{
					FHitResult Hit;
					const FVector From = Me->GetActorLocation();
					const FVector To = From + Me->GetActorForwardVector() * 100.0;
					FCollisionQueryParams Q(SCENE_QUERY_STAT(PanBenchAhead), false, Me);
					if (World->SweepSingleByChannel(Hit, From, To, Me->GetActorQuat(), ECC_Pawn,
						FCollisionShape::MakeCapsule(Me->GetSimpleCollisionRadius(), Me->GetSimpleCollisionHalfHeight() * 0.9f), Q))
					{
						Ahead = FString::Printf(TEXT("%s (%s) à %.0f cm, normale·haut %.2f"), Hit.GetActor() ? *Hit.GetActor()->GetName() : TEXT("?"),
							Hit.GetComponent() ? *Hit.GetComponent()->GetName() : TEXT("?"), Hit.Distance, FVector::DotProduct(Hit.ImpactNormal, -Me->GetGravityDirection()));
					}
				}
				UE_LOG(LogPanNet, Display, TEXT("Marche : %.0f m du départ, nettoyé %.3f m² ; lat %.6f lon %.6f h %.1f m, vitesse %.2f m/s, mode %d, attente du sol %d ; devant : %s"),
					(Me->GetActorLocation() - WalkStart).Length() / 100.0, WalkNet ? WalkNet->GetTotalCleanedCm2() / 10000.0 : -1.0,
					Llh.Y, Llh.X, Llh.Z, Me->GetVelocity().Length() / 100.0, Move ? int32(Move->MovementMode) : -1, Me->IsWaitingForGround() ? 1 : 0, *Ahead);
			}
			Me->BenchSpeedOverride = SpeedMs * 100.0;
			FPanInput Input;
			Input.Move.Y = 1.0;
			Me->PanApplyInput(Input, DeltaTime);
			if (Scenario == TEXT("S") && (Me->GetActorLocation() - WalkStart).Length() / 100000.0 >= WalkKm)
			{
				Me->BenchSpeedOverride = 0.f; // on brosse encore pendant la première capture
				Enter(EPhase::Visit);
				break;
			}
			if (Scenario == TEXT("C") && (Me->GetActorLocation() - WalkStart).Length() / 100000.0 >= WalkKm)
			{
				// Fin du passage : demi-tour, regard vers le sol nettoyé, capture.
				PC->bBenchClean = false;
				Me->BenchSpeedOverride = 0.f;
				Me->PanSetHeading(-Me->PanHeading());
				const FRotator Turned = FRotationMatrix::MakeFromXZ(-Me->GetActorForwardVector(), Me->GetActorUpVector()).Rotator();
				Me->SetActorRotation(Turned);
				PC->SetControlRotation(Turned); // sinon le contrôleur remet le regard dans l'axe de la marche (client)
				Me->SetBenchPitch(-25.f);
				Enter(EPhase::Visit);
				break;
			}
			if ((Me->GetActorLocation() - WalkStart).Length() / 100000.0 >= WalkKm)
			{
				Me->BenchSpeedOverride = 0.f;
				Enter(EPhase::Done);
				Finish(TEXT("marche terminée"));
			}
		}
		break;
	case EPhase::Visit:
		if (Scenario == TEXT("V"))
		{
			// Performances (critère 7 du POC) : les clients frottent sans fin ; l'hôte attend les trois
			// autres joueurs, se tourne vers eux (regard à -10°, horizon dans le champ), laisse 10 s se
			// poser, puis mesure 60 s de trames : i/s moyen, 1 % le plus lent, temps GPU et fils.
			if (Me && !bIsA)
			{
				FeelClock += DeltaTime;
				const double Tri = FMath::Fmod(FeelClock, 1.6) / 0.8;
				const double Yaw = Tri < 1.0 ? -7.0 + 14.0 * Tri : 7.0 - 14.0 * (Tri - 1.0);
				const FVector Up = -Me->GetGravityDirection();
				const FVector Fwd = FVector::VectorPlaneProject(FeelBaseFwd, Up).GetSafeNormal().RotateAngleAxis(float(Yaw), Up);
				Me->PanSetHeading(Fwd);
				Me->SetActorRotation(FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator());
				PC->SetControlRotation(FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator());
				Me->SetBenchPitch(-55.f);
				break;
			}
			if (!Me) break;
			if (PerfPhase == 0)
			{
				PC->bBenchClean = false;
				if (Others >= 3)
				{
					// Regard vers les trois autres (au nord, à 3, 6 et 9 m), un peu de biais : ils sont dans le champ.
					const FVector Up = -Me->GetGravityDirection();
					FVector Sum = FVector::ZeroVector;
					for (TActorIterator<AMoonCharacter> It(World); It; ++It) { if (*It != Me) Sum += It->GetActorLocation(); }
					const FVector ToOthers = FVector::VectorPlaneProject(Sum / 3.0 - Me->GetActorLocation(), Up).GetSafeNormal();
					const FVector Fwd = ToOthers.RotateAngleAxis(25.f, Up);
					Me->PanSetHeading(Fwd);
					Me->SetActorRotation(FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator());
					PC->SetControlRotation(FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator());
					Me->SetBenchPitch(-10.f);
					PerfPhase = 1;
					PerfAt = TotalTime;
					UE_LOG(LogPanNet, Display, TEXT("Perf : 4 joueurs vus, mesure dans 10 s"));
				}
			}
			else if (PerfPhase == 1 && TotalTime - PerfAt > 10.0)
			{
				PerfPhase = 2;
				PerfAt = TotalTime;
				PerfFrames.Reset();
				PerfGpuMs.Reset();
				PerfGameMs.Reset();
				PerfRenderMs.Reset();
				FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / TEXT("perf_vue.png")), true, false);
			}
			else if (PerfPhase == 2)
			{
				PerfFrames.Add(DeltaTime * 1000.f);
				PerfGpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0)));
				PerfGameMs.Add(FPlatformTime::ToMilliseconds(GGameThreadTime));
				PerfRenderMs.Add(FPlatformTime::ToMilliseconds(GRenderThreadTime));
				if (TotalTime - PerfAt > 60.0)
				{
					auto Mean = [](const TArray<float>& A) { double S = 0; for (float V : A) S += V; return A.Num() ? S / A.Num() : 0.0; };
					TArray<float> Sorted = PerfFrames;
					Sorted.Sort();
					const float P99 = Sorted.Num() ? Sorted[FMath::Min(Sorted.Num() - 1, int32(Sorted.Num() * 0.99))] : 0.f;
					const double MeanMs = Mean(PerfFrames);
					const FIntPoint Size = World->GetGameViewport() && World->GetGameViewport()->Viewport ? World->GetGameViewport()->Viewport->GetSizeXY() : FIntPoint(0, 0);
					UE_LOG(LogPanNet, Display, TEXT("Perf (%dx%d, %d joueurs, %d trames) : %.1f i/s en moyenne (%.2f ms), 1 %% le plus lent %.1f i/s (%.2f ms), GPU %.2f ms, jeu %.2f ms, rendu %.2f ms"),
						Size.X, Size.Y, Others + 1, PerfFrames.Num(), MeanMs > 0 ? 1000.0 / MeanMs : 0.0, MeanMs, P99 > 0 ? 1000.0 / P99 : 0.0, P99,
						Mean(PerfGpuMs), Mean(PerfGameMs), Mean(PerfRenderMs));
					Append(CsvPath, FString::Printf(TEXT("%lld,%s,evenement,perf,%.1f,p99_ms=%.2f,gpu_ms=%.2f,jeu_ms=%.2f,rendu_ms=%.2f,%dx%d,%d,,,,,,,,,\n"),
						FDateTime::UtcNow().ToUnixTimestamp() * 1000, *RoleName, MeanMs > 0 ? 1000.0 / MeanMs : 0.0, P99, Mean(PerfGpuMs), Mean(PerfGameMs), Mean(PerfRenderMs), Size.X, Size.Y, Others + 1));
					PerfPhase = 3;
					Finish(TEXT("mesure de performances terminée"));
				}
			}
			break;
		}
		if (Scenario == TEXT("H"))
		{
			TickHubScenario(PC, Me, DeltaTime);
			break;
		}
		if (Scenario == TEXT("G"))
		{
			TickGearScenario(PC, Me, DeltaTime);
			break;
		}
		if (Scenario == TEXT("J"))
		{
			TickBotScenario(PC, Me, DeltaTime);
			break;
		}
		if (Scenario == TEXT("P"))
		{
			// Brosse : frotte au regard (±7°) en avançant de 5 mm/s (chaque point reçoit ~4 passages) ;
			// réserve pleine -> dépôt (vente), retour sur du sol sale ; dès 15 Crédits Albédo -> Matrice,
			// achat de la balayette, on l'équipe et on balaie 10 s.
			UPanCleaningToolComponent* Tools = Me ? Me->GetTools() : nullptr;
			const UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
			const Pan::Economy::EconomyAuthority* Eco = Era0 ? Era0->GetEconomy() : nullptr;
			APanVisorHUD* Visor = Cast<APanVisorHUD>(PC->GetHUD());
			const int64 Credits = Eco ? int64(Eco->GetWallet().Balances.Values[0]) : 0;
			if (!Tools || !Me) break;
			auto Report = [&](const TCHAR* What)
			{
				const APanCleaningNet* Net = APanCleaningNet::Get(World);
				UE_LOG(LogPanNet, Display, TEXT("Session (%.0f s) : %s ; outil %d, réserve %lld / %lld g, nettoyé %.3f m², %lld CA"), TotalTime - SessionStartedAt, What,
					int32(Tools->GetEquippedTool()), Tools->GetReserveG(), Tools->GetReserveCapacityG(), Net ? Net->GetTotalCleanedCm2() / 10000.0 : -1.0, Credits);
			};
			if (SessionStep == 0)  // brosser
			{
				if (PC->bBenchClean)
				{
					FeelClock += DeltaTime;
					const double Tri = FMath::Fmod(FeelClock, 1.6) / 0.8;
					const double Yaw = Tri < 1.0 ? -7.0 + 14.0 * Tri : 7.0 - 14.0 * (Tri - 1.0);
					const FVector Up = -Me->GetGravityDirection();
					const FVector Fwd = FVector::VectorPlaneProject(FeelBaseFwd, Up).GetSafeNormal().RotateAngleAxis(float(Yaw), Up);
					Me->PanSetHeading(Fwd);
					const FRotator Turned = FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator();
					Me->SetActorRotation(Turned);
					PC->SetControlRotation(Turned);
					Me->SetBenchPitch(-55.f);
					Me->BenchSpeedOverride = 0.5f;
					FPanInput Input;
					Input.Move.Y = 1.0;
					Me->PanApplyInput(Input, DeltaTime);
				}
				if (FMath::Fmod(TotalTime - SessionStartedAt, 30.0) < DeltaTime) { Report(TEXT("brosse")); }
				if (Tools->GetReserveG() >= Tools->GetReserveCapacityG() && Tools->GetReserveCapacityG() > 0)
				{
					PC->bBenchClean = false;
					Me->BenchSpeedOverride = 0.f;
					Report(TEXT("réserve pleine, au dépôt"));
					PC->TeleportOnFoot(SiteLat, SiteLon + LonOffsetDeg(147.0, SiteLat));
					SessionStep = 1;
					SessionStepAt = TotalTime;
				}
			}
			else if (SessionStep == 1 && TotalTime - SessionStepAt > 8.0 && !Me->IsWaitingForGround())  // vendre
			{
				Me->SetBenchPitch(5.f);
				const bool bOk = Tools->Interact();
				Report(bOk ? TEXT("dépôt accepté") : TEXT("dépôt HORS DE PORTÉE"));
				SessionStep = 2;
				SessionStepAt = TotalTime;
				++SessionTrips;
			}
			else if (SessionStep == 2 && TotalTime - SessionStepAt > 2.0)  // retour ou achat
			{
				Report(TEXT("après la vente"));
				if (Credits >= 15 && Visor)
				{
					if (!Visor->GetModel() || !Visor->GetModel()->IsMatrixOpen()) { Visor->ToggleMatrix(); }
					SessionStep = 3;
					SessionStepAt = TotalTime;
				}
				else
				{
					// Sol sale : 3 m plus au nord à chaque aller-retour.
					PC->TeleportOnFoot(FPanMoon::StartLat + FMath::RadiansToDegrees(3.0 * SessionTrips / Pan::Contracts::kMoonRadiusM), FPanMoon::StartLon);
					SessionStep = 4;
					SessionStepAt = TotalTime;
				}
			}
			else if (SessionStep == 4 && TotalTime - SessionStepAt > 6.0 && !Me->IsWaitingForGround())
			{
				FeelBaseFwd = Me->GetActorForwardVector();
				PC->bBenchClean = true;
				SessionStep = 0;
			}
			else if (SessionStep == 3 && TotalTime - SessionStepAt > 1.0)  // acheter dans la Matrice
			{
				Visor->BenchBuy();
				FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / TEXT("session_achat.png")), true, false);
				Report(TEXT("achat demandé"));
				SessionStep = 5;
				SessionStepAt = TotalTime;
			}
			else if (SessionStep == 5 && TotalTime - SessionStepAt > 2.0)  // équiper et balayer
			{
				Visor->BenchEquip(2);
				if (Visor->GetModel() && Visor->GetModel()->IsMatrixOpen()) { Visor->ToggleMatrix(); }
				Report(Tools->GetEquippedTool() == 2 ? TEXT("balayette équipée") : TEXT("balayette PAS équipée"));
				FeelBaseFwd = Me->GetActorForwardVector();
				FeelClock = 0.0;
				PC->bBenchClean = true;
				SessionStep = 6;
				SessionStepAt = TotalTime;
			}
			else if (SessionStep == 6)
			{
				FeelClock += DeltaTime;
				const double Tri = FMath::Fmod(FeelClock, 1.6) / 0.8;
				const double Yaw = Tri < 1.0 ? -15.0 + 30.0 * Tri : 15.0 - 30.0 * (Tri - 1.0);
				const FVector Up = -Me->GetGravityDirection();
				const FVector Fwd = FVector::VectorPlaneProject(FeelBaseFwd, Up).GetSafeNormal().RotateAngleAxis(float(Yaw), Up);
				Me->PanSetHeading(Fwd);
				Me->SetActorRotation(FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator());
				PC->SetControlRotation(FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator());
				Me->SetBenchPitch(-45.f);
				if (TotalTime - SessionStepAt > 10.0)
				{
					PC->bBenchClean = false;
					FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / TEXT("session_balayette.png")), true, false);
					Report(TEXT("fin, après 10 s de balayette"));
					SessionStep = 7;
					SessionStepAt = TotalTime;
				}
			}
			else if (SessionStep == 7 && TotalTime - SessionStepAt > 1.0)
			{
				Finish(TEXT("session terminée sans plantage"));
			}
			break;
		}
		if (Scenario == TEXT("Q"))
		{
			// 8 allers ou retours de ±7° (0,8 s chacun) : chaque point du rang reçoit au moins 4 passages.
			if (Me && PC->bBenchClean)
			{
				FeelClock += DeltaTime;
				const double Tri = FMath::Fmod(FeelClock, 1.6) / 0.8;
				const double Yaw = Tri < 1.0 ? -7.0 + 14.0 * Tri : 7.0 - 14.0 * (Tri - 1.0);
				const FVector Up = -Me->GetGravityDirection();
				const FVector Fwd = FVector::VectorPlaneProject(FeelBaseFwd, Up).GetSafeNormal().RotateAngleAxis(float(Yaw), Up);
				Me->PanSetHeading(Fwd);
				const FRotator Turned = FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator();
				Me->SetActorRotation(Turned);
				PC->SetControlRotation(Turned);
				Me->SetBenchPitch(-55.f);
				if (FeelClock >= 8 * 0.8)
				{
					PC->bBenchClean = false;
					const APanCleaningNet* Net = APanCleaningNet::Get(World);
					UE_LOG(LogPanNet, Display, TEXT("Quatre : %s a fini de frotter, total d'équipe vu ici %.4f m²"), *RoleName, Net ? Net->GetTotalCleanedCm2() / 10000.0 : -1.0);
				}
			}
			// Sol : la même grille (100 points autour d'un point fixe) relevée sur chaque machine.
			if (!bGridDone && PhaseTime > 15.0)
			{
				SampleGrid(FPanMoon::LlhToUnreal(Georeference, SiteLat, SiteLon + LonOffsetDeg(100.0, SiteLat), 600.0), TEXT("Q"));
				bGridDone = true;
			}
			break;
		}
		if (Scenario == TEXT("E"))
		{
			// Empreintes de pas (PR 17) : A marche 7 s à 1,2 m/s sans brosser, se retourne, capture la
			// trace, la brosse 4 s, capture encore. Les autres journalisent ce qu'ils ont reçu.
			APanCleaningNet* Net = APanCleaningNet::Get(World);
			auto LogPrints = [&](const TCHAR* What)
			{
				if (!Net) return;
				const FPanFootprintStats S = Net->GetFootprintStats();
				UE_LOG(LogPanNet, Display, TEXT("Empreintes (%s) : %d empreintes, %d décalques, TickFootprints %.3f ms en moyenne, %.3f ms au plus (%lld trames) ; %d tuiles proches, %d avec empreintes, %d placées, la plus proche à %.1f m ; %lld passages, %lld effacées, %lld tuiles reçues, empreinte %016llx"),
					What, S.Prints, S.Decals, S.Frames ? S.TotalMs / double(S.Frames) : 0.0, S.MaxMs, S.Frames, S.Tiles, S.TilesWithPrints, S.Framed, S.NearestM, S.Strokes, S.Erased, S.TilesImported, S.Hash);
			};
			auto ShotE = [&](const TCHAR* Name)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / Name), false, false);
				UE_LOG(LogPanNet, Display, TEXT("Empreintes : capture %s"), Name);
			};
			if (!Me) break;
			if (!bIsA)
			{
				PC->bBenchClean = false;
				FeelClock += DeltaTime;
				if (FeelClock >= 2.0) { FeelClock = 0.0; LogPrints(TEXT("client")); }
				break;
			}
			const FVector Up = -Me->GetGravityDirection();
			const FVector Base = FVector::VectorPlaneProject(FeelBaseFwd, Up).GetSafeNormal();
			auto Face = [&](const FVector& Fwd, float Pitch)
			{
				Me->PanSetHeading(Fwd);
				const FRotator R = FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator();
				Me->SetActorRotation(R);
				PC->SetControlRotation(R);
				Me->SetBenchPitch(Pitch);
			};
			const double T = PhaseTime;
			auto Crossed = [&](double At) { return T >= At && T - DeltaTime < At; };
			// -PanEmpreintesBrosse=s : durée du brossage sur l'empreinte (20 s : 4 passages partout sur la semelle).
			double BrushS = 20.0;
			FParse::Value(FCommandLine::Get(), TEXT("PanEmpreintesBrosse="), BrushS);
			const double BrushEnd = 9.0 + BrushS;
			if (T >= 9.0 && T < BrushEnd && FMath::Fmod(T - 9.0, 4.0) < DeltaTime && T - 9.0 > 1.0) { LogPrints(TEXT("pendant le brossage")); }
			if (T < 7.0)
			{
				if (!bFootLoadDone && Net)
				{
					bFootLoadDone = true;
					int32 Load = 0;
					if (FParse::Value(FCommandLine::Get(), TEXT("PanEmpreintesCharge="), Load) && Load > 0)
					{
						UE_LOG(LogPanNet, Display, TEXT("Empreintes : %d empreintes de charge posées à moins de 20 m"), Net->InjectTestFootprints(Load, 20.0));
					}
				}
				// Mesure à partir de 1 s : sans la première mise en place des décalques (chargement du matériau,
				// création des composants), une seule fois par partie.
				if (Crossed(1.0) && Net) { Net->ResetFootprintTiming(); }
				PC->bBenchClean = false;
				Face(Base, -20.f);
				Me->BenchSpeedOverride = 120.0;
				FPanInput Input;
				Input.Move.Y = 1.0;
				Me->PanApplyInput(Input, DeltaTime);
			}
			else if (T < 9.0)
			{
				Me->BenchSpeedOverride = 0.f;
				Face(-Base, -40.f);
				if (Crossed(7.0)) { LogPrints(TEXT("après 7 s de marche")); }
				// Temps GPU, immobile, regard sur la trace (comparer avec -PanSansEmpreintes).
				if (T >= 7.3 && T < 8.4) { PerfGpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles(0))); PerfFrames.Add(DeltaTime * 1000.f); }
				if (Crossed(8.4) && PerfGpuMs.Num() > 0)
				{
					double G = 0.0, F = 0.0;
					for (float V : PerfGpuMs) { G += V; }
					for (float V : PerfFrames) { F += V; }
					UE_LOG(LogPanNet, Display, TEXT("Empreintes : GPU %.2f ms, trame %.2f ms en moyenne, immobile face à la trace (%d trames)"),
						G / PerfGpuMs.Num(), F / PerfFrames.Num(), PerfGpuMs.Num());
				}
				if (Crossed(8.5)) { ShotE(TEXT("empreintes.png")); }
			}
			else if (T < BrushEnd)
			{
				// Brosse sur une empreinte : la plus proche devant soi à plus de 1,6 m, visée au centre,
				// le regard balayant ±4° en lacet et ±2° en tangage (la semelle fait 33 × 13 cm).
				if (Crossed(9.0) && Net)
				{
					const FVector Cam = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Me->GetActorLocation();
					for (const FVector& W : Net->GetFootprintStats().Nearest)
					{
						const FVector Flat = FVector::VectorPlaneProject(W - Me->GetActorLocation(), Up);
						if (FVector::DotProduct(Flat.GetSafeNormal(), -Base) > 0.8 && Flat.Length() > 160.0)
						{
							FootTarget = W;
							break;
						}
					}
					const FVector Flat = FVector::VectorPlaneProject(FootTarget - Cam, Up);
					UE_LOG(LogPanNet, Display, TEXT("Empreintes : brosse sur l'empreinte à %.2f m (regard à %.1f°)"), Flat.Length() / 100.0,
						-FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Cam - FootTarget, Up), Flat.Length())));
				}
				PC->bBenchClean = true;
				FeelClock += DeltaTime;
				const FVector Cam = PC->PlayerCameraManager ? PC->PlayerCameraManager->GetCameraLocation() : Me->GetActorLocation();
				const FVector Flat = FVector::VectorPlaneProject(FootTarget - Cam, Up);
				const double Pitch0 = -FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Cam - FootTarget, Up), Flat.Length()));
				const double TriY = FMath::Fmod(FeelClock, 1.6) / 0.8;
				const double Yaw = TriY < 1.0 ? -4.0 + 8.0 * TriY : 4.0 - 8.0 * (TriY - 1.0);
				const double TriP = FMath::Fmod(FeelClock, 2.3) / 1.15;
				const double Pitch = Pitch0 + (TriP < 1.0 ? -2.0 + 4.0 * TriP : 2.0 - 4.0 * (TriP - 1.0));
				Face(Flat.GetSafeNormal().RotateAngleAxis(float(Yaw), Up), float(Pitch));
			}
			else
			{
				PC->bBenchClean = false;
				Face(-Base, -40.f);
				if (Crossed(BrushEnd)) { LogPrints(TEXT("après le brossage")); }
				if (Crossed(BrushEnd + 1.0)) { ShotE(TEXT("empreintes_brossees.png")); }
				if (T >= BrushEnd + 2.0) { LogPrints(TEXT("fin")); Finish(TEXT("empreintes terminées")); }
			}
			break;
		}
		if (Scenario == TEXT("F"))
		{
			// La brosse suit le point visé : le banc frotte en faisant aller le regard de ±7° (≈ 27 cm au
			// sol à 1,1 m), un aller ou un retour toutes les 0,8 s (0,34 m/s, sous la vitesse de tête).
			// Sur place : une capture après chaque passage (action relâchée le temps de la capture).
			// -PanFeelWalk=v : en marchant à v m/s en frottant, une capture et un bilan après 12 passages.
			UPanCleaningToolComponent* Tools = Me ? Me->GetTools() : nullptr;
			const APanCleaningNet* Net = APanCleaningNet::Get(World);
			float WalkMs = 0.f;
			FParse::Value(FCommandLine::Get(), TEXT("PanFeelWalk="), WalkMs);
			const int32 LastPass = WalkMs > 0.f ? 12 : 4;
			auto Shot = [&](const FString& Name)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / Name), !FParse::Param(FCommandLine::Get(), TEXT("PanShotNoUI")), false);
				FVector2D Screen(-1.0, -1.0);
				if (Tools) { PC->ProjectWorldLocationToScreen(Tools->GetHeadWorldLocation(), Screen); }
				UE_LOG(LogPanNet, Display, TEXT("Creusé : %s, %d passage(s), nettoyé %.4f m², réserve %lld g, tête à l'écran (%.0f, %.0f)"), *Name, FeelPasses,
					Net ? Net->GetTotalCleanedCm2() / 10000.0 : -1.0, Tools ? Tools->GetReserveG() : -1, Screen.X, Screen.Y);
			};
			const double HalfPeriod = 0.8, Amp = 7.0;
			if (Me && FeelEndAt < 0.0)
			{
				// Regard : triangle de -Amp à +Amp, horloge arrêtée pendant les captures.
				if (PC->bBenchClean) { FeelClock += DeltaTime; }
				const double Tri = FMath::Fmod(FeelClock, 2.0 * HalfPeriod) / HalfPeriod;  // 0..2
				const double Yaw = Tri < 1.0 ? -Amp + 2.0 * Amp * Tri : Amp - 2.0 * Amp * (Tri - 1.0);
				const FVector Up = -Me->GetGravityDirection();
				const FVector Fwd = FeelBaseFwd.RotateAngleAxis(float(Yaw), Up);
				Me->PanSetHeading(Fwd);
				const FRotator Turned = FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator();
				Me->SetActorRotation(Turned);
				PC->SetControlRotation(Turned);
				Me->SetBenchPitch(-55.f);
				if (WalkMs > 0.f && PC->bBenchClean)
				{
					Me->BenchSpeedOverride = WalkMs * 100.0;
					FPanInput Input;
					Input.Move.Y = 1.0;
					Me->PanApplyInput(Input, DeltaTime);
				}
				const int32 Done = int32(FeelClock / HalfPeriod);
				if (Done > FeelPasses && FeelShotAt < 0.0)
				{
					FeelPasses = Done;
					if (WalkMs <= 0.f || FeelPasses >= LastPass)
					{
						PC->bBenchClean = false;
						Me->BenchSpeedOverride = 0.f;
						FeelShotAt = PhaseTime + 0.6;
					}
				}
			}
			if (FeelShotAt > 0.0 && PhaseTime >= FeelShotAt)
			{
				FeelShotAt = -1.0;
				Shot(WalkMs > 0.f ? FString(TEXT("creuse_marche.png")) : FString::Printf(TEXT("creuse_%d.png"), FeelPasses));
				if (FeelPasses >= LastPass) { FeelEndAt = PhaseTime; }
				else { PC->bBenchClean = true; }
			}
			if (FeelEndAt > 0.0)
			{
				UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Regolith/MPC_Lune.MPC_Lune"));
				const double T = PhaseTime - FeelEndAt;
				// Comparaison sans le relief (même vue), puis relief remis.
				if (T > 0.5 && T - DeltaTime <= 0.5 && MPC) { UKismetMaterialLibrary::SetScalarParameterValue(World, MPC, TEXT("CleanFeelRelief"), 0.f); }
				if (T > 1.5 && T - DeltaTime <= 1.5) { Shot(WalkMs > 0.f ? FString(TEXT("creuse_marche_sans_relief.png")) : FString(TEXT("creuse_4_sans_relief.png"))); }
				if (T > 2.0 && T - DeltaTime <= 2.0 && MPC) { UKismetMaterialLibrary::SetScalarParameterValue(World, MPC, TEXT("CleanFeelRelief"), 1.f); }
				if (T > 2.5) { Finish(TEXT("creusé terminé")); }
			}
			if (PhaseTime > 60.0) { Finish(TEXT("creusé : délai dépassé")); }
			break;
		}
		if (Scenario == TEXT("S"))
		{
			auto Shot = [&](const TCHAR* Name)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / Name), !FParse::Param(FCommandLine::Get(), TEXT("PanShotNoUI")), false);
			};
			auto Report = [&](const TCHAR* When)
			{
				UPanCleaningToolComponent* Tools = Me ? Me->GetTools() : nullptr;
				const UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
				const Pan::Economy::EconomyAuthority* Eco = Era0 ? Era0->GetEconomy() : nullptr;
				const Pan::Contracts::WalletView W = Eco ? Eco->GetWallet() : Pan::Contracts::WalletView();
				const APanCleaningNet* Net = APanCleaningNet::Get(World);
				UE_LOG(LogPanNet, Display, TEXT("Ère 0 (%s) : outil %d, réserve %lld g, nettoyé %.3f m², portefeuille %lld / %lld / %lld, %llu transactions"),
					When, Tools ? int32(Tools->GetEquippedTool()) : -1, Tools ? Tools->GetReserveG() : -1, Net ? Net->GetTotalCleanedCm2() / 10000.0 : -1.0,
					int64(W.Balances.Values[0]), int64(W.Balances.Values[1]), int64(W.Balances.Values[2]), uint64(W.LedgerSize));
			};
			if (PhaseTime > 1.0 && PhaseTime - DeltaTime <= 1.0)
			{
				Report(TEXT("après le geste"));
				Shot(TEXT("vs_1_nettoyage.png"));
				IFileManager::Get().Copy(*(FPaths::ProjectSavedDir() / TEXT("Measurements") / TEXT("CleanMask_capture.pgm")),
					*(FPaths::ProjectSavedDir() / TEXT("Measurements") / TEXT("CleanMask.pgm")));
				if (Me && Me->GetTools())
				{
					const FVector H = Me->GetTools()->GetHeadWorldLocation();
					UE_LOG(LogPanNet, Display, TEXT("Tête de l'outil à %.2f m du pion"), FVector::Dist(H, Me->GetActorLocation()) / 100.0);
					if (UMaterialParameterCollection* MPC = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Regolith/MPC_Lune.MPC_Lune")))
					{
						for (const TCHAR* Prefix : { TEXT("CleanMask"), TEXT("CleanFar") })
						{
							const FString P(Prefix);
							const FLinearColor Hi = UKismetMaterialLibrary::GetVectorParameterValue(World, MPC, FName(P + TEXT("Hi")));
							const FLinearColor Lo = UKismetMaterialLibrary::GetVectorParameterValue(World, MPC, FName(P + TEXT("Lo")));
							const FLinearColor E = UKismetMaterialLibrary::GetVectorParameterValue(World, MPC, FName(P + TEXT("East")));
							const FLinearColor N = UKismetMaterialLibrary::GetVectorParameterValue(World, MPC, FName(P + TEXT("North")));
							const float Size = UKismetMaterialLibrary::GetScalarParameterValue(World, MPC, FName(P + TEXT("SizeCm")));
							const FVector D = H - FVector(Hi.R, Hi.G, Hi.B) - FVector(Lo.R, Lo.G, Lo.B);
							const FVector Dp = Me->GetActorLocation() - FVector(Hi.R, Hi.G, Hi.B) - FVector(Lo.R, Lo.G, Lo.B);
							UE_LOG(LogPanNet, Display, TEXT("%s : UV du pion = (%.4f, %.4f)"), Prefix,
								FVector::DotProduct(Dp, FVector(E.R, E.G, E.B)) / Size, FVector::DotProduct(Dp, FVector(N.R, N.G, N.B)) / Size);
							UE_LOG(LogPanNet, Display, TEXT("%s : UV de la tête = (%.4f, %.4f), taille %.0f cm, |East| %.3f"), Prefix,
								FVector::DotProduct(D, FVector(E.R, E.G, E.B)) / Size, FVector::DotProduct(D, FVector(N.R, N.G, N.B)) / Size, Size, FVector(E.R, E.G, E.B).Length());
						}
					}
				}
			}
			if (PhaseTime > 1.5 && PhaseTime - DeltaTime <= 1.5) { PC->bBenchClean = false; }
			// Au dépôt (150 m à l'est du module) : 3 m avant le pylône, puis « Interagir » (touche E).
			if (PhaseTime > 2.0 && PhaseTime - DeltaTime <= 2.0) { PC->TeleportOnFoot(SiteLat, SiteLon + LonOffsetDeg(147.0, SiteLat)); }
			if (PhaseTime > 9.0 && PhaseTime - DeltaTime <= 9.0 && Me && Me->GetTools())
			{
				Me->SetBenchPitch(5.f);
				for (TActorIterator<APanDepotActor> It(World); It; ++It)
				{
					const FVector Up = -Me->GetGravityDirection();
					const FVector D = It->GetActorLocation() - Me->GetActorLocation();
					UE_LOG(LogPanNet, Display, TEXT("Dépôt à %.1f m (dont %.1f m à la verticale)"), D.Length() / 100.0, FVector::DotProduct(D, Up) / 100.0);
				}
				const bool bOk = Me->GetTools()->Interact();
				UE_LOG(LogPanNet, Display, TEXT("Interagir au dépôt : %s"), bOk ? TEXT("accepté") : TEXT("hors de portée"));
			}
			if (PhaseTime > 11.0 && PhaseTime - DeltaTime <= 11.0) { Report(TEXT("après le dépôt")); Shot(TEXT("vs_2_depot.png")); }
			if (PhaseTime > 13.0) { Finish(TEXT("partie solo terminée")); }
			break;
		}
		if (Scenario == TEXT("C"))
		{
			if (PhaseTime > 3.0 && PhaseTime - DeltaTime <= 3.0)
			{
				const FString Shot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / FString::Printf(TEXT("nettoyage_%s.png"), *RoleName));
				FScreenshotRequest::RequestScreenshot(Shot, false, false);
				if (PC && PC->PlayerCameraManager && Me)
				{
					const FVector Look = PC->PlayerCameraManager->GetCameraRotation().Vector();
					const FVector Back = (WalkStart - Me->GetActorLocation()).GetSafeNormal();
					UE_LOG(LogPanNet, Display, TEXT("Capture : regard · retour vers le départ = %.2f, regard · haut = %.2f, bande à %.1f m"),
						FVector::DotProduct(Look, Back), FVector::DotProduct(Look, -Me->GetGravityDirection()), (WalkStart - Me->GetActorLocation()).Length() / 100.0);
				}
				if (APanCleaningNet* Net = APanCleaningNet::Get(World))
				{
					Append(CsvPath, FString::Printf(TEXT("%lld,%s,evenement,nettoyage,%.2f,hash=%llu,,,,,,,,,,,,,,\n"),
						FDateTime::UtcNow().ToUnixTimestamp() * 1000, *RoleName, Net->GetTotalCleanedCm2() / 10000.0, Net->GetStateHash()));
				}
			}
			// Vue lointaine (rendu E0-2) : recul à 38 m du bout de la bande, qui n'est plus que dans la fenêtre
			// lointaine (320 m à 20 cm), demi-tour, capture.
			const double FarLat = bIsA ? SiteLat : SiteLat + FMath::RadiansToDegrees(3.0 / Pan::Contracts::kMoonRadiusM);
			static const bool bNoFar = FParse::Param(FCommandLine::Get(), TEXT("PanNetNoFar"));
			if (!bNoFar && PhaseTime > 4.0 && PhaseTime - DeltaTime <= 4.0)
			{
				PC->TeleportOnFoot(FarLat, SiteLon + LonOffsetDeg(150.0, SiteLat));
			}
			if (PhaseTime > 9.0 && PhaseTime - DeltaTime <= 9.0 && Me)
			{
				const FRotator Turned = FRotationMatrix::MakeFromXZ(-Me->GetActorForwardVector(), Me->GetActorUpVector()).Rotator();
				Me->PanSetHeading(-Me->PanHeading());
				Me->SetActorRotation(Turned);
				PC->SetControlRotation(Turned);
				Me->SetBenchPitch(-6.f);
			}
			if (PhaseTime > 11.0 && PhaseTime - DeltaTime <= 11.0)
			{
				const FString Shot = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / FString::Printf(TEXT("nettoyage_loin_%s.png"), *RoleName));
				FScreenshotRequest::RequestScreenshot(Shot, false, false);
			}
			// En coop, on attend la fin de la durée : l'empreinte finale (Finish) doit contenir les passages des deux joueurs.
			if (PhaseTime > 13.0 && World->GetNetMode() == NM_Standalone)
			{
				Finish(TEXT("nettoyage terminé"));
			}
			break;
		}
		if (PhaseTime > 30.0)
		{
			PC->TeleportOnFoot(AntiLat, AntiLon);
			LeaveStartedAt = TotalTime;
			Enter(EPhase::Leave);
		}
		break;
	case EPhase::Leave:
		if (PhaseTime > 30.0)
		{
			Finish(TEXT("visite terminée"));
		}
		break;
	default:
		break;
	}

	LogTimer += DeltaTime;
	if (LogTimer >= 0.2)
	{
		Log(LogTimer);
		LogTimer = 0.0;
	}
}

void UPanNetBenchSubsystem::Log(float /*DeltaTime*/)
{
	UWorld* World = GetWorld();
	const FDateTime Now = FDateTime::UtcNow();
	const int64 Ms = Now.ToUnixTimestamp() * 1000 + Now.GetMillisecond();
	APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Mine = PC ? PC->GetPawn() : nullptr;

	int64 InBps = 0, OutBps = 0;
	float PingMs = 0.f;
	if (UNetDriver* Driver = World->GetNetDriver())
	{
		if (Driver->ServerConnection)
		{
			InBps += Driver->ServerConnection->InBytesPerSecond;
			OutBps += Driver->ServerConnection->OutBytesPerSecond;
		}
		for (UNetConnection* Conn : Driver->ClientConnections)
		{
			if (Conn) { InBps += Conn->InBytesPerSecond; OutBps += Conn->OutBytesPerSecond; }
		}
	}
	if (PC && PC->PlayerState) { PingMs = PC->PlayerState->GetPingInMilliseconds(); }

	static const TCHAR* PhaseNames[] = { TEXT("connexion"), TEXT("placement"), TEXT("sol"), TEXT("repos"), TEXT("marche"), TEXT("visite"), TEXT("depart"), TEXT("fin") };
	for (TActorIterator<AMoonCharacter> It(World); It; ++It)
	{
		const AMoonCharacter* C = *It;
		const int32 Id = C->GetPlayerState() ? C->GetPlayerState()->GetPlayerId() : -1;
		const FVector L = C->GetActorLocation();
		const FVector Llh = FPanMoon::UnrealToLlh(Georeference, L);
		const FVector E = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(L);
		bool bHit = false;
		const FVector G = GroundLlhOr(L, bHit);
		const double FeetH = Llh.Z - C->GetSimpleCollisionHalfHeight() / 100.0;
		Append(CsvPath, FString::Printf(TEXT("%lld,%s,%s,%d,%d,%.9f,%.9f,%.4f,%.4f,%.4f,%.4f,%s,%s,%d,%.3f,%d,%lld,%lld,%.0f,%s\n"),
			Ms, *RoleName, PhaseNames[(int32)Phase], Id, C == Mine ? 1 : 0,
			Llh.Y, Llh.X, Llh.Z, E.X, E.Y, E.Z,
			bHit ? *FString::Printf(TEXT("%.4f"), G.Z) : TEXT(""),
			bHit ? *FString::Printf(TEXT("%.4f"), FeetH - G.Z) : TEXT(""),
			(int32)C->GetCharacterMovement()->MovementMode.GetValue(), C->GetVelocity().Length() / 100.0,
			C->IsWaitingForGround() ? 1 : 0, InBps, OutBps, PingMs,
			*FString::Printf(TEXT("%s/%s/%d"), *GetNameSafe(C->GetCharacterMovement()->CurrentFloor.HitResult.GetComponent()),
				*GetNameSafe(C->GetCharacterMovement()->CurrentFloor.HitResult.GetActor()),
				C->GetCharacterMovement()->CurrentFloor.HitResult.GetComponent() ? (int32)C->GetCharacterMovement()->CurrentFloor.HitResult.GetComponent()->GetCollisionResponseToChannel(ECC_Pawn) : -1)));
	}
}

void UPanNetBenchSubsystem::SampleGrid(const FVector& Around, const FString& Tag)
{
	const FDateTime Now = FDateTime::UtcNow();
	const int64 Ms = Now.ToUnixTimestamp() * 1000 + Now.GetMillisecond();
	const FVector Center = FPanMoon::UnrealToLlh(Georeference, Around);
	// Points fixes : grille de 10 × 10 au pas de 20 m, arrondie au 1e-5° pour être identique partout.
	const double Lat0 = FMath::RoundToDouble(Center.Y * 1e5) / 1e5;
	const double Lon0 = FMath::RoundToDouble(Center.X * 1e5) / 1e5;
	for (int32 J = 0; J < 10; ++J)
	{
		for (int32 I = 0; I < 10; ++I)
		{
			const double Lat = Lat0 + ((J - 4.5) * 20.0) / RadiusM * 180.0 / PI;
			const double Lon = Lon0 + LonOffsetDeg((I - 4.5) * 20.0, Lat0);
			bool bHit = false;
			const FVector G = GroundLlhOr(FPanMoon::LlhToUnreal(Georeference, Lat, Lon, Center.Z), bHit);
			Append(GridPath, FString::Printf(TEXT("%lld,%s,%s,%d,%d,%.9f,%.9f,%s,%d\n"), Ms, *RoleName, *Tag, I, J, Lat, Lon,
				bHit ? *FString::Printf(TEXT("%.4f"), G.Z) : TEXT(""), bHit ? 1 : 0));
		}
	}
	UE_LOG(LogPanNet, Display, TEXT("Grille de sol enregistrée autour de %.5f, %.5f"), Lat0, Lon0);
}

void UPanNetBenchSubsystem::Append(const FString& File, const FString& Line) const
{
	FFileHelper::SaveStringToFile(Line, *File, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}

void UPanNetBenchSubsystem::Finish(const FString& Reason)
{
	Phase = EPhase::Done;
	bActive = false;
	if (const APanCleaningNet* Net = APanCleaningNet::Get(GetWorld()))
	{
		Append(CsvPath, FString::Printf(TEXT("%lld,%s,evenement,propre_final,%.4f,hash=%llu,,,,,,,,,,,,,,%s"),
			FDateTime::UtcNow().ToUnixTimestamp() * 1000, *RoleName, Net->GetTotalCleanedCm2() / 10000.0, Net->GetStateHash(), LINE_TERMINATOR));
	}
	Append(CsvPath, FString::Printf(TEXT("%lld,%s,evenement,fin,%.1f,autre_vu_s=%.2f,autre_perdu_s=%.2f,visite=%.2f,depart=%.2f,%s,,,,,,,,,\n"),
		FDateTime::UtcNow().ToUnixTimestamp() * 1000 + FDateTime::UtcNow().GetMillisecond(), *RoleName, TotalTime,
		OtherSeenAt, OtherLostAt, VisitStartedAt, LeaveStartedAt, *Reason));
	UE_LOG(LogPanNet, Display, TEXT("Banc réseau terminé : %s"), *Reason);
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController())
	{
		PC->ConsoleCommand(TEXT("quit"));
	}
}

// ---------------------------------------------------------------------------
// Scénario H : le hub de l'ère 0 (intégration vague 3), captures dans Saved/Measurements/hub_*.png.
// ---------------------------------------------------------------------------

void UPanNetBenchSubsystem::TickHubScenario(APanPlayerController* PC, AMoonCharacter* Me, float DeltaTime)
{
	UWorld* World = GetWorld();
	APanHubActor* Hub = APanHubActor::Get(World);
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
	Pan::Economy::EconomyAuthority* Eco = Era0 ? Era0->GetEconomy() : nullptr;
	APanVisorHUD* Visor = PC ? Cast<APanVisorHUD>(PC->GetHUD()) : nullptr;
	if (!Me || !PC || !Hub || !Era0) return;
	const double StepT = TotalTime - SessionStepAt;
	const FPanHubStats St = Hub->GetStats();
	auto Shot = [&](const TCHAR* Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / FString::Printf(TEXT("hub_%s.png"), Name)), true, false);
		UE_LOG(LogPanNet, Display, TEXT("Hub : capture %s"), Name);
	};
	auto Report = [&](const TCHAR* What)
	{
		const int64 Credits = Eco ? int64(Eco->GetWallet().Balances.Values[0]) : -1;
		UE_LOG(LogPanNet, Display, TEXT("Hub (%.0f s) : %s ; QG étape %d, pas de tir phase %d, silo %lld g, fusée %lld / %lld g, %d partie(s), %d payée(s), %lld CA gagnés, capsules %d en descente / %d posées, modules %d construits / %d réservés, %d sprites, %lld CA"),
			TotalTime - SessionStartedAt, What, St.Stage, St.PadPhase, St.SiloG, St.LoadedG, St.PayloadG, St.FlightsLaunched, St.FlightsPaid, St.CreditsEarned,
			St.CapsulesDescending, St.CapsulesLanded, St.ModulesBuilt, St.ModulesReserved, St.Sprites, Credits);
	};
	// Place le joueur à (est, nord) du hub et le tourne vers (est, nord) cible, tangage en degrés.
	auto GoTo = [&](double E, double N)
	{
		const FVector Llh = FPanMoon::UnrealToLlh(Georeference, Hub->HubToUnreal(E, N, 0.0));
		PC->TeleportOnFoot(Llh.Y, Llh.X);
	};
	// Vue d'ensemble : une caméra posée en (E, N, H) du hub qui regarde (TE, TN, TH) ; Player() rend la vue.
	auto Overview = [&](double E, double N, double H, double TE, double TN, double TH, float Fov)
	{
		if (!HubCamera.IsValid())
		{
			FActorSpawnParameters P;
			P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			HubCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, P);
			if (HubCamera.IsValid()) HubCamera->GetCameraComponent()->bConstrainAspectRatio = false;
		}
		if (!HubCamera.IsValid()) return;
		const FVector From = Hub->HubToUnreal(E, N, H);
		const FVector Dir = (Hub->HubToUnreal(TE, TN, TH) - From).GetSafeNormal();
		HubCamera->SetActorLocationAndRotation(From, FRotationMatrix::MakeFromXZ(Dir, Hub->GetUpVector()).Rotator());
		HubCamera->GetCameraComponent()->SetFieldOfView(Fov);
		if (PC->GetViewTarget() != HubCamera.Get()) PC->SetViewTarget(HubCamera.Get());
	};
	auto Player = [&]()
	{
		if (PC->GetViewTarget() != Me) PC->SetViewTarget(Me);
	};
	auto Look = [&](double E, double N, float Pitch)
	{
		const FVector Up = -Me->GetGravityDirection();
		const FVector Fwd = FVector::VectorPlaneProject(Hub->HubToUnreal(E, N, 0.0) - Me->GetActorLocation(), Up).GetSafeNormal();
		if (Fwd.IsNearlyZero()) return;
		Me->PanSetHeading(Fwd);
		const FRotator R = FRotationMatrix::MakeFromXZ(Fwd, Up).Rotator();
		Me->SetActorRotation(R);
		PC->SetControlRotation(R);
		Me->SetBenchPitch(Pitch);
	};

	switch (SessionStep)
	{
	case 0:  // le hub est prêt : Crédits de test, on va au mur (capsule de l'équipe, 8 m à l'ouest, 6 m au nord)
		if (Hub->IsReady() && St.bReady && StepT > 2.0)
		{
			if (Eco) Eco->SubmitAsHost(Pan::Contracts::TxKind::Sale, uint32(Pan::Contracts::ProductId::RawDust), 2000000, Era0->NowMs());
			Report(TEXT("hub prêt, Crédits de test versés"));
			GoTo(-9.0, -9.0);
			SessionStep = 1; SessionStepAt = TotalTime; SessionTrips = 0;
		}
		break;
	case 1:  // vue du QG d'atterrissage (pas de tir, trémie, silo, capsule de l'équipe)
		if (StepT > 6.0 && !Me->IsWaitingForGround())
		{
			Look(0.0, 10.0, 6.f);
			if (StepT > 9.0 && SessionTrips == 0)
			{
				Shot(TEXT("qg"));
				Report(TEXT("vue du QG"));
				SessionTrips = 1;
			}
			if (StepT > 9.5 && SessionTrips == 1)
			{
				Overview(22.0, -20.0, 17.0, -1.0, 4.0, 2.0, 68.f);
				SessionTrips = 2;
			}
			if (StepT > 11.0 && SessionTrips == 2)
			{
				Shot(TEXT("vue_ensemble"));
				SessionTrips = 3;
			}
			if (StepT > 11.5 && SessionTrips == 3)
			{
				Player();
				GoTo(-5.0, 2.5);
				SessionTrips = 0;
				SessionStep = 2; SessionStepAt = TotalTime;
			}
		}
		break;
	case 2:  // au mur d'équipement : E ouvre la Matrice prête à acheter
		if (StepT > 5.0 && !Me->IsWaitingForGround())
		{
			Look(-8.0, 6.0, -5.f);
			const bool bOk = Visor && Visor->OpenWall();
			Report(bOk ? TEXT("mur d'équipement ouvert") : TEXT("mur d'équipement HORS DE PORTÉE"));
			SessionStep = 3; SessionStepAt = TotalTime;
		}
		break;
	case 3:
		if (StepT > 1.5)
		{
			Shot(TEXT("visiere_mur"));
			if (Visor) Visor->BenchBuy();
			Report(TEXT("achat au mur demandé"));
			SessionStep = 4; SessionStepAt = TotalTime;
		}
		break;
	case 4:  // la capsule descend vers l'aire 1 (8 m à l'est, 7 m au nord)
		if (StepT > 1.0 && Visor && Visor->GetModel() && Visor->GetModel()->IsMatrixOpen()) { Visor->ToggleMatrix(); }
		if (StepT > 1.5) Look(8.0, 7.0, 35.f);
		if (StepT > 2.0 && FMath::IsNearlyZero(FMath::Fmod(StepT, 5.0), DeltaTime) ) Report(TEXT("capsule"));
		// Capsule suivie depuis le sud-ouest de l'aire ; capture quand elle passe sous 30 m.
		if (SessionTrips <= 1)
		{
			FVector C;
			if (Hub->GetCapsulePosM(C) && C.Z - 0.0 < 30.0)
			{
				const FVector Cam(-8.0, -12.0, 2.0);
				const double Dist = FVector::Dist(C, Cam);
				Overview(Cam.X, Cam.Y, Cam.Z, C.X, C.Y, C.Z - 4.0, float(FMath::Clamp(2.0 * FMath::RadiansToDegrees(std::atan(14.0 / Dist)), 20.0, 70.0)));
				if (SessionTrips == 0) { SessionTrips = 1; FeelClock = TotalTime; }
			}
		}
		if (SessionTrips == 1 && TotalTime - FeelClock > 0.3) { Shot(TEXT("capsule_descente")); SessionTrips = 2; }
		if (St.CapsulesLanded > 0 || StepT > 40.0)
		{
			Overview(-8.0, -12.0, 2.5, 8.0, 7.0, 1.5, 60.f);
			SessionStep = 5; SessionStepAt = TotalTime; SessionTrips = 0;
		}
		break;
	case 5:
		if (StepT > 2.0)
		{
			Shot(TEXT("capsule_posee"));
			Report(TEXT("capsule posée, hall réservé"));
			// Fusée : on verse de quoi remplir deux fusées au silo ; décollage vu à 30 m au sud-est de la dalle.
			Hub->BenchFillSilo(FMath::Max<int64>(St.PayloadG, 250) * 2 + 10);
			Overview(16.0, -10.0, 1.8, 0.0, 15.0, 4.0, 70.f);
			SessionStep = 6; SessionStepAt = TotalTime; SessionTrips = 0;
		}
		break;
	case 6:  // remplissage, compte à rebours, décollage
		if (St.PadPhase == 1 && SessionTrips == 0 && StepT > 4.5) { Shot(TEXT("remplissage")); SessionTrips = 1; Report(TEXT("remplissage")); }
		if (St.PadPhase == 2 && SessionTrips <= 1) { Shot(TEXT("compte_a_rebours")); SessionTrips = 2; FeelClock = TotalTime; Report(TEXT("compte à rebours")); }
		if (St.FlightsLaunched > 0 && SessionTrips >= 2)
		{
			if (SessionTrips == 2) { FeelClock = TotalTime; SessionTrips = 3; Report(TEXT("décollage")); }
			const double T = TotalTime - FeelClock;
			static const double Times[] = { 0.7, 1.5, 3.0, 5.0, 8.0, 14.0 };
			const int32 K = SessionTrips - 3;
			if (K < 6 && T >= Times[K])
			{
				// Fusée suivie depuis 30 m au sud-est de la dalle ; le champ se resserre avec la distance.
				FVector Rk(0.0, 15.0, 4.0);
				Hub->GetFlightPosM(Rk);
				const double Dist = FVector::Dist(Rk, FVector(16.0, -10.0, 1.8));
				Overview(16.0, -10.0, 1.8, Rk.X, Rk.Y, FMath::Max(Rk.Z, 4.0), float(FMath::Clamp(2.0 * FMath::RadiansToDegrees(std::atan(25.0 / Dist)), 6.0, 70.0)));
				Shot(*FString::Printf(TEXT("decollage_%d"), K + 1));
				++SessionTrips;
			}
			if (K >= 6)
			{
				Report(TEXT("fusée en vol"));
				SessionStep = 7; SessionStepAt = TotalTime; SessionTrips = 0;
			}
		}
		if (StepT > 90.0) { Report(TEXT("PAS DE DÉCOLLAGE")); SessionStep = 7; SessionStepAt = TotalTime; }
		break;
	case 7:  // carte de poche (M)
		if (StepT > 0.5 && SessionTrips == 0)
		{
			Player();
			Look(0.0, 15.0, 0.f);
			if (UPanMapComponent* Map = PC->FindComponentByClass<UPanMapComponent>()) { Map->ToggleMap(); }
			SessionTrips = 1;
		}
		if (StepT > 3.0 && SessionTrips == 1)
		{
			Shot(TEXT("carte"));
			SessionTrips = 2;
		}
		if (StepT > 3.5 && StepT < 4.6 && SessionTrips == 2)
		{
			if (UPanMapComponent* Map = PC->FindComponentByClass<UPanMapComponent>()) Map->ZoomIn();  // une marche par image
		}
		if (StepT > 6.0 && SessionTrips == 2)
		{
			Shot(TEXT("carte_zoom"));
			if (UPanMapComponent* Map = PC->FindComponentByClass<UPanMapComponent>()) { Map->ToggleMap(); }
			SessionStep = 8; SessionStepAt = TotalTime; SessionTrips = 0;
		}
		break;
	case 8:  // visière : livraison en route, puis Matrice consultée loin du mur (Tab)
		if (StepT > 2.0 && SessionTrips == 0) { Shot(TEXT("visiere_livraison")); SessionTrips = 1; }
		if (StepT > 3.0 && SessionTrips == 1)
		{
			GoTo(30.0, -30.0);
			SessionTrips = 2;
		}
		if (StepT > 10.0 && SessionTrips == 2)
		{
			Look(0.0, 0.0, 0.f);
			if (Visor && Visor->GetModel() && !Visor->GetModel()->IsMatrixOpen()) Visor->ToggleMatrix();
			SessionTrips = 3;
		}
		if (StepT > 12.0 && SessionTrips == 3)
		{
			Shot(TEXT("visiere_matrice_loin"));
			if (Visor && Visor->GetModel() && Visor->GetModel()->IsMatrixOpen()) Visor->ToggleMatrix();
			SessionStep = 9; SessionStepAt = TotalTime; SessionTrips = 0;
		}
		break;
	case 9:  // attendre la livraison sur Terre (vol de 90 s)
		if (St.FlightsPaid > 0 && SessionTrips == 0)
		{
			Report(TEXT("livraison payée"));
			SessionTrips = 1; FeelClock = TotalTime;
		}
		if (SessionTrips == 1 && TotalTime - FeelClock > 0.6)
		{
			Shot(TEXT("visiere_paye"));
			SessionStep = 10; SessionStepAt = TotalTime;
		}
		if (StepT > 150.0) { Report(TEXT("PAS DE LIVRAISON")); SessionStep = 10; SessionStepAt = TotalTime; }
		break;
	case 10:
		if (StepT > 1.5)
		{
			Report(TEXT("fin"));
			Finish(TEXT("scénario du hub terminé sans plantage"));
			SessionStep = 11;
		}
		break;
	default:
		break;
	}
}

void UPanNetBenchSubsystem::TickGearScenario(APanPlayerController* PC, AMoonCharacter* Me, float DeltaTime)
{
	// Banc G (vague finale de l'ère 0) : vérifie en jeu le code personnage de la PR 33.
	UWorld* World = GetWorld();
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
	Pan::Economy::EconomyAuthority* Eco = Era0 ? Era0->GetEconomy() : nullptr;
	if (!Me || !PC || !Era0 || !Eco) return;
	const double StepT = TotalTime - SessionStepAt;
	UCharacterMovementComponent* Move = Me->GetCharacterMovement();
	const FVector Up = -Me->GetGravityDirection();
	auto Lamp = [&]()
	{
		TArray<USpotLightComponent*> Lights;
		Me->GetComponents<USpotLightComponent>(Lights);
		return Lights.Num() > 0 && Lights[0]->IsVisible();
	};
	auto Report = [&](const TCHAR* What)
	{
		const Pan::Contracts::PlayerModifiers Mods = Eco->GetPlayerModifiers();
		UE_LOG(LogPanNet, Display, TEXT("Équipement (%.0f s) : %s ; marche max %.1f cm/s, saut %.1f cm/s, freinage %.0f, friction %.1f, lampe %s, modificateurs vitesse %d / saut %d ‰, saut mesuré %.2f m"),
			TotalTime - SessionStartedAt, What, Move->MaxWalkSpeed, Move->JumpZVelocity, Move->BrakingDecelerationWalking, Move->GroundFriction,
			Lamp() ? TEXT("allumée") : TEXT("éteinte"), int32(Mods.MoveSpeed), int32(Mods.JumpHeight), GearJumpPeak / 100.0);
	};
	auto Jump = [&]()
	{
		FPanInput In;
		In.bUp = true;
		In.bUpPressed = true;
		Me->PanApplyInput(In, DeltaTime);
		GearJumpStart = Me->GetActorLocation();
		GearJumpPeak = 0.0;
	};
	auto TrackJump = [&]()
	{
		GearJumpPeak = FMath::Max(GearJumpPeak, double(FVector::DotProduct(Me->GetActorLocation() - GearJumpStart, Up)));
	};
	switch (SessionStep)
	{
	case 0:
		if (StepT > 3.0 && !Me->IsWaitingForGround()) { Report(TEXT("avant achat")); Jump(); SessionStep = 1; SessionStepAt = TotalTime; }
		break;
	case 1:
		TrackJump();
		if (StepT > 6.0 && Move->IsMovingOnGround()) { Report(TEXT("saut de base retombé")); SessionStep = 2; SessionStepAt = TotalTime; }
		break;
	case 2:
	{
		Eco->SubmitAsHost(Pan::Contracts::TxKind::Sale, uint32(Pan::Contracts::ProductId::RawDust), 5000000, Era0->NowMs());
		// Toute la Matrice achetable (prérequis compris : balayette, balai-brosse, aspirateur dorsal…),
		// en plusieurs passes pour suivre l'ordre des prérequis.
		static const char* Gear[] = { "semelles_crantees", "bottes_ressort", "servo_genoux", "ressorts_mollet", "longue_detente", "amortisseurs", "lampe_frontale" };
		for (int Pass = 0; Pass < 8; ++Pass)
		{
			std::vector<Pan::Contracts::MatrixNodeView> Matrix;
			Eco->GetMatrix(Matrix);
			for (const Pan::Contracts::MatrixNodeView& N : Matrix)
			{
				if (N.State == Pan::Contracts::MatrixNodeState::Available) Eco->SubmitAsHost(Pan::Contracts::TxKind::Purchase, N.Node, 1, Era0->NowMs());
			}
		}
		{
			std::vector<Pan::Contracts::MatrixNodeView> Matrix;
			Eco->GetMatrix(Matrix);
			int32 Owned = 0;
			for (const Pan::Contracts::MatrixNodeView& N : Matrix) { if (N.State == Pan::Contracts::MatrixNodeState::Purchased) ++Owned; }
			UE_LOG(LogPanNet, Display, TEXT("Équipement : %d nœuds achetés sur %d"), Owned, int32(Matrix.size()));
			for (const char* Key : Gear)
			{
				const Pan::Contracts::MatrixNodeId Id = Pan::Contracts::KeyToId(Key);
				bool bOwned = false;
				for (const Pan::Contracts::MatrixNodeView& N : Matrix) { if (N.Node == Id) bOwned = N.State == Pan::Contracts::MatrixNodeState::Purchased; }
				UE_LOG(LogPanNet, Display, TEXT("Équipement : %s %s"), UTF8_TO_TCHAR(Key), bOwned ? TEXT("acheté") : TEXT("PAS acheté"));
			}
		}
		SessionStep = 3; SessionStepAt = TotalTime;
		break;
	}
	case 3:
		if (StepT > 2.0) { Report(TEXT("après achat")); Jump(); SessionStep = 4; SessionStepAt = TotalTime; }
		break;
	case 4:
		TrackJump();
		if (StepT > 1.0 && Move->IsMovingOnGround())
		{
			Report(TEXT("saut équipé retombé (glisse des amortisseurs)"));
			FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / TEXT("equipement_lampe.png")), true, false);
			SessionStep = 5; SessionStepAt = TotalTime;
		}
		else if (StepT > 12.0) { Report(TEXT("saut équipé PAS retombé")); SessionStep = 5; SessionStepAt = TotalTime; }
		break;
	case 5:  // scan d'Apollo 11 : on se pose à 20 m de l'étage de descente, on le vise, E
		if (StepT > 2.0)
		{
			APanHeritageSiteActor* Site = nullptr;
			for (TActorIterator<APanHeritageSiteActor> It(World); It; ++It) { Site = *It; break; }
			FVector Lm;
			if (Site && Site->GetObjectLocation(TEXT("etage_descente"), Lm))
			{
				const FVector Llh = FPanMoon::UnrealToLlh(Georeference, Lm);
				PC->TeleportOnFoot(Llh.Y + FMath::RadiansToDegrees(20.0 / Pan::Contracts::kMoonRadiusM), Llh.X);
				UE_LOG(LogPanNet, Display, TEXT("Équipement : vers l'étage de descente d'Apollo 11, %d Dossier(s) Patrimoine"), int32(Eco->GetWallet().Balances.Values[int(Pan::Contracts::Currency::Heritage)]));
				SessionStep = 6; SessionStepAt = TotalTime;
			}
			else
			{
				UE_LOG(LogPanNet, Display, TEXT("Équipement : étage de descente introuvable"));
				SessionStep = 8; SessionStepAt = TotalTime;
			}
		}
		break;
	case 6:
		if (StepT > 8.0 && !Me->IsWaitingForGround())
		{
			APanHeritageSiteActor* Site = nullptr;
			for (TActorIterator<APanHeritageSiteActor> It(World); It; ++It) { Site = *It; break; }
			FVector Lm;
			if (Site && Site->GetObjectLocation(TEXT("etage_descente"), Lm))
			{
				const FVector Dir = (Lm + Up * 150.0 - Me->GetActorLocation() - Up * 160.0).GetSafeNormal();
				const FVector Flat = FVector::VectorPlaneProject(Dir, Up).GetSafeNormal();
				Me->PanSetHeading(Flat);
				const FRotator R = FRotationMatrix::MakeFromXZ(Flat, Up).Rotator();
				Me->SetActorRotation(R);
				PC->SetControlRotation(R);
				Me->SetBenchPitch(float(FMath::RadiansToDegrees(FMath::Asin(FVector::DotProduct(Dir, Up)))));
			}
			if (StepT > 9.0)
			{
				FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / TEXT("scan_apollo11.png")), true, false);
				const bool bAimed = PC->TryScanHeritage();
				UE_LOG(LogPanNet, Display, TEXT("Équipement : scan %s"), bAimed ? TEXT("demandé") : TEXT("AUCUN OBJET VISÉ"));
				SessionStep = 7; SessionStepAt = TotalTime;
			}
		}
		break;
	case 7:
		if (StepT > 3.0)
		{
			UE_LOG(LogPanNet, Display, TEXT("Équipement : après le scan, %d Dossier(s) Patrimoine"), int32(Eco->GetWallet().Balances.Values[int(Pan::Contracts::Currency::Heritage)]));
			SessionStep = 8; SessionStepAt = TotalTime;
		}
		break;
	case 8:
		if (StepT > 2.0) Finish(TEXT("scénario de l'équipement terminé sans plantage"));
		break;
	}
}
