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
#include "Cleaning/PanCleaningNet.h"
#include "Contracts/PanContracts.h"
#include "Cleaning/PanProvisionalCleaning.h"
#include "Sky/PanSky.h"
#include "UI/PanVisorHUD.h"

// Le build packagé (UAT) voit la macro Windows DrawText (DrawTextW) : elle masquerait AHUD::DrawText.
#ifdef DrawText
#undef DrawText
#endif

APanGameMode::APanGameMode()
{
	PlayerControllerClass = APanPlayerController::StaticClass();
	// Visière de l'ère 0 (E0-7) ; le HUD de mesure du POC reste sous F4.
	HUDClass = APanVisorHUD::StaticClass();
	DefaultPawnClass = AMoonFlyer::StaticClass();
}

void APanGameMode::StartPlay()
{
	Super::StartPlay();
	// Propreté partagée de la partie (provisoire, lots E0-1 / E0-10) : créée par l'hôte, répliquée.
	GetWorld()->SpawnActor<APanCleaningNet>();
}

APawn* APanGameMode::SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform)
{
	// Départ en vol à 1,5 km au-dessus de l'ellipsoïde (~900 m au-dessus du sol d'Apollo 11).
	const ACesiumGeoreference* Geo = FPanMoon::Find(GetWorld());
	if (!Geo)
	{
		return Super::SpawnDefaultPawnAtTransform_Implementation(NewPlayer, SpawnTransform);
	}
	const FVector At = FPanMoon::LlhToUnreal(Geo, FPanMoon::StartLat, FPanMoon::StartLon, 1500.0);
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
	if (const APanPlayerController* PanPC = Cast<APanPlayerController>(PC))
	{
		const Pan::Contracts::GddToolReference& Tool = Pan::Contracts::kGddEra0Tools[PanPC->GetToolIndex()];
		static const TCHAR* ToolNames[] = { TEXT("brosse à dents"), TEXT("balayette"), TEXT("balai-brosse"), TEXT("aspirateur dorsal") };
		const APanCleaningNet* Net = APanCleaningNet::Get(GetWorld());
		Line(FString::Printf(TEXT("Outil : %s (%d cm, %.1f m/s)%s    Réserve : %.1f / %.0f kg%s    Nettoyé : %.2f m² (partie : %.2f m²)"),
			ToolNames[PanPC->GetToolIndex()], Tool.WidthMm / 10, Tool.HeadSpeedMmPerS / 1000.0, PanPC->IsCleaning() ? TEXT(" en action") : TEXT(""),
			PanPC->GetDustG() / 1000.0, Pan::Provisional::kProvisionalReserveG / 1000.0, PanPC->GetLastRefusal() == 6 ? TEXT(" PLEINE (E pour vider)") : PanPC->GetLastRefusal() == 7 ? TEXT("    Zone patrimoniale : outil coupé (75 m autour du module)") : TEXT(""),
			PanPC->GetMyCleanedCm2() / 10000.0, Net ? Net->GetTotalCleanedCm2() / 10000.0 : 0.0), Text);
	}
	Y = Canvas->ClipY - 40.f;
	Line(TEXT("1 à pied   2 rover   3 vol   ZQSD/WASD bouger   souris regarder   clic gauche nettoyer   E vider au dépôt   Tab visière   T outil   Espace sauter   Maj accélérer   R retour à Apollo 11   Échap quitter"), Dim);
}
