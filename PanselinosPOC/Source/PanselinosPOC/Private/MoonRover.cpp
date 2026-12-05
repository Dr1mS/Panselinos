#include "MoonRover.h"

#include "Camera/CameraComponent.h"
#include "CesiumGeoreference.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/SpringArmComponent.h"
#include "PanClientAuthority.h"
#include "PanMoon.h"
#include "UObject/ConstructorHelpers.h"

AMoonRover::AMoonRover()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	// Réseau : déplacement décidé par la machine qui pilote (UPanClientAuthorityComponent).
	bReplicates = true;
	SetReplicatingMovement(true);
	SetNetCullDistanceSquared(4.0e10); // bulle de détail de 2 km (architecture réseau)
	Authority = CreateDefaultSubobject<UPanClientAuthorityComponent>(TEXT("ClientAuthority"));

	Body = CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));
	Body->SetBoxExtent(FVector(150.0, 90.0, 30.0));
	Body->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
	Body->SetSimulatePhysics(true);
	Body->SetEnableGravity(false); // gravité radiale appliquée à la main
	Body->SetLinearDamping(0.02f);
	Body->SetAngularDamping(1.5f);
	RootComponent = Body;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	Chassis = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Chassis"));
	Chassis->SetupAttachment(Body);
	Chassis->SetStaticMesh(CubeMesh.Object);
	Chassis->SetRelativeScale3D(FVector(3.0, 1.8, 0.5));
	Chassis->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Mast = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mast"));
	Mast->SetupAttachment(Body);
	Mast->SetStaticMesh(CubeMesh.Object);
	Mast->SetRelativeLocation(FVector(110.0, 0.0, 70.0));
	Mast->SetRelativeScale3D(FVector(0.1, 0.1, 1.2));
	Mast->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	WheelOffsetsCm = {
		FVector(120.0, -95.0, -25.0), FVector(120.0, 95.0, -25.0),
		FVector(-120.0, -95.0, -25.0), FVector(-120.0, 95.0, -25.0) };
	for (int32 I = 0; I < WheelOffsetsCm.Num(); ++I)
	{
		UStaticMeshComponent* Wheel = CreateDefaultSubobject<UStaticMeshComponent>(*FString::Printf(TEXT("Wheel%d"), I));
		Wheel->SetupAttachment(Body);
		Wheel->SetStaticMesh(CylinderMesh.Object);
		Wheel->SetRelativeScale3D(FVector(WheelRadiusM * 2.0, WheelRadiusM * 2.0, 0.25));
		Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		WheelMeshes.Add(Wheel);
	}
	WheelCompressionM.Init(0.f, WheelOffsetsCm.Num());
	WheelSpinDeg.Init(0.f, WheelOffsetsCm.Num());

	Arm = CreateDefaultSubobject<USpringArmComponent>(TEXT("Arm"));
	Arm->SetupAttachment(Body);
	Arm->TargetArmLength = 900.f;
	Arm->SocketOffset = FVector(0.0, 0.0, 150.0);
	Arm->bDoCollisionTest = false;
	Arm->bEnableCameraLag = true;
	Arm->CameraLagSpeed = 8.f;
	Arm->SetUsingAbsoluteRotation(true);

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(Arm);
	Camera->SetFieldOfView(80.f);

	AutoPossessAI = EAutoPossessAI::Disabled;
}

void AMoonRover::BeginPlay()
{
	Super::BeginPlay();
	Georeference = FPanMoon::Find(GetWorld());
	// Masse et centre de gravité réglés ici : dans le constructeur, le moteur n'est pas prêt.
	Body->SetMassOverrideInKg(NAME_None, MassKg, true);
	Body->SetCenterOfMass(FVector(0.0, 0.0, -25.0));
}

FVector AMoonRover::PanHeading() const
{
	if (!Georeference)
	{
		return GetActorForwardVector();
	}
	return FPanMoon::Tangent(GetActorForwardVector(), FPanMoon::UpAt(Georeference, GetActorLocation()));
}

void AMoonRover::PanApplyInput(const FPanInput& Input, float DeltaTime)
{
	Throttle = FMath::Clamp(Input.Move.Y, -1.0, 1.0);
	Steer = FMath::Clamp(Input.Move.X, -1.0, 1.0);
	bHandbrake = Input.bUp;
	bBoost = Input.bBoost;
	CamYaw += Input.Look.X * 0.15f;
	CamPitch = FMath::Clamp(CamPitch + Input.Look.Y * 0.15f, -70.f, 20.f);
}

void AMoonRover::Tick(float DeltaTime)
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
	// Suspension et gravité seulement là où le rover simule sa physique (pilote, ou hôte s'il est garé).
	if (Body->IsSimulatingPhysics())
	{
		SimulateSuspension(DeltaTime);
	}

	// Caméra : derrière le rover, horizon local de niveau.
	const FVector Up = FPanMoon::UpAt(Georeference, GetActorLocation());
	FVector Forward = FPanMoon::Tangent(GetActorForwardVector(), Up);
	if (Forward.IsNearlyZero())
	{
		Forward = FPanMoon::Tangent(GetActorUpVector(), Up);
	}
	Forward = Forward.RotateAngleAxis(CamYaw, Up);
	const FVector Right = FVector::CrossProduct(Up, Forward);
	const FVector Look = Forward.RotateAngleAxis(-CamPitch, Right);
	Arm->SetWorldRotation(FRotationMatrix::MakeFromXZ(Look, Up).Rotator());
}

