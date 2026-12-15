#include "MoonCharacter.h"

#include "Camera/CameraComponent.h"
#include "Cesium3DTileset.h"
#include "Components/CapsuleComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"
#include "Audio/PanSoundComponent.h"
#include "CleaningTools/PanCleaningToolComponent.h"
#include "PanMoon.h"
#include "Slice/PanEra0Subsystem.h"
#include "Contracts/PanContracts.h"
#include "Economy/PanEconomyAuthority.h"
#include "RadialGravityComponent.h"
#include "UObject/ConstructorHelpers.h"

UPanCharacterMovement::UPanCharacterMovement()
{
	// Position décidée par le client : l'hôte la prend telle quelle, sans correction.
	bServerAcceptClientAuthoritativePosition = true;
	bIgnoreClientMovementErrorChecksAndCorrection = true;
	// Personnages distants : interpolation linéaire entre positions reçues.
	NetworkSmoothingMode = ENetworkSmoothingMode::Linear;
}

void UPanCharacterMovement::SimulateMovement(float DeltaTime)
{
	// Pas d'extrapolation physique des personnages distants : la machine qui les voit n'a souvent pas
	// le sol fin sous eux (Cesium charge selon sa propre caméra) et les ferait tomber entre deux
	// positions reçues. Le lissage réseau fait le reste.
	if (CharacterOwner && CharacterOwner->GetLocalRole() == ROLE_SimulatedProxy)
	{
		return;
	}
	Super::SimulateMovement(DeltaTime);
}

void UPanCharacterMovement::ClientAdjustPosition_Implementation(float TimeStamp, FVector NewLoc, FVector NewVel, FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, TOptional<FRotator> OptionalRotation)
{
	UE_LOG(LogTemp, Display, TEXT("Correction de l'hôte : %.1f m (base %d, relative %d)"), UpdatedComponent ? (UpdatedComponent->GetComponentLocation() - NewLoc).Length() / 100.0 : -1.0, bHasBase ? 1 : 0, bBaseRelativePosition ? 1 : 0);
	Super::ClientAdjustPosition_Implementation(TimeStamp, NewLoc, NewVel, NewMovementBaseInterfaceData, NewBaseBoneName, bHasBase, bBaseRelativePosition, ServerMovementMode, OptionalRotation);
}

void UPanCharacterMovement::ClientVeryShortAdjustPosition_Implementation(float TimeStamp, FVector NewLoc, FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode)
{
	UE_LOG(LogTemp, Display, TEXT("Correction courte de l'hôte : %.1f m"), UpdatedComponent ? (UpdatedComponent->GetComponentLocation() - NewLoc).Length() / 100.0 : -1.0);
	Super::ClientVeryShortAdjustPosition_Implementation(TimeStamp, NewLoc, NewMovementBaseInterfaceData, NewBaseBoneName, bHasBase, bBaseRelativePosition, ServerMovementMode);
}

AMoonCharacter::AMoonCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UPanCharacterMovement>(ACharacter::CharacterMovementComponentName))
{
	PrimaryActorTick.bCanEverTick = true;
	RadialGravity = CreateDefaultSubobject<URadialGravityComponent>(TEXT("RadialGravity"));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.0, 0.0, 70.0)); // yeux à ~1,6 m du sol
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(80.f);

	Tools = CreateDefaultSubobject<UPanCleaningToolComponent>(TEXT("Outils"));
	Sound = CreateDefaultSubobject<UPanSoundComponent>(TEXT("Son"));

	// Silhouette simple (cylindre de 1,8 m) : visible des autres joueurs seulement.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetStaticMesh(CylinderMesh.Object);
	Body->SetRelativeScale3D(FVector(0.6, 0.6, 1.8)); // cylindre du moteur : 100 cm de haut
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Body->SetOwnerNoSee(true);

	// Lampe frontale : cône de 30° sur 40 m, éteinte jusqu'à l'achat (la nuit lunaire et les cratères à l'ombre).
	HeadLamp = CreateDefaultSubobject<USpotLightComponent>(TEXT("LampeFrontale"));
	HeadLamp->SetupAttachment(Camera);
	HeadLamp->SetRelativeLocation(FVector(10.0, 0.0, 8.0));
	HeadLamp->SetIntensity(20000.f);
	HeadLamp->SetAttenuationRadius(4000.f);
	HeadLamp->SetInnerConeAngle(12.f);
	HeadLamp->SetOuterConeAngle(30.f);
	HeadLamp->SetCastShadows(false);
	HeadLamp->SetVisibility(false);

	// L'orientation est pilotée ici (repère local de la gravité), pas par le contrôleur.
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	// Réseau : bulle de détail de 2 km ; rotations répliquées finement (au 1/180 de degré).
	SetNetCullDistanceSquared(4.0e10);
	GetReplicatedMovement_Mutable().RotationQuantizationLevel = ERotatorQuantization::ShortComponents;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->MaxWalkSpeed = WalkSpeed;
	Move->JumpZVelocity = BaseJumpZVelocity; // ~2,8 m de haut sous 1,62 m/s²
	Move->AirControl = 0.35f;
	Move->BrakingDecelerationWalking = 600.f;
	Move->GroundFriction = 4.f;
}

