// Pansélinos - Ciel lunaire (lot C)
#include "Sky/PanSky.h"

#include "CesiumGeoreference.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "ProceduralMeshComponent.h"

#include "PanMoon.h"
#include "PanSkyMath.h"
#include "PanStarCatalog.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanSky, Log, All);

namespace PanSkyActorLocal
{
	// Sphère de base du moteur : rayon 50 cm à l'échelle 1.
	static const TCHAR* const SphereMeshPath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
	static constexpr double SphereMeshRadiusCm = 50.0;
	static const TCHAR* const StarMaterialPath = TEXT("/Game/Sky/M_PanStars.M_PanStars");
	static const TCHAR* const EarthMaterialPath = TEXT("/Game/Sky/M_PanEarth.M_PanEarth");
	static const TCHAR* const SunMaterialPath = TEXT("/Game/Sky/M_PanSun.M_PanSun");

	static PanSky::FVec3 ToSky(const FVector& V) { return PanSky::FVec3(V.X, V.Y, V.Z); }
	static FVector FromSky(const PanSky::FVec3& V) { return FVector(V.X, V.Y, V.Z); }

	/** Réglages communs : le ciel ne projette rien, ne reçoit rien, n'éclaire rien. */
	static void MakeSkyPrimitive(UPrimitiveComponent* C)
	{
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(false);
		C->SetReceivesDecals(false);
		C->bAffectDynamicIndirectLighting = false;
		C->bAffectDistanceFieldLighting = false;
		C->bVisibleInReflectionCaptures = false;
		C->bVisibleInRealTimeSkyCaptures = false;
		C->bVisibleInRayTracing = false;
		C->bNeverDistanceCull = true;
		C->bUseAsOccluder = false;
		C->SetCanEverAffectNavigation(false);
	}
}

APanSky::APanSky()
{
	PrimaryActorTick.bCanEverTick = true;
	// Après la mise à jour de la caméra : le ciel suit la vue de la trame en cours.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
	SetActorEnableCollision(false);

	// Alunissage d'Apollo 11 (20 juillet 1969, 20:17:40 UTC).
	StartDateUtc = FDateTime(1969, 7, 20, 20, 17, 40);

	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;
	Root->SetMobility(EComponentMobility::Movable);

	StarMesh = CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Stars"));
	StarMesh->SetupAttachment(Root);
	PanSkyActorLocal::MakeSkyPrimitive(StarMesh);

	EarthMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Earth"));
	EarthMesh->SetupAttachment(Root);
	PanSkyActorLocal::MakeSkyPrimitive(EarthMesh);

	SunMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Sun"));
	SunMesh->SetupAttachment(Root);
	PanSkyActorLocal::MakeSkyPrimitive(SunMesh);
}

void APanSky::BeginPlay()
{
	Super::BeginPlay();
	if (!Georeference)
	{
		Georeference = FPanMoon::Find(GetWorld());
	}
}

void APanSky::Init(ACesiumGeoreference* InGeoreference, FVector SunDirection)
{
	Georeference = InGeoreference;
	SetSunDirection(SunDirection);
	bSetupDone = false; // repère recalculé au prochain Tick
}

void APanSky::SetSunDirection(FVector SunDirection)
{
	if (!SunDirection.IsNearlyZero())
	{
		SunDirectionUnreal = SunDirection.GetSafeNormal();
	}
}

FVector APanSky::MoonFixedToUnreal(const FVector& Direction) const
{
	return Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(Direction).GetSafeNormal();
}

UMaterialInstanceDynamic* APanSky::MakeMaterial(const TCHAR* Path, UMeshComponent* Mesh)
{
	UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, Path);
	if (!Base)
	{
		UE_LOG(LogPanSky, Warning, TEXT("Matériau introuvable : %s (lancer tools/sky_integrate.py). Élément du ciel masqué."), Path);
		Mesh->SetVisibility(false);
		return nullptr;
	}
	UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, this);
	Mesh->SetMaterial(0, Mid);
	return Mid;
}

