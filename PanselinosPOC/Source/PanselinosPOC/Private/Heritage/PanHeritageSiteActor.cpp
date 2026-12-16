// Pansélinos - lot E0-8 : colle Unreal de la Base Tranquillité (voir l'en-tête).
#include "Heritage/PanHeritageSiteActor.h"

#include "CesiumGeoreference.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"

#include "GroundPatch/PanGroundPatch.h"
#include "Heritage/PanHeritageGround.h"
#include "PanMoon.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanHeritage, Log, All);

namespace
{
	const TCHAR* const kCubePath = TEXT("/Engine/BasicShapes/Cube.Cube");
	const TCHAR* const kCylinderPath = TEXT("/Engine/BasicShapes/Cylinder.Cylinder");
	const TCHAR* const kSpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	constexpr double kPlaceAboveM = 5000.0; // départ du tracé vers le sol, au-dessus du relief
}

APanHeritageSiteActor::APanHeritageSiteActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.2f; // proximité : 5 fois par seconde suffit
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
}

void APanHeritageSiteActor::BeginPlay()
{
	Super::BeginPlay();

	Catalog = std::make_unique<Pan::Heritage::HeritageCatalog>(Pan::Heritage::HeritageCatalog::LoadBuiltIn());
	if (!Catalog->IsValid())
	{
		UE_LOG(LogPanHeritage, Error, TEXT("Catalogue patrimonial invalide : %s"), UTF8_TO_TCHAR(Catalog->GetError().c_str()));
		return;
	}
	Proximity = std::make_unique<Pan::Heritage::SiteProximityTracker>(*Catalog, EventSink);

	Georeference = FPanMoon::Find(GetWorld());
	if (!Georeference)
	{
		UE_LOG(LogPanHeritage, Error, TEXT("Pas de georeference Cesium : site patrimonial non posé."));
		return;
	}

	// Intégration POC : au BeginPlay, les tuiles fines ne sont pas encore chargées sous le site. La pose
	// attend le sol (Tick, PlaceObjectsWhenGroundReady), 20 s au plus.
	UE_LOG(LogPanHeritage, Log, TEXT("Base Tranquillité : %d objets, %d zones, empreinte %016llx."),
		int32(Catalog->Objects().size()), int32(Catalog->Zones().size()), (unsigned long long)Catalog->ContentHash());
}

void APanHeritageSiteActor::SetEventSink(Pan::Contracts::IGameEventSink* InSink)
{
	EventSink = InSink;
	if (Catalog && Catalog->IsValid())
	{
		Proximity = std::make_unique<Pan::Heritage::SiteProximityTracker>(*Catalog, EventSink);
	}
}

void APanHeritageSiteActor::BindHostServices(Pan::Contracts::IEconomyAuthority& Economy, std::function<Pan::Contracts::CommandId()> NextHostTxId)
{
	if (!Catalog || !Catalog->IsValid()) return;
	ScanAuthority = std::make_unique<Pan::Heritage::HeritageScanAuthority>(*Catalog, Economy, EventSink, MoveTemp(NextHostTxId));
}

Pan::Heritage::ScanOutcome APanHeritageSiteActor::HostRequestScan(const Pan::Heritage::ScanRequest& Request)
{
	if (!ScanAuthority)
	{
		Pan::Heritage::ScanOutcome Out;
		Out.Refusal = Pan::Heritage::ScanRefusal::Economy;
		Out.Tx.Status = Pan::Contracts::TxStatus::NotAuthority;
		return Out;
	}
	return ScanAuthority->RequestScan(Request);
}

Pan::Contracts::Vec3d APanHeritageSiteActor::ToMoonFixed(const FVector& Location) const
{
	if (!Georeference) return Pan::Contracts::Vec3d{};
	const FVector P = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Location);
	return Pan::Contracts::Vec3d{ P.X, P.Y, P.Z };
}

FVector APanHeritageSiteActor::FromMoonFixed(const Pan::Contracts::Vec3d& Where) const
{
	if (!Georeference) return FVector::ZeroVector;
	return Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector(Where.X, Where.Y, Where.Z));
}

bool APanHeritageSiteActor::PlaceOnGround(double LatDeg, double LonDeg, FVector& OutLocation, FVector& OutEast, FVector& OutNorth, FVector& OutUp) const
{
	// Axes locaux par différences finies sur la georeference : aucune hypothèse
	// sur la latéralité du repère Unreal.
	const double Step = 1e-4; // ~3 m
	const FVector P0 = FPanMoon::LlhToUnreal(Georeference, LatDeg, LonDeg, 0.0);
	OutUp = FPanMoon::UpAt(Georeference, P0);
	OutEast = FPanMoon::Tangent(FPanMoon::LlhToUnreal(Georeference, LatDeg, LonDeg + Step, 0.0) - P0, OutUp);
	OutNorth = FPanMoon::Tangent(FPanMoon::LlhToUnreal(Georeference, LatDeg + Step, LonDeg, 0.0) - P0, OutUp);
	OutLocation = P0;
	FVector Hit, Normal;
	const FVector Above = FPanMoon::LlhToUnreal(Georeference, LatDeg, LonDeg, kPlaceAboveM);
	if (FPanMoon::TraceGround(GetWorld(), Georeference, Above, Hit, Normal, this))
	{
		OutLocation = Hit;
		return true;
	}
	return false;
}