void AMoonCharacter::BeginPlay()
{
	Super::BeginPlay();
	HoldUntilGround();
}

void AMoonCharacter::SetBase(UPrimitiveComponent* NewBase, const FName BoneName, bool bNotifyActor)
{
	// Une tuile Cesium ou le patch de sol local n'existent que sur cette machine : en faire la « base de
	// mouvement » fait envoyer à l'hôte une position RELATIVE à un objet qu'il ne connaît pas (il la
	// lit alors comme absolue : 690 m d'écart mesurés en R1). Seuls les objets répliqués (rover…)
	// peuvent servir de base.
	if (NewBase && (!NewBase->GetOwner() || !NewBase->GetOwner()->GetIsReplicated()))
	{
		NewBase = nullptr;
	}
	Super::SetBase(NewBase, BoneName, bNotifyActor);
}

void AMoonCharacter::SetBase(FMovementBaseInterfaceData* MovementBaseInterfaceData, const FName BoneName, bool bNotifyActor)
{
	// Variante utilisée par le Character Movement depuis UE 5.6 : même règle que ci-dessus.
	if (MovementBaseInterfaceData && MovementBaseInterfaceData->IsValid())
	{
		const AActor* BaseOwner = Cast<AActor>(MovementBaseInterfaceData->GetMovementBaseObjectOwner());
		if (const UActorComponent* Comp = Cast<UActorComponent>(MovementBaseInterfaceData->GetMovementBaseObject()))
		{
			BaseOwner = Comp->GetOwner();
		}
		if (!BaseOwner || !BaseOwner->GetIsReplicated())
		{
			FMovementBaseInterfaceData Empty;
			Super::SetBase(&Empty, NAME_None, bNotifyActor);
			return;
		}
	}
	Super::SetBase(MovementBaseInterfaceData, BoneName, bNotifyActor);
}

void AMoonCharacter::HoldUntilGround()
{
	bWaitingForGround = true;
	GroundWait = 0.0;
	StableLoad = 0.0;
}

void AMoonCharacter::Tick(float DeltaSeconds)
{
	if (!TeleportProbe.IsZero())
	{
		UE_LOG(LogTemp, Display, TEXT("%s : tick après téléportation, à %.1f m de la cible"), *GetName(), (GetActorLocation() - TeleportProbe).Length() / 100.0);
		TeleportProbe = FVector::ZeroVector;
	}
	Super::Tick(DeltaSeconds);
	const ACesiumGeoreference* Geo = FPanMoon::Find(GetWorld());
	if (!Geo)
	{
		return;
	}

	if (IsLocallyControlled())
	{
		if (!LastTickLocation.IsZero() && (GetActorLocation() - LastTickLocation).Length() > 100000.0)
		{
			UE_LOG(LogTemp, Display, TEXT("%s : saut de %.0f m (mode %d, attente du sol %d)"), *GetName(),
				(GetActorLocation() - LastTickLocation).Length() / 100.0, int32(GetCharacterMovement()->MovementMode), bWaitingForGround ? 1 : 0);
		}
		LastTickLocation = GetActorLocation();
		if (bWaitingForGround)
		{
			GroundWait += DeltaSeconds;
			const ACesium3DTileset* Tileset = nullptr;
			for (TActorIterator<ACesium3DTileset> It(GetWorld()); It; ++It) { Tileset = *It; break; }
			StableLoad = (!Tileset || Tileset->GetLoadProgress() >= 99.99f) ? StableLoad + DeltaSeconds : 0.0;
			FVector Ground, Normal;
			const bool bHit = FPanMoon::TraceGround(GetWorld(), Geo, GetActorLocation(), Ground, Normal, this);
			if (bHit && StableLoad > 1.0)
			{
				// Sol fin chargé : on repose le personnage juste au-dessus et on le libère.
				const FVector Up = FPanMoon::UpAt(Geo, Ground);
				GetCharacterMovement()->FlushServerMoves(); // voir APanPlayerController::TeleportOnFoot
				SetActorLocation(Ground + Up * (GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 5.0), false, nullptr, ETeleportType::TeleportPhysics);
				GetCharacterMovement()->SetMovementMode(MOVE_Falling);
				LastTickLocation = GetActorLocation();
				bWaitingForGround = false;
				LastGroundWait = GroundWait;
			}
			else
			{
				GetCharacterMovement()->StopMovementImmediately();
				GetCharacterMovement()->SetMovementMode(MOVE_None);
			}
		}

		// Cap envoyé à l'hôte quand il change (20 fois par seconde au plus).
		HeadingSendTimer += DeltaSeconds;
		if (!HasAuthority() && HeadingSendTimer > 0.05 && !Heading.Equals(SentHeading, 1e-4))
		{
			HeadingSendTimer = 0.0;
			SentHeading = Heading;
			ServerSetHeading(Heading);
		}
	}
	else if (HasAuthority() && !Heading.IsNearlyZero())
	{
		// Copie du joueur distant sur l'hôte : orientation = cap reçu, dans le repère local.
		const FVector Up = -RadialGravity->GetGravityDirection();
		const FVector Forward = FPanMoon::Tangent(Heading, Up);
		if (!Forward.IsNearlyZero())
		{
			SetActorRotation(FRotationMatrix::MakeFromXZ(Forward, Up).Rotator());
		}
	}
}

