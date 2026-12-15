// Pansélinos - Carte et globe (lot E0-19) : globe holographique du QG.
// NON COMPILÉ DANS LE CLOUD (voir tools/map/INTEGRATION.md).
#include "Map/PanHqGlobeActor.h"

#include "Map/PanMapComponent.h"
#include "Map/PanMapSubsystem.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

APanHqGlobeActor::APanHqGlobeActor()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = false;  // décor : chaque machine a le sien

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	Sphere = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Sphere"));
	Sphere->SetupAttachment(Root);
	Sphere->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Sphere->CastShadow = false;
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded()) Sphere->SetStaticMesh(SphereMesh.Object);
}

void APanHqGlobeActor::BeginPlay()
{
	Super::BeginPlay();
	// La sphère du moteur fait 1 m de diamètre (100 uu).
	Sphere->SetRelativeScale3D(FVector(DiameterM));
	Sphere->SetRelativeLocation(FVector(0.0, 0.0, DiameterM * 50.0 + 110.0));  // au-dessus d'une table de 1,1 m
	if (HologramMaterial)
	{
		Material = UMaterialInstanceDynamic::Create(HologramMaterial, this);
		Sphere->SetMaterial(0, Material);
	}
}

bool APanHqGlobeActor::IsInReach(const FVector& PlayerLocation) const
{
	return FVector::Dist(PlayerLocation, GetActorLocation()) <= CloseRadiusM * 100.0;
}

void APanHqGlobeActor::SetView(double CenterLatDeg, double CenterLonDeg, bool bInShow3D)
{
	bViewedLocally = true;
	ViewLatDeg = CenterLatDeg;
	ViewLonDeg = CenterLonDeg;
	bShow3D = bInShow3D;
}

void APanHqGlobeActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
	UPanMapComponent* Map = PC ? UPanMapComponent::EnsureOn(PC) : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;

	// Ouvrir : E à portée (Proposition ; E0-18 pourra passer par son interaction du QG).
	if (bPollKeys && Map && Pawn && !Map->IsGlobeOpen() && PC->WasInputKeyJustPressed(InteractKey)
		&& FVector::Dist(Pawn->GetActorLocation(), GetActorLocation()) <= InteractRadiusM * 100.0)
	{
		Map->OpenGlobe(this);
	}
	if (Map && !Map->IsGlobeOpen()) bViewedLocally = false;

	// Orientation : au repos, rotation lente ; consulté, le centre de la vue face au joueur.
	if (bViewedLocally)
	{
		FRotator Face = FRotator::ZeroRotator;
		if (Pawn)
		{
			const FVector ToPlayer = (Pawn->GetActorLocation() - Sphere->GetComponentLocation()).GetSafeNormal2D();
			Face.Yaw = ToPlayer.Rotation().Yaw;
		}
		// La sphère du moteur a ses UV en longitude autour de Z : on tourne la longitude visée vers le joueur,
		// puis on penche de la latitude (Proposition, à recaler sur le matériau d'E0-21).
		Sphere->SetRelativeRotation(FRotator(-ViewLatDeg, Face.Yaw - ViewLonDeg, 0.0));
		Sphere->SetVisibility(bShow3D);
	}
	else
	{
		SpinDeg = FMath::Fmod(SpinDeg + IdleSpinDegPerS * DeltaSeconds, 360.0);
		Sphere->SetRelativeRotation(FRotator(0.0, SpinDeg, 0.0));
		Sphere->SetVisibility(true);
	}

	if (Material)
	{
		if (UPanMapSubsystem* Sub = UPanMapSubsystem::Get(GetWorld()))
		{
			if (UTexture2D* Tex = Sub->GetGlobeTexture()) Material->SetTextureParameterValue(TEXT("Coverage"), Tex);
		}
		Material->SetScalarParameterValue(TEXT("Opacity"), bShow3D ? 1.f : 0.f);
	}
}
