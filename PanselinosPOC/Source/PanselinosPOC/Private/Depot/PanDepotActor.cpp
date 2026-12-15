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
#include "ProceduralMeshComponent.h"
#include "UObject/ConstructorHelpers.h"

using namespace Pan::Contracts;

APanDepotActor::APanDepotActor()
{
	PrimaryActorTick.bCanEverTick = true;

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
	SetRootComponent(Root);

	static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeMesh(TEXT("/Engine/BasicShapes/Cube.Cube"));
	// Créé par tools/cleaningtools/cleaningtools_integrate.py ; absent avant l'intégration.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> BeamMaterial(TEXT("/Game/CleaningTools/M_PanDepotBeam.M_PanDepotBeam"));

	// Socle : 3 × 3 × 1,2 m (Proposition), formes de base de 1 m.
	Base = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Socle"));
	Base->SetupAttachment(Root);
	if (CubeMesh.Succeeded()) Base->SetStaticMesh(CubeMesh.Object);
	Base->SetRelativeScale3D(FVector(3.0, 3.0, 1.2));
	Base->SetRelativeLocation(FVector(0.0, 0.0, 60.0));

	// Faisceau : tube ouvert de 1 m (rayon 50 cm, haut de 100 cm, pied à l'origine) étiré à
	// kPylonHeightM, sans collision ni ombre. Maillage construit par BuildBeam.
	Beam = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Faisceau"));
	Beam->SetupAttachment(Root);
	Beam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Beam->SetCastShadow(false);
	Beam->bUseAsyncCooking = false;
	const double HeightCm = Pan::Depot::kPylonHeightM * 100.0;
	Beam->SetRelativeScale3D(FVector(0.5, 0.5, Pan::Depot::kPylonHeightM));
	Beam->SetRelativeLocation(FVector::ZeroVector);
	if (BeamMaterial.Succeeded()) Beam->SetMaterial(0, BeamMaterial.Object);

	TopLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("Feu"));
	TopLight->SetupAttachment(Root);
	TopLight->SetRelativeLocation(FVector(0.0, 0.0, HeightCm));
	TopLight->SetIntensity(20000.0f);
	TopLight->SetAttenuationRadius(5000.0f);
	TopLight->SetLightColor(FLinearColor(1.0f, 0.75f, 0.3f));
}

void APanDepotActor::BuildBeam()
{
	const Pan::Depot::BeamTube Tube = Pan::Depot::MakeBeamTube(12);
	TArray<FVector> Vertices;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0;
	TArray<int32> Triangles;
	for (size_t I = 0; I < Tube.Positions.size(); ++I)
	{
		// Unités du tube (rayon 0,5, hauteur 1) -> cm : diamètre 100, hauteur 100.
		Vertices.Add(FVector(Tube.Positions[I].X * 100.0, Tube.Positions[I].Y * 100.0, Tube.Positions[I].Z * 100.0));
		Normals.Add(FVector(Tube.Normals[I].X, Tube.Normals[I].Y, Tube.Normals[I].Z));
		UV0.Add(FVector2D(Tube.U[I], Tube.V[I]));
	}
	for (int32 Index : Tube.Triangles) Triangles.Add(Index);
	Beam->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UV0, TArray<FLinearColor>(), TArray<FProcMeshTangent>(), false);
}

bool APanDepotActor::SnapToGround()
{
	if (!Georeference || !GetWorld()) return false;
	const FVector Here = GetActorLocation();
	const FVector Up = FPanMoon::UpAt(Georeference, Here);
	// Sol statique seulement (tuiles Cesium, patch de sol) : ni les joueurs ni les objets posés.
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PanDepotGround), true, this);
	const FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	if (!GetWorld()->LineTraceSingleByObjectType(Hit, Here + Up * 20000.0, Here - Up * 20000.0, Objects, Query)) return false;
	if (FVector::Dist(Hit.ImpactPoint, Here) > 5.0)
	{
		SetActorLocation(Hit.ImpactPoint);
		SetActorRotation(FRotationMatrix::MakeFromZX(Up, GetActorForwardVector()).Rotator());
		Pan::Contracts::Vec3d P;
		if (Core && ToMoonFixed(Hit.ImpactPoint, P)) Core->SetPosition(P);
	}
	return true;
}

bool APanDepotActor::ToMoonFixed(const FVector& Unreal, Vec3d& Out) const
{
	if (!Georeference) return false;
	const FVector P = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Unreal);
	Out = Vec3d{ P.X, P.Y, P.Z };
	return true;
}

void APanDepotActor::OnConstruction(const FTransform& Transform)
{
	Super::OnConstruction(Transform);
	BuildBeam();
}

void APanDepotActor::BeginPlay()
{
	Super::BeginPlay();
	BuildBeam();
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
	Cfg.bSellOnUnload = bSellOnUnload || FParse::Param(FCommandLine::Get(), TEXT("PanDepotVente"));
	Core = MakeUnique<Pan::Depot::Depot>(Cfg);
	SnapToGround();
}

bool APanDepotActor::IsInReach(const FVector& PlayerLocation) const
{
	Vec3d P;
	// Tuyau de vidage (Matrice, 15 décembre 2026) : portée × DepotReach, là où l'économie est connue.
	return Core && ToMoonFixed(PlayerLocation, P) && Core->IsInReach(P, Economy ? Economy->GetPlayerModifiers().DepotReach : kPermilOne);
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
	// Le sol se charge (Cesium) et le patch se reconstruit autour du joueur : on retrace toutes les 2 s.
	SnapTimerS -= DeltaSeconds;
	if (SnapTimerS <= 0.0)
	{
		SnapTimerS = 2.0;
		SnapToGround();
	}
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

void APanDepotActor::HideBaseForHub()
{
	if (Base)
	{
		Base->SetVisibility(false);
		Base->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	}
}
