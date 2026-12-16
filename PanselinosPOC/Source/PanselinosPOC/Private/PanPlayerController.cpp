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
#include "CleanFeel/PanCleanFeelSubsystem.h"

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
	// Site patrimonial pas encore prêt (client qui arrive dans VS_Ere0) : on attend son catalogue. Sans
	// cette garde, le client plantait sur GetSites (banc V du 6 décembre, deux clients sur trois).
	bool bHeritageReady = true;
	for (TActorIterator<APanHeritageSiteActor> It(GetWorld()); It; ++It) { bHeritageReady = It->HasCatalog(); break; }
	if (!bSliceWired && GetPawn() && bHeritageReady)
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
			// Scan du patrimoine (E0-8) : l'hôte (ou le solo) tranche avec l'économie ; la certification de
			// l'aire du site prend la séquence d'hôte suivante du registre.
			if (HasAuthority() && Era0->GetEconomy())
			{
				Pan::Economy::EconomyAuthority* Eco = Era0->GetEconomy();
				It->BindHostServices(*Eco, [Eco]()
				{
					uint32_t Seq = 0;
					for (const Pan::Contracts::TxRecord& R : Eco->GetLedger())
					{
						if (R.Request.Id.Player == Pan::Contracts::kNoPlayer && R.Request.Id.Seq > Seq) Seq = R.Request.Id.Seq;
					}
					return Pan::Contracts::CommandId{ Pan::Contracts::kNoPlayer, Seq + 1 };
				});
			}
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
			// Achats de la Matrice : par la session coop (soumis par l'hôte, ou envoyés à l'hôte).
			Visor->PurchaseRouter = [W = TWeakObjectPtr<UWorld>(GetWorld())](const Pan::Contracts::TxRequest& Request)
			{
				if (APanCleaningNet* N = W.IsValid() ? APanCleaningNet::Get(W.Get()) : nullptr) { N->SubmitPurchase(Request); }
			};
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
		// Interagir : scanner l'objet patrimonial visé s'il y en a un à portée (Proposition : même touche que
		// le dépôt, pour ne pas ajouter de touche), sinon vider la réserve au dépôt le plus proche (E0-3).
		AMoonCharacter* Walker = Cast<AMoonCharacter>(GetPawn());
		if (!TryScanHeritage())
		{
			if (UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr) { Tools->Interact(); }
		}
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
		// Routeurs de la coop (E0-10) : posés par APanCleaningNet dès que la session est ouverte.
		APanCleaningNet* Net = APanCleaningNet::Get(GetWorld());
		UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld());
		if (Net && Era0 && Net->WireLocalTools(Tools))
		{
			WiredTools = Tools;
			Tools->SetEventSink(&Era0->GetBus());
			// Creusé instantané et outil en 3D (PR 15) : le sous-système lit nos outils à chaque trame.
			if (UPanCleanFeelSubsystem* Feel = UPanCleanFeelSubsystem::Get(GetWorld())) { Feel->SetLocalTools(Tools->GetCore()); }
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
	// L'outil en 3D du creusé (PR 15) remplace l'anneau ; -PanAnneau le remet (comparaison).
	static const bool bRing = FParse::Param(FCommandLine::Get(), TEXT("PanAnneau"));
	if (bRing && Georeference && !HeadU.Equals(Walker->GetActorLocation(), 1.0))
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
	// Ressenti du nettoyage (PR 15) : outil, action tenue, réserve et total pour le son de contact.
	if (UPanCleanFeelSubsystem* Feel = UPanCleanFeelSubsystem::Get(GetWorld()))
	{
		const APanCleaningNet* Net = APanCleaningNet::Get(GetWorld());
		Feel->SetPlayerState(Pan::Contracts::ToolId(Tools->GetEquippedTool()), bCleaning, Tools->GetReserveG(), Tools->GetReserveCapacityG(),
			Net ? Net->GetTotalCleanedCm2() : 0);
	}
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

void APanPlayerController::ServerCoop_Implementation(const TArray<uint8>& Packet)
{
	if (APanCleaningNet* Net = APanCleaningNet::Get(GetWorld()))
	{
		Net->HostReceive(this, Packet);
	}
}

void APanPlayerController::ClientCoop_Implementation(const TArray<uint8>& Packet)
{
	if (APanCleaningNet* Net = APanCleaningNet::Get(GetWorld()))
	{
		Net->ClientReceive(Packet);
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

bool APanPlayerController::TryScanHeritage()
{
	AMoonCharacter* Walker = Cast<AMoonCharacter>(GetPawn());
	if (!Walker) return false;
	APanHeritageSiteActor* Site = nullptr;
	for (TActorIterator<APanHeritageSiteActor> It(GetWorld()); It; ++It) { Site = *It; break; }
	if (!Site || !Site->HasCatalog()) return false;
	FVector ViewLoc;
	FRotator ViewRot;
	GetPlayerViewPoint(ViewLoc, ViewRot);
	// Cône de 12° : viser un objet de 30 cm à quelques mètres au clavier et à la souris (Proposition ; 5° par défaut).
	const FName Target = Site->FindScanTarget(ViewLoc, ViewRot.Vector(), 12.f);
	if (Target.IsNone()) return false;
	const Pan::Contracts::HeritageObjectId Object = Pan::Contracts::KeyToId(TCHAR_TO_UTF8(*Target.ToString()));
	UPanCleaningToolComponent* Tools = Walker->GetTools();
	const UWorld* World = GetWorld();
	const int64 NowMs = World ? int64(World->GetTimeSeconds() * 1000.0) : 0;
	if (HasAuthority())
	{
		Pan::Heritage::ScanRequest Request;
		const uint32 LocalId = PlayerState ? uint32(PlayerState->GetPlayerId()) : 1u;
		Request.Id = Pan::Contracts::CommandId{ LocalId, (Tools && Tools->NextTxSeq) ? Tools->NextTxSeq() : ++FallbackScanSeq };
		Request.Object = Object;
		Request.PlayerWhere = Site->ToMoonFixed(Walker->GetActorLocation());
		Request.TimeMs = NowMs;
		const Pan::Heritage::ScanOutcome Out = Site->HostRequestScan(Request);
		UE_LOG(LogTemp, Display, TEXT("Patrimoine : scan de %s %s (refus %d, état %d, site traité %s)"), *Target.ToString(),
			Out.IsAccepted() ? TEXT("accepté") : TEXT("refusé"), int32(Out.Refusal), int32(Out.Tx.Status), Out.bSiteTreated ? TEXT("oui") : TEXT("non"));
		if (Out.IsAccepted() && Tools) Tools->RefreshEconomy();
		return true;
	}
	// Client : la commande Scan part à l'hôte par la coop (Proposition : l'hôte ne refait pas le contrôle de
	// portée, déjà fait ici ; l'événement « scan » n'est émis que pour un scan de l'hôte).
	if (APanCleaningNet* Net = APanCleaningNet::Get(GetWorld()))
	{
		Pan::Contracts::TxRequest Tx;
		Tx.Kind = Pan::Contracts::TxKind::Scan;
		Tx.Target = Object;
		Tx.Quantity = 1;
		Tx.TimeMs = NowMs;
		Net->SubmitPurchase(Tx);
		UE_LOG(LogTemp, Display, TEXT("Patrimoine : scan de %s envoyé à l'hôte"), *Target.ToString());
		return true;
	}
	return false;
}