UStaticMeshComponent* APanHeritageSiteActor::AddMesh(UStaticMesh* Mesh, const FTransform& Transform)
{
	if (!Mesh) return nullptr;
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this);
	C->SetMobility(EComponentMobility::Movable);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(RootComponent);
	C->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	C->SetCollisionResponseToAllChannels(ECR_Block);
	C->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore); // ne gêne pas les tracés de sol
	C->RegisterComponent();
	C->SetWorldTransform(Transform);
	SpawnedMeshes.Add(C);
	return C;
}

void APanHeritageSiteActor::SpawnObjectPlaceholders(const Pan::Heritage::ObjectInfo& Object, const FVector& Base,
	const FVector& East, const FVector& North, const FVector& Up)
{
	UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, kCubePath);
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, kCylinderPath);
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, kSpherePath);
	for (const Pan::Heritage::Primitive& Prim : Object.Placeholder)
	{
		UStaticMesh* Mesh = Prim.Shape == Pan::Heritage::PlaceholderShape::Cylinder ? Cylinder
			: Prim.Shape == Pan::Heritage::PlaceholderShape::Sphere ? Sphere : Cube;
		const double Yaw = FMath::DegreesToRadians(Prim.YawDeg);
		const FVector Heading = (East * FMath::Cos(Yaw) + North * FMath::Sin(Yaw)).GetSafeNormal();
		const FVector Center = Base + (East * Prim.OffsetM[0] + North * Prim.OffsetM[1] + Up * Prim.OffsetM[2]) * 100.0;
		// Formes de base du moteur : 1 m de côté ou de diamètre, donc échelle = taille en m.
		// Couché : l'axe Z de la forme (sa hauteur) est posé à l'horizontale, vers Heading.
		const FRotator Rot = Prim.bLying ? FRotationMatrix::MakeFromZX(Heading, Up).Rotator()
			: FRotationMatrix::MakeFromXZ(Heading, Up).Rotator();
		AddMesh(Mesh, FTransform(Rot, Center, FVector(Prim.SizeM[0], Prim.SizeM[1], Prim.SizeM[2])));
	}
}

void APanHeritageSiteActor::SpawnPerimeter()
{
	UStaticMesh* Cylinder = LoadObject<UStaticMesh>(nullptr, kCylinderPath);
	for (const Pan::Contracts::ForbiddenZone& Zone : Catalog->Zones())
	{
		if (Zone.Shape != Pan::Contracts::ZoneShape::Circle) continue;
		Pan::Contracts::Vec3d East, North, Up;
		Pan::Contracts::LocalFrameAt(Zone.Center, East, North, Up);
		const double Circumference = 2.0 * PI * Zone.RadiusM;
		const int32 Count = FMath::Max(8, FMath::CeilToInt(Circumference / FMath::Max(2.0, double(BeaconSpacingM))));
		for (int32 K = 0; K < Count; ++K)
		{
			const double A = 2.0 * PI * double(K) / double(Count);
			const double E = Zone.RadiusM * FMath::Cos(A), N = Zone.RadiusM * FMath::Sin(A);
			const Pan::Contracts::Vec3d P{ Zone.Center.X + East.X * E + North.X * N,
				Zone.Center.Y + East.Y * E + North.Y * N, Zone.Center.Z + East.Z * E + North.Z * N };
			double Lat = 0.0, Lon = 0.0, H = 0.0;
			Pan::Contracts::ToLatLonHeight(P, Lat, Lon, H);
			FVector Base, LE, LN, LU;
			PlaceOnGround(Lat, Lon, Base, LE, LN, LU);
			const FVector Center = Base + LU * (BeaconHeightM * 0.5 * 100.0);
			AddMesh(Cylinder, FTransform(FRotationMatrix::MakeFromZX(LU, LE).Rotator(), Center, FVector(0.05, 0.05, BeaconHeightM)));
		}
	}
}

