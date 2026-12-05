#include "PanPlayerController.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "InputCoreTypes.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "MoonCharacter.h"
#include "MoonFlyer.h"
#include "MoonRover.h"
#include "PanDrivable.h"
#include "PanMoon.h"
#include "PanWorldSetup.h"

APanPlayerController::APanPlayerController()
{
	bShowMouseCursor = false;
}

void APanPlayerController::BeginPlay()
{
	Super::BeginPlay();
	Georeference = FPanMoon::Find(GetWorld());
	// Mise en scène locale (lumière, ciel, patch de sol) sur chaque machine qui a un joueur à l'écran.
	if (IsLocalController())
	{
		APanWorldSetup::EnsureFor(GetWorld());
	}
	SetInputMode(FInputModeGameOnly());
	FParse::Value(FCommandLine::Get(), TEXT("PanMouse="), MouseScale);
}

bool APanPlayerController::AnyJustPressed(std::initializer_list<FKey> Keys) const
{
	for (const FKey& K : Keys)
	{
		if (WasInputKeyJustPressed(K))
		{
			return true;
		}
	}
	return false;
}

bool APanPlayerController::AnyDown(std::initializer_list<FKey> Keys) const
{
	for (const FKey& K : Keys)
	{
		if (IsInputKeyDown(K))
		{
			return true;
		}
	}
	return false;
}

void APanPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!Georeference)
	{
		Georeference = FPanMoon::Find(GetWorld());
		if (!Georeference)
		{
			return;
		}
	}

	// Au démarrage : en vol au-dessus du site ; dès que le terrain est chargé, on pose le joueur à pied.
	// Les bancs automatiques (-PanCapture, -PanWalk…) pilotent eux-mêmes la caméra et le pion.
	static const bool bBench = FParse::Param(FCommandLine::Get(), TEXT("PanCapture")) || FParse::Param(FCommandLine::Get(), TEXT("PanWalk"))
		|| FParse::Param(FCommandLine::Get(), TEXT("PanPrecision")) || FParse::Param(FCommandLine::Get(), TEXT("PanNet"));
	if (bBench)
	{
		return;
	}

	if (!bAutoLanded)
	{
		const ACesium3DTileset* Tileset = nullptr;
		for (TActorIterator<ACesium3DTileset> It(GetWorld()); It; ++It) { Tileset = *It; break; }
		LoadStableTime = (Tileset && Tileset->GetLoadProgress() >= 99.99f) ? LoadStableTime + DeltaTime : 0.0;
		if (LoadStableTime > 2.0 && GetPawn())
		{
			bAutoLanded = true;
			SwitchTo(EPanMode::Foot);
		}
	}

	if (AnyJustPressed({ EKeys::One, EKeys::NumPadOne, EKeys::Ampersand, EKeys::F1 })) { SwitchTo(EPanMode::Foot); }
	if (AnyJustPressed({ EKeys::Two, EKeys::NumPadTwo, EKeys::E_AccentAigu, EKeys::F2 })) { SwitchTo(EPanMode::Rover); }
	if (AnyJustPressed({ EKeys::Three, EKeys::NumPadThree, EKeys::Quote, EKeys::F3 })) { SwitchTo(EPanMode::Flyer); }
	if (AnyJustPressed({ EKeys::R })) { ResetToSite(); }
	if (AnyJustPressed({ EKeys::Escape })) { UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false); }

	FPanInput Input;
	Input.Move.Y = (AnyDown({ EKeys::W, EKeys::Z, EKeys::Up }) ? 1.0 : 0.0) - (AnyDown({ EKeys::S, EKeys::Down }) ? 1.0 : 0.0);
	Input.Move.X = (AnyDown({ EKeys::D, EKeys::Right }) ? 1.0 : 0.0) - (AnyDown({ EKeys::A, EKeys::Q, EKeys::Left }) ? 1.0 : 0.0);
	float MouseX = 0.f, MouseY = 0.f;
	GetInputMouseDelta(MouseX, MouseY);
	// Échelle proche des réglages par défaut d'Unreal (2,5° par unité de souris).
	Input.Look = FVector2D(MouseX, MouseY) * MouseScale;
	Input.bUp = AnyDown({ EKeys::SpaceBar });
	Input.bUpPressed = AnyJustPressed({ EKeys::SpaceBar });
	Input.bDown = AnyDown({ EKeys::LeftControl, EKeys::C });
	Input.bBoost = AnyDown({ EKeys::LeftShift, EKeys::RightShift });

	if (IPanDrivable* Drivable = Cast<IPanDrivable>(GetPawn()))
	{
		Drivable->PanApplyInput(Input, DeltaTime);
	}
}

bool APanPlayerController::ComputeSpawn(EPanMode NewMode, const FVector& Near, const FVector& Heading, FVector& OutLocation, FRotator& OutRotation) const
{
	UWorld* World = GetWorld();
	const FVector Up = FPanMoon::UpAt(Georeference, Near);
	FVector Ground, Normal;
	const bool bGround = FPanMoon::TraceGround(World, Georeference, Near, Ground, Normal, GetPawn());
	OutRotation = FRotationMatrix::MakeFromXZ(Heading, Up).Rotator();
	switch (NewMode)
	{
	case EPanMode::Foot:
		OutLocation = bGround ? Ground + Up * 120.0 : Near;
		return true;
	case EPanMode::Rover:
		OutLocation = (bGround ? Ground : Near) + Up * 150.0 + Heading * 400.0;
		return true;
	case EPanMode::Flyer:
	default:
		OutLocation = Near + Up * 500.0;
		return true;
	}
}

