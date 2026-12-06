#include "PanPlayerController.h"
#include "Heritage/PanHeritageCatalog.h"
#include "Heritage/PanHeritageSiteActor.h"
#include "Narrative/PanNarrativeDirector.h"
#include "Narrative/PanNarrativeComponent.h"
#include "Economy/PanEconomyAuthority.h"
#include "UI/PanVisorModel.h"
#include "UI/PanVisorHUD.h"
#include "Slice/PanEra0Subsystem.h"
#include "Audio/PanSoundComponent.h"
#include "Depot/PanDepotActor.h"
#include "CleaningTools/PanPlayerTools.h"
#include "CleaningTools/PanCleaningToolComponent.h"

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
#include "Contracts/PanContracts.h"
#include "Cleaning/PanProvisionalCleaning.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/PlayerState.h"

APanPlayerController::APanPlayerController()
{
	bShowMouseCursor = false;
	// P.É.N.É.L.O.P.E. (E0-6) : un récit par machine, sur le contrôleur local.
	Narrative = CreateDefaultSubobject<UPanNarrativeComponent>(TEXT("Narrative"));
}

void APanPlayerController::TickSlice()
{
	// Branchement de la partie de l'ère 0 (E0-12) sur la machine du joueur, une fois le pion et le HUD là.
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld());
	APanCleaningNet* Net = APanCleaningNet::Get(GetWorld());
	if (!Era0 || !IsLocalController())
	{
		return;
	}
	const uint32 LocalId = PlayerState ? uint32(PlayerState->GetPlayerId()) : 1u;
	if (!bSliceWired && GetPawn())
	{
		bSliceWired = true;
		Pan::Contracts::GameEventBus& Bus = Era0->GetBus();
		Narrative->InitNarrative(LocalId, HasAuthority(), &Bus);
		Bus.Subscribe(Narrative->GetEventSink());
		// Chantier : le point de départ des joueurs, au sol (hauteur Cesium mesurée par le banc réseau).
		Narrative->SetAnchor(TEXT("chantier"), Georeference
			? FPanMoon::LlhToUnreal(Georeference, FPanMoon::StartLat, FPanMoon::StartLon, 593.6)
			: GetPawn()->GetActorLocation());
		for (TActorIterator<APanDepotActor> It(GetWorld()); It; ++It)
		{
			Narrative->SetAnchor(TEXT("depot"), It->GetActorLocation());
			break;
		}
		for (TActorIterator<APanHeritageSiteActor> It(GetWorld()); It; ++It)
		{
			std::vector<Pan::Contracts::HeritageSite> Sites;
			It->GetCatalog().GetSites(Sites);
			if (Narrative->GetDirector()) { Narrative->GetDirector()->SetSites(Sites); }
			It->SetEventSink(&Bus);
			break;
		}
		if (HasAuthority())
		{
			Era0->StartSessionOnce();
		}
	}
	if (!bVisorWired)
	{
		if (APanVisorHUD* Visor = Cast<APanVisorHUD>(GetHUD()))
		{
			bVisorWired = true;
			Era0->GetBus().Subscribe(Visor->GetEventSink());
			if (Pan::Economy::EconomyAuthority* Economy = Era0->GetEconomy())
			{
				Visor->SetEconomyAuthority(Economy);
			}
			if (Net) { Visor->SetCleanliness(Net->GetCleanliness()); }
			Visor->SetLocalPlayerId(LocalId);
		}
	}
	if (Net && Narrative->GetDirector())
	{
		Narrative->GetDirector()->SetTeamCleanedCm2(Net->GetTotalCleanedCm2());
	}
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

	TickSlice();

	// Arrivée en cours de partie : demande l'état de propreté à l'hôte (une fois).
	if (!bRequestedCleanSnapshot && GetNetMode() == NM_Client && APanCleaningNet::Get(GetWorld()))
	{
		bRequestedCleanSnapshot = true;
		ServerRequestCleanSnapshot();
	}

	// Au démarrage : en vol au-dessus du site ; dès que le terrain est chargé, on pose le joueur à pied.
	// Les bancs automatiques (-PanCapture, -PanWalk…) pilotent eux-mêmes la caméra et le pion.
	static const bool bBench = FParse::Param(FCommandLine::Get(), TEXT("PanCapture")) || FParse::Param(FCommandLine::Get(), TEXT("PanWalk"))
		|| FParse::Param(FCommandLine::Get(), TEXT("PanPrecision")) || FParse::Param(FCommandLine::Get(), TEXT("PanNet"));
	if (bBench)
	{
		TickCleaning(DeltaTime); // geste piloté par le banc (bBenchClean)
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

	if (AnyJustPressed({ EKeys::T })) { CycleTool(); }
	if (AnyJustPressed({ EKeys::E }))
	{
		// Interagir (E0-3) : vider la réserve au dépôt le plus proche, s'il est à portée.
		AMoonCharacter* Walker = Cast<AMoonCharacter>(GetPawn());
		if (UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr) { Tools->Interact(); }
	}
	TickCleaning(DeltaTime);
}