void APanSky::Setup()
{
	using namespace PanSkyActorLocal;

	// Le passage repère lunaire (droitier) -> Unreal (gaucher) est un miroir : on le détecte
	// plutôt que de le supposer, pour construire des rotations propres.
	const FVector Ux = MoonFixedToUnreal(FVector(1, 0, 0));
	const FVector Uy = MoonFixedToUnreal(FVector(0, 1, 0));
	const FVector Uz = MoonFixedToUnreal(FVector(0, 0, 1));
	bMeToUnrealIsMirror = FVector::DotProduct(Ux, FVector::CrossProduct(Uy, Uz)) < 0.0;

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, SphereMeshPath);
	EarthMesh->SetStaticMesh(Sphere);
	SunMesh->SetStaticMesh(Sphere);

	StarMaterial = MakeMaterial(StarMaterialPath, StarMesh);
	EarthMaterial = MakeMaterial(EarthMaterialPath, EarthMesh);
	SunMaterial = MakeMaterial(SunMaterialPath, SunMesh);
	if (EarthMaterial)
	{
		EarthMaterial->SetScalarParameterValue(TEXT("LocalYSign"), bMeToUnrealIsMirror ? -1.f : 1.f);
	}

	const FDateTime& D = StartDateUtc;
	StartJulianDay = PanSky::JulianDay(D.GetYear(), D.GetMonth(), D.GetDay(), D.GetHour(), D.GetMinute(),
		D.GetSecond() + D.GetMillisecond() / 1000.0);
	BuiltPixelAngle = 0.0; // force la construction des étoiles

	int32_t Count = 0;
	PanSky::GetStarCatalog(Count);
	UE_LOG(LogPanSky, Log, TEXT("Ciel prêt : %d étoiles (%s)%s, repère lunaire %s."), Count,
		ANSI_TO_TCHAR(PanSky::GetStarCatalogSource()),
		PanSky::IsStarCatalogPlaceholder() ? TEXT(" [PROVISOIRE]") : TEXT(""),
		bMeToUnrealIsMirror ? TEXT("en miroir") : TEXT("direct"));
	bSetupDone = true;
}

void APanSky::BuildStars(double PixelAngleRad)
{
	// Un carré par étoile, perpendiculaire à sa direction, à SkyDistance du centre. Le repère local
	// est l'équatorial J2000 (Y inversé si le passage vers Unreal est un miroir) : la rotation du
	// composant suffit ensuite à orienter tout le ciel.
	int32_t Count = 0;
	const PanSky::FStarRecord* Stars = PanSky::GetStarCatalog(Count);
	const double Distance = SkyDistanceKm * 1.0e5;
	const double Half = Distance * FMath::Tan(PixelAngleRad * StarQuadHalfPixels);
	const double YSign = bMeToUnrealIsMirror ? -1.0 : 1.0;

	TArray<FVector> Vertices;
	TArray<int32> Triangles;
	TArray<FVector> Normals;
	TArray<FVector2D> UV0, UV1, Unused;
	TArray<FLinearColor> Colors;
	TArray<FProcMeshTangent> Tangents;
	Vertices.Reserve(Count * 4);
	Triangles.Reserve(Count * 6);
	Normals.Reserve(Count * 4);
	UV0.Reserve(Count * 4);
	UV1.Reserve(Count * 4);
	Colors.Reserve(Count * 4);

	for (int32 I = 0; I < Count; ++I)
	{
		const PanSky::FStarRecord& S = Stars[I];
		const FVector Dir = FVector(S.X, YSign * S.Y, S.Z).GetSafeNormal();
		const FVector Helper = FMath::Abs(Dir.Z) < 0.9 ? FVector(0, 0, 1) : FVector(1, 0, 0);
		const FVector T1 = FVector::CrossProduct(Helper, Dir).GetSafeNormal();
		const FVector T2 = FVector::CrossProduct(Dir, T1);
		const FVector Center = Dir * Distance;
		const int32 Base = Vertices.Num();
		const FVector2D Corners[4] = { FVector2D(0, 0), FVector2D(1, 0), FVector2D(1, 1), FVector2D(0, 1) };
		const FLinearColor Color(S.R / 255.f, S.G / 255.f, S.B / 255.f, 1.f);
		for (const FVector2D& C : Corners)
		{
			Vertices.Add(Center + T1 * ((C.X * 2.0 - 1.0) * Half) + T2 * ((C.Y * 2.0 - 1.0) * Half));
			Normals.Add(-Dir);
			UV0.Add(C);
			UV1.Add(FVector2D(S.Vmag, 0.0));
			Colors.Add(Color);
		}
		Triangles.Append({ Base, Base + 1, Base + 2, Base, Base + 2, Base + 3 });
	}
	StarMesh->ClearAllMeshSections();
	StarMesh->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, UV0, UV1, Unused, Unused, Colors, Tangents, false);
	if (StarMaterial)
	{
		StarMesh->SetMaterial(0, StarMaterial);
	}
	BuiltPixelAngle = PixelAngleRad;
}

