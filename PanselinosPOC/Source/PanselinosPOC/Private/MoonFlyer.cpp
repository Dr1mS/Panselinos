#include "MoonFlyer.h"

#include "Camera/CameraComponent.h"
#include "CesiumGeoreference.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "PanClientAuthority.h"
#include "PanMoon.h"
#include "UObject/ConstructorHelpers.h"

AMoonFlyer::AMoonFlyer()
{
	PrimaryActorTick.bCanEverTick = true;
	// Réseau : déplacement décidé par la machine qui pilote (UPanClientAuthorityComponent).
	bReplicates = true;
	SetReplicatingMovement(true);
	SetNetCullDistanceSquared(4.0e10); // bulle de détail de 2 km (architecture réseau)
	Authority = CreateDefaultSubobject<UPanClientAuthorityComponent>(TEXT("ClientAuthority"));

	Collision = CreateDefaultSubobject<USphereComponent>(TEXT("Collision"));
	Collision->SetSphereRadius(200.f);
	Collision->SetCollisionProfileName(UCollisionProfile::Pawn_ProfileName);
	RootComponent = Collision;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> ConeMesh(TEXT("/Engine/BasicShapes/Cone.Cone"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));

	Hull = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Hull"));
	Hull->SetupAttachment(Collision);
	Hull->SetStaticMesh(ConeMesh.Object);
	Hull->SetRelativeRotation(FRotator(-90.0, 0.0, 0.0)); // pointe vers l'avant
	Hull->SetRelativeScale3D(FVector(1.2, 1.2, 3.0));
	Hull->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Wing = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wing"));
	Wing->SetupAttachment(Collision);
	Wing->SetStaticMesh(CubeMesh.Object);
	Wing->SetRelativeLocation(FVector(-60.0, 0.0, 0.0));
	Wing->SetRelativeScale3D(FVector(1.0, 5.0, 0.1));
	Wing->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Collision);
	Arm->TargetArmLength = 1400.f;
	Arm->SocketOffset = FVector(0.0, 0.0, 250.0);
	Arm->bDoCollisionTest = false;
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 12.f;

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);
	Camera->SetFieldOfView(80.f);

	AutoPossessAI = EAutoPossessAI::Disabled;
}

void AMoonFlyer::BeginPlay()
{
	Super::BeginPlay();
	Georeference = FPanMoon::Find(GetWorld());
}

void AMoonFlyer::PanApplyInput(const FPanInput& Input, float DeltaTime)
{
	if (!Georeference)
	{
		return;
	}
	const FVector Up = FPanMoon::UpAt(Georeference, GetActorLocation());
	FVector Forward = FPanMoon::Tangent(Heading.IsNearlyZero() ? GetActorForwardVector() : Heading, Up);
	if (Forward.IsNearlyZero())
	{
		Forward = FPanMoon::EastAt(Georeference, GetActorLocation());
	}
	Forward = Forward.RotateAngleAxis(Input.Look.X * 0.15f, Up);
	Heading = Forward;
	Pitch = FMath::Clamp(Pitch + Input.Look.Y * 0.15f, -89.f, 89.f);

	const FVector Right = FVector::CrossProduct(Up, Forward);
	const FVector Look = Forward.RotateAngleAxis(-Pitch, Right);
	SetActorRotation(FRotationMatrix::MakeFromXZ(Look, Up).Rotator());

	WishDirection = Look * Input.Move.Y + Right * Input.Move.X
		+ Up * ((Input.bUp ? 1.0 : 0.0) - (Input.bDown ? 1.0 : 0.0));
	WishDirection = WishDirection.GetClampedToMaxSize(1.0);
	bBoost = Input.bBoost;
}

void AMoonFlyer::Tick(float DeltaTime)
{
	Super::Tick(DeltaTime);
	if (!Georeference)
	{
		Georeference = FPanMoon::Find(GetWorld());
		if (!Georeference)
		{
			return;
		}
	}

	// Sur les machines qui ne pilotent pas, la position vient du réseau.
	if (!IsLocallyControlled())
	{
		return;
	}

	// Altitude au-dessus du sol (ou de l'ellipsoïde si le sol n'est pas chargé).
	FVector Ground, Normal;
	const FVector Location = GetActorLocation();
	if (FPanMoon::TraceGround(GetWorld(), Georeference, Location, Ground, Normal, this))
	{
		AltitudeAboveGroundM = (Location - Ground).Length() / 100.0;
	}
	else
	{
		AltitudeAboveGroundM = FPanMoon::UnrealToLlh(Georeference, Location).Z;
	}

	const double Speed = FMath::Clamp(FMath::Max(AltitudeAboveGroundM, 0.0) * SpeedPerAltitude, (double)MinSpeedMs, (double)MaxSpeedMs)
		* (bBoost ? BoostFactor : 1.0) * 100.0;
	const FVector Target = WishDirection * Speed;
	Velocity = FMath::VInterpTo(Velocity, Target, DeltaTime, 3.0f);

	FHitResult Hit;
	AddActorWorldOffset(Velocity * DeltaTime, true, &Hit);
	if (Hit.bBlockingHit)
	{
		// Glisse le long du sol au lieu de s'arrêter net.
		Velocity = FVector::VectorPlaneProject(Velocity, Hit.ImpactNormal);
	}
}