void AMoonCharacter::ServerSetHeading_Implementation(FVector_NetQuantizeNormal InHeading)
{
	Heading = InHeading;
}

FVector AMoonCharacter::PanHeading() const
{
	return Heading.IsNearlyZero() ? GetActorForwardVector() : Heading;
}

void AMoonCharacter::SetBenchPitch(float InPitch)
{
	Pitch = InPitch;
	Camera->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));
}

void AMoonCharacter::PanSetHeading(const FVector& InHeading)
{
	Heading = InHeading;
	Pitch = 0.f;
}

void AMoonCharacter::PanApplyInput(const FPanInput& Input, float DeltaTime)
{
	const FVector Up = -RadialGravity->GetGravityDirection();

	// Cap transporté sur le plan tangent : il ne dérive pas quand on fait le tour de la Lune.
	FVector Forward = (Heading.IsNearlyZero() ? GetActorForwardVector() : Heading);
	Forward = (Forward - Up * FVector::DotProduct(Forward, Up)).GetSafeNormal();
	if (Forward.IsNearlyZero())
	{
		Forward = (GetActorForwardVector() - Up * FVector::DotProduct(GetActorForwardVector(), Up)).GetSafeNormal();
	}
	Forward = Forward.RotateAngleAxis(Input.Look.X * LookSensitivity, Up);
	Heading = Forward;
	Pitch = FMath::Clamp(Pitch + Input.Look.Y * LookSensitivity, -89.f, 89.f);

	SetActorRotation(FRotationMatrix::MakeFromXZ(Forward, Up).Rotator());
	Camera->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));

	const FVector Right = FVector::CrossProduct(Up, Forward);
	const FVector Wish = Forward * Input.Move.Y + Right * Input.Move.X;
	if (!Wish.IsNearlyZero())
	{
		AddMovementInput(Wish.GetClampedToMaxSize(1.0), 1.f);
	}

	ApplyGear(DeltaTime, Input.bBoost);

	if (Input.bUpPressed)
	{
		Jump();
	}
	else if (!Input.bUp)
	{
		StopJumping();
	}
}

void AMoonCharacter::ApplyGear(double DeltaSeconds, bool bBoost)
{
	// Améliorations de la Matrice (décidé le 15/12) : les bottes accélèrent la marche et la course
	// HORS nettoyage seulement (l'outil garde son allure quand on nettoie), plafond ×1,45 ; le saut
	// monte jusqu'à ~4,4 m. L'économie n'existe que chez l'hôte (ou en solo) : un client garde les
	// valeurs de base tant que le miroir de l'économie n'est pas branché (intégration coop).
	Pan::Contracts::PlayerModifiers Mods;
	bool bLamp = false;
	bAbsorbersUnlocked = false;
	if (const UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld()))
	{
		if (const Pan::Economy::EconomyAuthority* Eco = Era0->GetEconomy())
		{
			Mods = Eco->GetPlayerModifiers();
			bLamp = Eco->IsFeatureUnlocked(Pan::Contracts::FeatureId::HeadLamp);
			bAbsorbersUnlocked = Eco->IsFeatureUnlocked(Pan::Contracts::FeatureId::ShockAbsorbers);
		}
	}
	const bool bCleaning = Tools && Tools->IsPrimaryHeld();
	const float Boots = bCleaning ? 1.f : static_cast<float>(Mods.MoveSpeed) / 1000.f;
	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = BenchSpeedOverride > 0.f ? BenchSpeedOverride : (bBoost ? SprintSpeed : WalkSpeed) * Boots;
	// Hauteur ∝ v², donc v = v0 × √(facteur de hauteur).
	Move->JumpZVelocity = BaseJumpZVelocity * FMath::Sqrt(static_cast<float>(Mods.JumpHeight) / 1000.f);

	// Amortisseurs : pas de freinage pendant la glisse qui suit la réception d'un saut.
	LandingGlide = FMath::Max(0.0, LandingGlide - DeltaSeconds);
	const bool bGlide = LandingGlide > 0.0;
	Move->BrakingDecelerationWalking = bGlide ? 0.f : 600.f;
	Move->GroundFriction = bGlide ? 0.f : 4.f;

	if (HeadLamp && HeadLamp->IsVisible() != bLamp)
	{
		HeadLamp->SetVisibility(bLamp);
	}
}

void AMoonCharacter::Landed(const FHitResult& Hit)
{
	Super::Landed(Hit);
	if (bAbsorbersUnlocked)
	{
		LandingGlide = ShockAbsorberGlide;
	}
}

void AMoonCharacter::GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const
{
	OutLocation = Camera->GetComponentLocation();
	OutRotation = Camera->GetComponentRotation();
}

void AMoonCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld()))
	{
		if (Sound)
		{
			Era0->GetBus().Unsubscribe(&Sound->GetEventSink());
		}
	}
	Super::EndPlay(EndPlayReason);
}