void APanPlayerController::ServerSpawnAndPossess_Implementation(EPanMode NewMode, FVector Location, FRotator Rotation)
{
	SpawnAndPossess(NewMode, Location, Rotation);
}

void APanPlayerController::SpawnAndPossess(EPanMode NewMode, const FVector& Location, const FRotator& Rotation)
{
	// Sur l'hôte : le point d'apparition vient du client, qui seul a le sol fin sous lui.
	UWorld* World = GetWorld();
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Params.Owner = this;
	APawn* Old = GetPawn();
	APawn* New = nullptr;
	switch (NewMode)
	{
	case EPanMode::Foot:
		New = World->SpawnActor<AMoonCharacter>(AMoonCharacter::StaticClass(), Location, Rotation, Params);
		break;
	case EPanMode::Rover:
		// On reprend le rover garé s'il est à moins de 100 m, sinon on en fait apparaître un.
		if (ParkedRover && (ParkedRover->GetActorLocation() - Location).Length() < 10000.0)
		{
			New = ParkedRover;
		}
		else
		{
			if (ParkedRover)
			{
				ParkedRover->Destroy();
			}
			ParkedRover = World->SpawnActor<AMoonRover>(AMoonRover::StaticClass(), Location, Rotation, Params);
			New = ParkedRover;
		}
		break;
	case EPanMode::Flyer:
	default:
		New = World->SpawnActor<AMoonFlyer>(AMoonFlyer::StaticClass(), Location, Rotation, Params);
		break;
	}
	if (!New || New == Old)
	{
		return;
	}
	UnPossess();
	Possess(New);
	// Le rover reste garé ; le personnage et le véhicule volant disparaissent.
	if (Old && Old != ParkedRover)
	{
		Old->Destroy();
	}
	Mode = NewMode;
}

void APanPlayerController::AcknowledgePossession(APawn* P)
{
	Super::AcknowledgePossession(P);
	if (IPanDrivable* Drivable = Cast<IPanDrivable>(P))
	{
		if (!PendingHeading.IsNearlyZero())
		{
			Drivable->PanSetHeading(PendingHeading);
		}
	}
	if (Cast<AMoonCharacter>(P)) { Mode = EPanMode::Foot; }
	else if (Cast<AMoonRover>(P)) { Mode = EPanMode::Rover; }
	else if (Cast<AMoonFlyer>(P)) { Mode = EPanMode::Flyer; }
	SetViewTarget(P);
}

void APanPlayerController::SwitchTo(EPanMode NewMode)
{
	if (!Georeference)
	{
		return;
	}
	APawn* Old = GetPawn();
	const FVector Near = Old ? Old->GetActorLocation() : FPanMoon::LlhToUnreal(Georeference, FPanMoon::Apollo11Lat, FPanMoon::Apollo11Lon, 1500.0);
	FVector Heading = FPanMoon::EastAt(Georeference, Near);
	if (const IPanDrivable* Drivable = Cast<IPanDrivable>(Old))
	{
		const FVector H = FPanMoon::Tangent(Drivable->PanHeading(), FPanMoon::UpAt(Georeference, Near));
		if (!H.IsNearlyZero())
		{
			Heading = H;
		}
	}
	FVector Location;
	FRotator Rotation;
	if (!ComputeSpawn(NewMode, Near, Heading, Location, Rotation))
	{
		return;
	}
	PendingHeading = Heading;
	ServerSpawnAndPossess(NewMode, Location, Rotation);
}

void APanPlayerController::TeleportOnFoot(double LatDeg, double LonDeg)
{
	if (!Georeference)
	{
		return;
	}
	// Apparition à 10 m au-dessus de l'ellipsoïde local inconnu : la porte d'apparition recale le
	// personnage sur le sol dès qu'il est chargé.
	const FVector At = FPanMoon::LlhToUnreal(Georeference, LatDeg, LonDeg, 3000.0);
	const FVector Heading = FPanMoon::EastAt(Georeference, At);
	PendingHeading = Heading;
	if (AMoonCharacter* Walker = Cast<AMoonCharacter>(GetPawn()))
	{
		Walker->SetActorLocationAndRotation(At, FRotationMatrix::MakeFromXZ(Heading, FPanMoon::UpAt(Georeference, At)).Rotator(),
			false, nullptr, ETeleportType::TeleportPhysics);
		Walker->PanSetHeading(Heading);
		Walker->HoldUntilGround();
		return;
	}
	ServerSpawnAndPossess(EPanMode::Foot, At, FRotationMatrix::MakeFromXZ(Heading, FPanMoon::UpAt(Georeference, At)).Rotator());
}

void APanPlayerController::ResetToSite()
{
	if (!Georeference)
	{
		return;
	}
	const FVector At = FPanMoon::LlhToUnreal(Georeference, FPanMoon::Apollo11Lat, FPanMoon::Apollo11Lon, 1500.0);
	const FVector Heading = -FPanMoon::EastAt(Georeference, At); // soleil dans le dos
	PendingHeading = Heading;
	ServerSpawnAndPossess(EPanMode::Flyer, At, FRotationMatrix::MakeFromXZ(Heading, FPanMoon::UpAt(Georeference, At)).Rotator());
	bAutoLanded = false;
	LoadStableTime = 0.0;
}