FName APanHeritageSiteActor::FindScanTarget(const FVector& ViewLocation, const FVector& ViewDirection, float MaxAngleDeg) const
{
	if (!Catalog || !Catalog->IsValid() || !Georeference) return NAME_None;
	const FVector Dir = ViewDirection.GetSafeNormal();
	const double CosMax = FMath::Cos(FMath::DegreesToRadians(double(MaxAngleDeg)));
	const Pan::Contracts::Vec3d Viewer = ToMoonFixed(ViewLocation);
	FName Best = NAME_None;
	double BestCos = CosMax;
	for (const Pan::Heritage::ObjectInfo& Object : Catalog->Objects())
	{
		if (!Object.bScannable) continue;
		const Pan::Heritage::SiteInfo* Site = Catalog->FindSite(Object.Base.Site);
		if (!Site) continue;
		// Distance horizontale (comme le contrôle de l'hôte, WithinHorizontal) : les objets du catalogue sont à
		// la hauteur LOLA, le joueur sur le sol Cesium (~2,5 km plus haut à Apollo 11) ; la distance 3D
		// écartait donc tous les objets et le scan ne trouvait jamais rien.
		const double Lv = FMath::Sqrt(Viewer.X * Viewer.X + Viewer.Y * Viewer.Y + Viewer.Z * Viewer.Z);
		const double Lo = FMath::Sqrt(Object.Base.Where.X * Object.Base.Where.X + Object.Base.Where.Y * Object.Base.Where.Y + Object.Base.Where.Z * Object.Base.Where.Z);
		if (Lv <= 0.0 || Lo <= 0.0) continue;
		const double CosArc = FMath::Clamp((Viewer.X * Object.Base.Where.X + Viewer.Y * Object.Base.Where.Y + Viewer.Z * Object.Base.Where.Z) / (Lv * Lo), -1.0, 1.0);
		if (FMath::Acos(CosArc) * Pan::Contracts::kMoonRadiusM > Site->ScanRangeM + 50.0) continue;
		const FName Key(UTF8_TO_TCHAR(Object.Base.Key.c_str()));
		const FVector* Where = PlacedLocations.Find(Key);
		if (!Where) continue;
		const double C = FVector::DotProduct((*Where - ViewLocation).GetSafeNormal(), Dir);
		if (C > BestCos)
		{
			BestCos = C;
			Best = Key;
		}
	}
	return Best;
}

bool APanHeritageSiteActor::GetObjectLocation(FName ObjectKey, FVector& OutLocation) const
{
	if (const FVector* Where = PlacedLocations.Find(ObjectKey))
	{
		OutLocation = *Where;
		return true;
	}
	return false;
}

bool APanHeritageSiteActor::IsForbiddenAt(const FVector& Location) const
{
	return Catalog && Catalog->IsValid() && Georeference && Catalog->IsForbidden(ToMoonFixed(Location));
}

void APanHeritageSiteActor::ApplyToGroundParams(PanGround::PanGroundParams& InOut)
{
	const Pan::Heritage::HeritageCatalog Built = Pan::Heritage::HeritageCatalog::LoadBuiltIn();
	if (Built.IsValid())
	{
		Pan::Heritage::ApplyHeritageDensity(Built, InOut);
	}
}

void APanHeritageSiteActor::PlaceObjectsWhenGroundReady(float DeltaSeconds)
{
	if (bObjectsPlaced || !Catalog || !Catalog->IsValid() || !Georeference || Catalog->Objects().empty())
	{
		return;
	}
	PlaceWaitS += DeltaSeconds;
	const Pan::Heritage::ObjectInfo& First = Catalog->Objects().front();
	FVector B, E, N, U;
	if (!PlaceOnGround(First.LatDeg, First.LonDeg, B, E, N, U) && PlaceWaitS < 20.0f)
	{
		return;
	}
	bObjectsPlaced = true;
	for (const Pan::Heritage::ObjectInfo& Object : Catalog->Objects())
	{
		FVector Base, East, North, Up;
		if (!PlaceOnGround(Object.LatDeg, Object.LonDeg, Base, East, North, Up))
		{
			UE_LOG(LogPanHeritage, Warning, TEXT("Sol introuvable sous %s : objet posé sur la sphère de référence."),
				UTF8_TO_TCHAR(Object.Base.Key.c_str()));
		}
		PlacedLocations.Add(FName(UTF8_TO_TCHAR(Object.Base.Key.c_str())), Base);
		if (bSpawnPlaceholders)
		{
			SpawnObjectPlaceholders(Object, Base, East, North, Up);
		}
	}
	if (bSpawnPerimeterBeacons)
	{
		SpawnPerimeter();
	}
}

void APanHeritageSiteActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	PlaceObjectsWhenGroundReady(DeltaSeconds);
	ElapsedMs += double(DeltaSeconds) * 1000.0;
	if (!Proximity || !Georeference) return;
	const APlayerController* PC = GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn) return;
	// Horloge locale : l'événement est local (ressenti immédiat), E0-12 peut fournir l'horloge de l'hôte.
	Proximity->Update(Pan::Contracts::PlayerId(LocalPlayerId), ToMoonFixed(Pawn->GetActorLocation()), Pan::Contracts::GameTimeMs(ElapsedMs));
}