void APanPlayerController::TickCleaning(float DeltaTime)
{
	// Geste de nettoyage (E0-3) : le composant d'outils du personnage découpe le geste en passages ;
	// chaque passage part à l'hôte (ServerCleanStroke, appel local sur l'hôte), seul à écrire l'état.
	AMoonCharacter* Walker = Cast<AMoonCharacter>(GetPawn());
	UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr;
	if (!Tools)
	{
		bCleaning = false;
		return;
	}
	if (WiredTools != Tools)
	{
		WiredTools = Tools;
		TWeakObjectPtr<APanPlayerController> Self(this);
		Tools->StrokeRouter = [Self](const Pan::Contracts::CleanStroke& S)
		{
			if (Self.IsValid()) { Self->ServerCleanStroke(APanCleaningNet::FromContract(S)); }
		};
		Tools->UnloadRouter = [Self](const Pan::Contracts::CommandId& Id, APanDepotActor* Depot)
		{
			if (Self.IsValid()) { Self->ServerUnload(Depot, int32(Id.Seq)); }
		};
		if (UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld()))
		{
			Tools->SetEventSink(&Era0->GetBus());
			Tools->SetEconomy(Era0->GetEconomy());
			Tools->GameClockMs = [W = TWeakObjectPtr<UWorld>(GetWorld())]() { return W.IsValid() ? int64(W->GetTimeSeconds() * 1000.0) : int64(0); };
			if (UPanSoundComponent* Sound = Walker->GetSound())
			{
				Era0->GetBus().Subscribe(&Sound->GetEventSink());
			}
		}
	}
	// Pas d'action quand la Matrice de la visière est ouverte : le clic sert à l'interface.
	bool bMatrixOpen = false;
	if (const APanVisorHUD* Visor = Cast<APanVisorHUD>(GetHUD()))
	{
		bMatrixOpen = Visor->GetModel() && Visor->GetModel()->IsMatrixOpen();
	}
	bCleaning = (IsInputKeyDown(EKeys::LeftMouseButton) || bBenchClean) && !Walker->IsWaitingForGround() && !bMatrixOpen;
	if (bCleaning) { Tools->StartPrimary(); } else { Tools->StopPrimary(); }

	// Tête de l'outil visible au sol (anneau de la largeur de l'outil) : le joueur voit où il brosse.
	const FVector HeadU = Tools->GetHeadWorldLocation();
	if (Georeference && !HeadU.Equals(Walker->GetActorLocation(), 1.0))
	{
		const int32 Index = FMath::Clamp(int32(Tools->GetEquippedTool()) - 1, 0, 3);
		const double RadiusCm = FMath::Max(3.0, Pan::Contracts::kGddEra0Tools[Index].WidthMm / 20.0);
		const FVector Up = FPanMoon::UpAt(Georeference, HeadU);
		const FVector East = FPanMoon::EastAt(Georeference, HeadU);
		DrawDebugCircle(GetWorld(), HeadU + Up * 1.0, RadiusCm, 32, bCleaning ? FColor(255, 210, 120) : FColor(160, 160, 160), false, -1.f, 0,
			1.0f, FVector::CrossProduct(Up, East), East, false);
	}
	ToolIndex = FMath::Clamp(int32(Tools->GetEquippedTool()) - 1, 0, 3);
	DustG = Tools->GetReserveG();
}

void APanPlayerController::CycleTool()
{
	// Touche de débogage (le choix d'outil passe par la visière, E0-7) : outil débloqué suivant.
	AMoonCharacter* Walker = Cast<AMoonCharacter>(GetPawn());
	if (UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr)
	{
		for (int32 Step = 1; Step <= 4; ++Step)
		{
			if (Tools->EquipTool(uint8((Tools->GetEquippedTool() - 1 + Step) % 4 + 1)))
			{
				break;
			}
		}
	}
}

void APanPlayerController::ServerCleanStroke_Implementation(FPanNetStroke Stroke)
{
	APanCleaningNet* Net = APanCleaningNet::Get(GetWorld());
	if (!Net)
	{
		return;
	}
	Stroke.Player = PlayerState ? PlayerState->GetPlayerId() : 0;
	int64 Cleaned = 0, Dust = 0;
	int32 Refusal = 0, Flags = 0;
	Net->HostApply(Stroke, Cleaned, Dust, Refusal, &Flags);
	if (Refusal != 0 && Refusal != int32(Pan::Contracts::CleanRefusal::ForbiddenZone))
	{
		UE_LOG(LogTemp, Verbose, TEXT("Passage refusé : joueur %d, séquence %d, raison %d"), Stroke.Player, Stroke.Seq, Refusal);
	}
	MyCleanedCm2 += Cleaned;
	int64 ReserveG = -1;
	if (const UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld()))
	{
		if (Pan::CleaningTools::ToolHost* Host = Era0->GetToolHost())
		{
			ReserveG = Host->ReserveOf(Pan::Contracts::PlayerId(Stroke.Player)).AmountG();
		}
	}
	ClientCleanResult(MyCleanedCm2, ReserveG, Refusal, Cleaned, Dust, Flags);
}

