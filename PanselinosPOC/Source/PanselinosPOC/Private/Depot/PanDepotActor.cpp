// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Colle Unreal de l'acteur dépôt (voir PanDepotActor.h).
#include "Depot/PanDepotActor.h"

#include "CesiumGeoreference.h"
#include "CleaningTools/PanCleaningToolComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Depot/PanPylon.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInterface.h"
#include "PanMoon.h"
#include "UObject/ConstructorHelpers.h"

using namespace Pan::Contracts;

APanDepotActor::APanDepotActor()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	static ConstructorHelpers::FObjectFinder<UStaticMesh> CylinderMesh(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	// Créé par tools/cleaningtools/cleaningtools_integrate.py ; absent avant l'intégration.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BeamMaterial(TEXT("/Game/CleaningTools/M_PanDepotBeam.M_PanDepotBeam"));

	// Socle : 3 × 3 × 1,2 m (Proposition), formes de base de 1 m.
	Base = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Socle"));
	Base->SetupAttachment(Root);
	if (CubeMesh.Succeeded()) Base->SetStaticMesh(CubeMesh.Object);
	Base->SetRelativeScale3D(FVector(3.0, 3.0, 1.2));
	Base->SetRelativeLocation(FVector(0.0, 0.0, 60.0));

	// Faisceau : cylindre de 1 m étiré à kPylonHeightM, sans collision ni ombre.
	Beam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Faisceau"));
	Beam->SetupAttachment(Root);
	if (CylinderMesh.Succeeded()) Beam->SetStaticMesh(CylinderMesh.Object);
	if (BeamMaterial.Succeeded()) Beam->SetMaterial(0, BeamMaterial.Object);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
	const double HeightCm = Pan::Depot::kPylonHeightM * 100.0;
	Beam->SetRelativeScale3D(FVector(0.5, 0.5, Pan::Depot::kPylonHeightM));
	Beam->SetRelativeLocation(FVector(0.0, 0.0, 0.5 * HeightCm));

	TopLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("Feu"));
	TopLight->SetupAttachment(Root);
	TopLight->SetRelativeLocation(FVector(0.0, 0.0, HeightCm));
	TopLight->SetIntensity(20000.0f);
	TopLight->SetAttenuationRadius(5000.0f);
	TopLight->SetLightColor(FLinearColor(1.0f, 0.75f, 0.3f));
}

bool APanDepotActor::ToMoonFixed(const FVector& Unreal, Vec3d& Out) const
{
	if (!Georeference) return false;
	const FVector P = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Unreal);
	Out = Vec3d{ P.X, P.Y, P.Z };
	return true;
}

void APanDepotActor::BeginPlay()
{
	Super::BeginPlay();
	Georeference = FPanMoon::Find(GetWorld());
	if (Georeference)
	{
		// Le pylône suit la verticale locale de la Lune.
		const FVector Up = FPanMoon::UpAt(Georeference, GetActorLocation());
		SetActorRotation(FRotationMatrix::MakeFromZX(Up, GetActorForwardVector()).Rotator());
	}

	Pan::Depot::DepotConfig Cfg;
	const FTCHARToUTF8 Key(*DepotKey);
	Cfg.Depot = KeyToId(Key.Get());
	ToMoonFixed(GetActorLocation(), Cfg.Position);
	Cfg.InteractRadiusM = InteractRadiusM;
	Cfg.PricePerKg = UPanCleaningToolComponent::LoadToolBalance().RawDustPricePerKg;
	Core = MakeUnique<Pan::Depot::Depot>(Cfg);
}

bool APanDepotActor::IsInReach(const FVector& PlayerLocation) const
{
	Vec3d P;
	return Core && ToMoonFixed(PlayerLocation, P) && Core->IsInReach(P);
}

Pan::Depot::UnloadResult APanDepotActor::HostUnload(const CommandId& Id, int64 NowMs, const FVector& PlayerLocation,
	Pan::CleaningTools::Reserve& PlayerReserve, IGameEventSink* Events)
{
	Pan::Depot::UnloadResult R;
	Vec3d P;
	if (!Core || !Economy || !ToMoonFixed(PlayerLocation, P))
	{
		R.Status = Pan::Depot::UnloadStatus::Malformed;
		return R;
	}
	const Pan::Depot::UnloadRequest Request{ Id, Core->Config().Depot, NowMs };
	return Core->Unload(Request, P, PlayerReserve, *Economy, Events);
}

void APanDepotActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UpdateBeamWidth();
}

void APanDepotActor::UpdateBeamWidth()
{
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	if (!PC || !PC->PlayerCameraManager) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	// Intégration POC : distance au point le plus proche de l'axe du faisceau (et non à son milieu, à
	// des centaines de mètres de haut) : au pied du pylône, le faisceau restait large de plusieurs mètres
	// et la caméra se retrouvait dedans.
	const FVector Bottom = GetActorLocation();
	const FVector Top = Bottom + GetActorUpVector() * (Pan::Depot::kPylonHeightM * 100.0);
	const double DistanceM = FVector::Dist(Cam, FMath::ClosestPointOnSegment(Cam, Bottom, Top)) / 100.0;
	double ScreenWidth = 2560.0;
	if (GEngine && GEngine->GameViewport)
	{
		FVector2D Size;
		GEngine->GameViewport->GetViewportSize(Size);
		if (Size.X > 0.0) ScreenWidth = Size.X;
	}
	const double WidthM = FMath::Max(0.5, Pan::Depot::BeamWidthForPixelsM(DistanceM, PC->PlayerCameraManager->GetFOVAngle(), ScreenWidth));
	Beam->SetRelativeScale3D(FVector(WidthM, WidthM, Pan::Depot::kPylonHeightM));
}