bool APanSky::GetView(FVector& OutLocation, FRotator& OutRotation, float& OutHorizontalFovDeg, FVector2D& OutViewSize) const
{
	const APlayerCameraManager* Camera = UGameplayStatics::GetPlayerCameraManager(this, 0);
	if (!Camera)
	{
		return false;
	}
	OutLocation = Camera->GetCameraLocation();
	OutRotation = Camera->GetCameraRotation();
	OutHorizontalFovDeg = Camera->GetFOVAngle();
	OutViewSize = FVector2D(1920, 1080);
	if (GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->GetViewportSize(OutViewSize);
	}
	return OutViewSize.X > 0 && OutViewSize.Y > 0;
}

void APanSky::Tick(float DeltaSeconds)
{
	using namespace PanSkyActorLocal;
	Super::Tick(DeltaSeconds);

	if (!Georeference)
	{
		Georeference = FPanMoon::Find(GetWorld());
		if (!Georeference)
		{
			return;
		}
	}
	if (!bSetupDone)
	{
		Setup();
	}

	FVector CamLoc;
	FRotator CamRot;
	float HFovDeg = 90.f;
	FVector2D ViewSize;
	if (!GetView(CamLoc, CamRot, HFovDeg, ViewSize))
	{
		return;
	}
	SetActorLocation(CamLoc);

	// --- Temps du ciel ---
	SkySeconds += static_cast<double>(DeltaSeconds) * TimeCompression;
	const double JD = StartJulianDay + SkySeconds / 86400.0;
	const double Gmst = PanSky::GmstDeg(JD);
	const double SolarLon = PanSky::SolarLongitudeDeg(JD);

	// --- Repères ---
	const FVector CamME = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(CamLoc);
	const PanSky::FVec3 CamSky = ToSky(CamME);
	const PanSky::FVec3 SunME = PanSky::Normalize(ToSky(Georeference->TransformUnrealDirectionToEarthCenteredEarthFixed(SunDirectionUnreal)));
	const PanSky::FMat3 EqToME = PanSky::EquatorialToMoonFixed(SunME, SolarLon);
	const double YSign = bMeToUnrealIsMirror ? -1.0 : 1.0;
	const FVector Up = FPanMoon::UpAt(Georeference, CamLoc);
	const double Distance = SkyDistanceKm * 1.0e5;
	const double OccluderRadius = PanSky::kMoonRadiusM + PanSky::kLowestTerrainM;

	// --- Étoiles : rotation du repère équatorial ---
	{
		const FVector Ax = MoonFixedToUnreal(FromSky(EqToME.Apply(PanSky::FVec3(1, 0, 0))));
		const FVector Ay = MoonFixedToUnreal(FromSky(EqToME.Apply(PanSky::FVec3(0, 1, 0)))) * YSign;
		const FVector Az = MoonFixedToUnreal(FromSky(EqToME.Apply(PanSky::FVec3(0, 0, 1))));
		StarMesh->SetWorldRotation(FQuat(FMatrix(Ax, Ay, Az, FVector::ZeroVector)));

		// Reconstruction si la taille d'un pixel change (zoom, résolution) de plus de 3 %.
		const double PixelAngle = 2.0 * FMath::Tan(FMath::DegreesToRadians(HFovDeg) * 0.5) / ViewSize.X;
		if (BuiltPixelAngle <= 0.0 || FMath::Abs(PixelAngle / BuiltPixelAngle - 1.0) > 0.03)
		{
			BuildStars(PixelAngle);
		}
	}

	// --- Terre ---
	double EarthRadiusDeg = 0.0;
	const PanSky::FVec3 EarthME = PanSky::EarthDirectionFrom(CamSky, EarthRadiusDeg);
	EarthDirectionUnreal = MoonFixedToUnreal(FromSky(EarthME));
	const bool bEarthHidden = PanSky::RayHitsSphere(CamSky, EarthME, OccluderRadius);
	bEarthAboveHorizon = FVector::DotProduct(EarthDirectionUnreal, Up) > -FMath::Sin(FMath::DegreesToRadians(EarthRadiusDeg));
	EarthPhaseDeg = static_cast<float>(PanSky::EarthPhaseAngleDeg(EarthME, SunME));
	const double EarthshineReal = PanSky::EarthshineLux(EarthPhaseDeg);
	EarthshineGameLux = static_cast<float>(EarthshineReal * SunIlluminanceLux / PanSky::kSunIlluminanceLux);
	{
		const double Scale = 1.0 + (MaxEarthScale - 1.0) * FMath::Clamp(EarthSizeBoost, 0.f, 1.f);
		const double D = Distance * 0.9;
		const double Radius = D * FMath::Tan(FMath::DegreesToRadians(EarthRadiusDeg)) * Scale;
		PanSky::FVec3 Ex, Ey, Ez;
		PanSky::EarthBodyAxesME(EqToME, Gmst, Ex, Ey, Ez);
		const FVector Bx = MoonFixedToUnreal(FromSky(Ex));
		const FVector By = MoonFixedToUnreal(FromSky(Ey)) * YSign;
		const FVector Bz = MoonFixedToUnreal(FromSky(Ez));
		EarthMesh->SetWorldLocationAndRotation(CamLoc + EarthDirectionUnreal * D, FQuat(FMatrix(Bx, By, Bz, FVector::ZeroVector)));
		EarthMesh->SetWorldScale3D(FVector(Radius / SphereMeshRadiusCm));
		EarthMesh->SetVisibility(EarthMaterial && !bEarthHidden);
		if (EarthMaterial)
		{
			EarthMaterial->SetVectorParameterValue(TEXT("SunDirection"), FLinearColor(SunDirectionUnreal.X, SunDirectionUnreal.Y, SunDirectionUnreal.Z, 0.f));
			EarthMaterial->SetScalarParameterValue(TEXT("SunIlluminance"), SunIlluminanceLux);
			EarthMaterial->SetScalarParameterValue(TEXT("AlbedoScale"), EarthAlbedoScale);
		}
	}

	// --- Soleil ---
	const bool bSunHidden = PanSky::RayHitsSphere(CamSky, SunME, OccluderRadius);
	{
		const double D = Distance * 0.9;
		const double Radius = D * FMath::Tan(FMath::DegreesToRadians(PanSky::kSunAngularRadiusDeg));
		SunMesh->SetWorldLocation(CamLoc + SunDirectionUnreal * D);
		SunMesh->SetWorldScale3D(FVector(Radius / SphereMeshRadiusCm));
		SunMesh->SetVisibility(SunMaterial && !bSunHidden);
		if (SunMaterial)
		{
			// Luminance = éclairement / angle solide du disque, dans les unités du jeu.
			const double SolidAngle = UE_DOUBLE_PI * FMath::Square(FMath::DegreesToRadians(PanSky::kSunAngularRadiusDeg));
			SunMaterial->SetScalarParameterValue(TEXT("Luminance"), static_cast<float>(SunIlluminanceLux / SolidAngle * SunDiscLuminanceScale));
		}
	}

	// --- Visibilité des étoiles ---
	const double SunElevationDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(SunDirectionUnreal, Up), -1.0, 1.0)));
	ShadowTraceTimer -= DeltaSeconds;
	if (ShadowTraceTimer <= 0.0)
	{
		ShadowTraceTimer = 0.1;
		bCameraInSunlight = SunElevationDeg > -PanSky::kSunAngularRadiusDeg && !bSunHidden;
		if (bCameraInSunlight && bTraceCameraShadow)
		{
			FCollisionQueryParams Query(SCENE_QUERY_STAT(PanSkyShadow), true, this);
			if (APawn* Pawn = UGameplayStatics::GetPlayerPawn(this, 0))
			{
				Query.AddIgnoredActor(Pawn);
			}
			FHitResult Hit;
			bCameraInSunlight = !GetWorld()->LineTraceSingleByChannel(Hit, CamLoc, CamLoc + SunDirectionUnreal * (ShadowTraceKm * 1.0e5), ECC_Visibility, Query);
		}
	}
	const FVector Forward = CamRot.Vector();
	PanSky::FStarVisibilityInput In;
	In.SunElevationDeg = SunElevationDeg;
	In.bCameraInSunlight = bCameraInSunlight;
	In.ViewElevationDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(Forward, Up), -1.0, 1.0)));
	In.VerticalFovDeg = FMath::RadiansToDegrees(2.0 * FMath::Atan(FMath::Tan(FMath::DegreesToRadians(HFovDeg) * 0.5) * ViewSize.Y / ViewSize.X));
	In.ViewToSunDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Forward, SunDirectionUnreal), -1.0, 1.0)));
	In.bEarthVisible = !bEarthHidden && bEarthAboveHorizon;
	In.ViewToEarthDeg = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(FVector::DotProduct(Forward, EarthDirectionUnreal), -1.0, 1.0)));
	In.EarthshineLux = In.bEarthVisible ? EarthshineReal : 0.0;
	In.EarthElevationDeg = FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(EarthDirectionUnreal, Up), -1.0, 1.0)));
	const double TargetLog = FMath::LogX(10.0, FMath::Max(1e-9, PanSky::AdaptationLuminance(In)));
	AdaptLog10 = PanSky::AdaptLog10(AdaptLog10, TargetLog, DeltaSeconds);
	LimitingMagnitude = static_cast<float>(PanSky::LimitingMagnitude(FMath::Pow(10.0, AdaptLog10))
		+ MaxStarBoostMagnitudes * FMath::Clamp(StarVisibilityBoost, 0.f, 1.f));

	if (StarMaterial)
	{
		StarMaterial->SetScalarParameterValue(TEXT("LimitingMagnitude"), LimitingMagnitude);
		StarMaterial->SetScalarParameterValue(TEXT("FadeMagnitudes"), StarFadeMagnitudes);
		StarMaterial->SetScalarParameterValue(TEXT("Gain"), StarGain);
		StarMaterial->SetScalarParameterValue(TEXT("Compression"), StarFluxCompression);
		StarMaterial->SetScalarParameterValue(TEXT("MaxBrightness"), StarMaxBrightness);
		StarMaterial->SetScalarParameterValue(TEXT("Saturation"), StarSaturation);
	}
	// Plus aucune étoile visible (Sirius, la plus brillante, est à -1,46) : on épargne la passe translucide.
	StarMesh->SetVisibility(StarMaterial != nullptr && LimitingMagnitude > -1.46f);
}