void APanPlayerController::ServerUnload_Implementation(APanDepotActor* Depot, int32 Seq)
{
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld());
	Pan::CleaningTools::ToolHost* Host = Era0 ? Era0->GetToolHost() : nullptr;
	if (!Depot || !Host || !GetPawn())
	{
		return;
	}
	const Pan::Contracts::PlayerId Who = Pan::Contracts::PlayerId(PlayerState ? PlayerState->GetPlayerId() : 0);
	Pan::CleaningTools::Reserve& Reserve = Host->ReserveOf(Who);
	const Pan::Depot::UnloadResult R = Depot->HostUnload(Pan::Contracts::CommandId{ Who, uint32(Seq) }, Era0->NowMs(),
		GetPawn()->GetActorLocation(), Reserve, &Era0->GetBus());
	ClientReserve(Reserve.AmountG(), R.IsAccepted());
}

void APanPlayerController::ClientReserve_Implementation(int64 ReserveG, bool bUnloaded)
{
	AMoonCharacter* Walker = Cast<AMoonCharacter>(GetPawn());
	if (UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr)
	{
		Tools->ReceiveReserveFromHost(ReserveG);
	}
	DustG = ReserveG;
}

void APanPlayerController::ServerRequestCleanSnapshot_Implementation()
{
	if (APanCleaningNet* Net = APanCleaningNet::Get(GetWorld()))
	{
		Net->HostSendSnapshot(this);
	}
}

void APanPlayerController::ClientCleanTile_Implementation(const TArray<uint8>& Rle)
{
	if (APanCleaningNet* Net = APanCleaningNet::Get(GetWorld()))
	{
		Net->ClientReceiveTile(Rle);
	}
}

void APanPlayerController::ClientCleanSnapshotDone_Implementation(int64 SnapshotOrder, int64 TotalCleanedCm2)
{
	if (APanCleaningNet* Net = APanCleaningNet::Get(GetWorld()))
	{
		Net->ClientSnapshotDone(SnapshotOrder, TotalCleanedCm2);
	}
}

void APanPlayerController::ClientCleanResult_Implementation(int64 CleanedTotalCm2, int64 ReserveG, int32 Refusal, int64 StrokeCleanedCm2, int64 StrokeDustG, int32 Flags)
{
	MyCleanedCm2 = CleanedTotalCm2;
	LastRefusal = Refusal;
	AMoonCharacter* Walker = Cast<AMoonCharacter>(GetPawn());
	if (UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr)
	{
		Pan::Contracts::CleanResult R;
		R.Refusal = Pan::Contracts::CleanRefusal(Refusal);
		R.CleanedCm2 = StrokeCleanedCm2;
		R.DustG = StrokeDustG;
		R.Flags = uint32_t(Flags);
		Tools->ReceiveStrokeResult(R);
		if (ReserveG >= 0)
		{
			Tools->ReceiveReserveFromHost(ReserveG);
		}
		DustG = Tools->GetReserveG();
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
		// Envoie d'abord le mouvement en attente : sinon le Character Movement le fusionne avec le
		// suivant et remet le personnage à son point de départ (téléportation annulée en silence).
		Walker->GetCharacterMovement()->FlushServerMoves();
		Walker->SetActorLocationAndRotation(At, FRotationMatrix::MakeFromXZ(Heading, FPanMoon::UpAt(Georeference, At)).Rotator(),
			false, nullptr, ETeleportType::TeleportPhysics);
		Walker->PanSetHeading(Heading);
		Walker->HoldUntilGround();
		Walker->TeleportProbe = At;
		UE_LOG(LogTemp, Display, TEXT("Téléportation à pied vers %.5f, %.5f : écart restant %.1f m"), LatDeg, LonDeg,
			(Walker->GetActorLocation() - At).Length() / 100.0);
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
	const FVector At = FPanMoon::LlhToUnreal(Georeference, FPanMoon::StartLat, FPanMoon::StartLon, 1500.0);
	const FVector Heading = -FPanMoon::EastAt(Georeference, At); // soleil dans le dos
	PendingHeading = Heading;
	ServerSpawnAndPossess(EPanMode::Flyer, At, FRotationMatrix::MakeFromXZ(Heading, FPanMoon::UpAt(Georeference, At)).Rotator());
	bAutoLanded = false;
	LoadStableTime = 0.0;
}