void AMoonRover::SimulateSuspension(float DeltaTime)
{
	const FTransform T = Body->GetComponentTransform();
	const FVector BodyUp = T.GetUnitAxis(EAxis::Z);
	const FVector BodyForward = T.GetUnitAxis(EAxis::X);
	const FVector Up = FPanMoon::UpAt(Georeference, GetActorLocation());

	// Gravité lunaire vers le centre (accélération, cm/s²).
	Body->AddForce(-Up * FPanMoon::Gravity * 100.0, NAME_None, true);

	const double SpeedForward = FVector::DotProduct(Body->GetPhysicsLinearVelocity(), BodyForward) / 100.0;
	const double Top = bBoost ? BoostTopSpeedMs : TopSpeedMs;
	const double SteerScale = 1.0 - 0.6 * FMath::Clamp(FMath::Abs(SpeedForward) / 20.0, 0.0, 1.0);
	const double SteerDeg = Steer * MaxSteerDeg * SteerScale;
	const double MassPerWheel = MassKg / WheelOffsetsCm.Num();
	const double RayLengthCm = (RestLengthM + WheelRadiusM) * 100.0;

	int32 Grounded = 0;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(RoverWheel), false, this);

	for (int32 I = 0; I < WheelOffsetsCm.Num(); ++I)
	{
		const FVector Mount = T.TransformPosition(WheelOffsetsCm[I]);
		FHitResult Hit;
		const bool bHit = GetWorld()->LineTraceSingleByChannel(Hit, Mount, Mount - BodyUp * RayLengthCm, ECC_Visibility, Query);
		const double DistM = bHit ? Hit.Distance / 100.0 : RestLengthM + WheelRadiusM;
		const double Compression = bHit ? FMath::Max(0.0, RestLengthM + WheelRadiusM - DistM) : 0.0;
		WheelCompressionM[I] = Compression;

		const FVector PointVel = Body->GetPhysicsLinearVelocityAtPoint(Mount) / 100.0; // m/s

		if (bHit && Compression > 0.0)
		{
			++Grounded;
			const double VUp = FVector::DotProduct(PointVel, BodyUp);
			const double Spring = FMath::Max(0.0, SpringNPerM * Compression - DamperNsPerM * VUp);
			const FVector ForcePoint = Mount - BodyUp * (DistM - WheelRadiusM) * 100.0;
			Body->AddForceAtLocation(BodyUp * Spring * 100.0, ForcePoint);

			// Roue avant braquée, arrière fixe ; repère de contact tangent au sol.
			const bool bFront = WheelOffsetsCm[I].X > 0.0;
			const FVector WheelForward = bFront ? BodyForward.RotateAngleAxis(SteerDeg, BodyUp) : BodyForward;
			const FVector N = Hit.ImpactNormal;
			const FVector F = FPanMoon::Tangent(WheelForward, N);
			const FVector S = FVector::CrossProduct(N, F);
			const double VF = FVector::DotProduct(PointVel, F);
			const double VS = FVector::DotProduct(PointVel, S);

			const double GripLimit = 1.6 * Spring + 150.0;
			double Drive = 0.0;
			if (bHandbrake)
			{
				Drive = -FMath::Sign(VF) * FMath::Min(FMath::Abs(VF) * MassPerWheel * 4.0, GripLimit);
			}
			else if (Throttle * VF < -0.5)
			{
				// Freinage quand on tire dans le sens opposé au mouvement.
				Drive = -FMath::Sign(VF) * FMath::Min(FMath::Abs(Throttle) * DriveForceN, GripLimit);
			}
			else if (FMath::Abs(SpeedForward) < Top || Throttle * SpeedForward < 0.0)
			{
				Drive = FMath::Clamp(Throttle * DriveForceN / WheelOffsetsCm.Num(), -GripLimit, GripLimit);
			}
			Drive -= VF * 25.0; // résistance au roulement
			const double Side = FMath::Clamp(-VS * LateralGrip * MassPerWheel, -GripLimit, GripLimit);
			Body->AddForceAtLocation((F * Drive + S * Side) * 100.0, ForcePoint);

			WheelSpinDeg[I] += FMath::RadiansToDegrees(VF / WheelRadiusM) * DeltaTime;
		}

		// Visuel de roue : position de la suspension, braquage, rotation.
		const double VisualDistCm = FMath::Clamp(DistM - WheelRadiusM, 0.05, RestLengthM) * 100.0;
		const FVector Local = WheelOffsetsCm[I] - FVector(0.0, 0.0, VisualDistCm);
		const double Yaw = WheelOffsetsCm[I].X > 0.0 ? SteerDeg : 0.0;
		WheelMeshes[I]->SetRelativeLocationAndRotation(Local, FRotator(0.0, Yaw, 90.0) + FRotator(0.0, 0.0, 0.0));
		WheelMeshes[I]->AddLocalRotation(FRotator(0.0, WheelSpinDeg[I], 0.0));
	}

	// Redressement doux : en l'air, ou très penché, on ramène la caisse vers la verticale locale.
	const double Tilt = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(BodyUp, Up), -1.0, 1.0)));
	if (Grounded == 0 || Tilt > 45.0)
	{
		const FVector Axis = FVector::CrossProduct(BodyUp, Up);
		const FVector AngVel = Body->GetPhysicsAngularVelocityInRadians();
		Body->AddTorqueInRadians(Axis * 6.0 - AngVel * 1.5, NAME_None, true);
	}
}
