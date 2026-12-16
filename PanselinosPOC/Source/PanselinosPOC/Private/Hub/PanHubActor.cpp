// Pansélinos - Hub de l'ère 0 dans Unreal : voir PanHubActor.h.
#include "Hub/PanHubActor.h"

#include "Audio/PanSoundComponent.h"
#include "CesiumGeoreference.h"
#include "Cleaning/PanCleaningNet.h"
#include "Cleanliness/PanCleanliness.h"
#include "CleaningTools/PanCleaningToolComponent.h"
#include "Components/DecalComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Contracts/PanContracts.h"
#include "Depot/PanDepotActor.h"
#include "Economy/PanEconomyAuthority.h"
#include "Engine/DirectionalLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HubArt/PanHubArtScene.h"
#include "HubArt/PanHubArtSettings.h"
#include "HubArt/PanHubAudio.h"
#include "Hq/PanHq.h"
#include "Hq/PanHqData.h"
#include "Hq/PanHqProbe.h"
#include "Launch/PanLaunchBalance.h"
#include "Launch/PanLaunchPad.h"
#include "Map/PanMapSubsystem.h"
#include "Map/PanMapView.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PanMoon.h"
#include "Sky/PanSky.h"
#include "Slice/PanEra0Subsystem.h"
#include "UI/PanHubVisorLaunch.h"
#include "UI/PanHubVisorSources.h"
#include "UI/PanVisorHUD.h"

#include <algorithm>
#include <cmath>
#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogPanHub, Log, All);

using namespace Pan::Contracts;
using Pan::HubArt::V3;

namespace
{
	bool LoadText(const TCHAR* Rel, std::string& Out)
	{
		FString Json;
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), Rel);
		if (!FFileHelper::LoadFileToString(Json, *Path)) return false;
		const FTCHARToUTF8 Utf8(*Json);
		Out.assign(Utf8.Get(), Utf8.Length());
		return true;
	}

	// Pièces du hub hors du plan d'E0-18 (Proposition de l'intégration) : silo et convoyeur entre la
	// trémie (origine) et le pas de tir (15 m au nord). Mètres, repère du hub. Le silo tampon se tient
	// à l'ouest de la trémie, hors des emplacements d'E0-18 ; l'érecteur se couche vers le nord,
	// loin de la trémie et du tapis qui arrivent par le sud.
	constexpr double kSiloEastM = -5.0;
	constexpr double kSiloNorthM = -2.0;
	constexpr double kBeltStartNorthM = 1.7;
	constexpr double kBeltEndNorthM = 11.7;
	constexpr double kErectorSide = 1.0;         // +1 : pivot et érecteur couché au nord de la dalle
	constexpr double kBeltHeightM = 1.0;
	constexpr double kSlabTopM = 0.18;           // dalle frittée du pas de tir (make_meshes.py)
	constexpr double kHopperMouthM = 2.3;        // gueule de la trémie
	constexpr double kSoundSilenceS = 0.0;
}

/** Relais des événements du QG (E0-18) : pas encore au contrat 6, ils restent dans la colle. */
struct APanHubActor::FHqSink final : public Pan::Hq::IHqEventSink
{
	APanHubActor* Owner = nullptr;
	void OnHqEvent(const Pan::Hq::HqEvent& Event) override { if (Owner) Owner->OnHqEvent(Event); }
};

/** Abonné au bus de la partie : achats (capsules), fusées (art et son), vidages (trémie). */
struct APanHubActor::FBusSink final : public IGameEventSink
{
	APanHubActor* Owner = nullptr;
	void OnGameEvent(const GameEvent& E) override
	{
		if (Owner) Owner->OnGameEvent(uint16(E.Type), E.Player, E.TimeMs, E.Value, E.Ref, E.bHasWhere, E.Where.X, E.Where.Y, E.Where.Z);
	}
};

APanHubActor::APanHubActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostPhysics;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Racine"));
	RootComponent = Root;
	bReplicates = false;
}

APanHubActor::APanHubActor(FVTableHelper& Helper) : Super(Helper) {}
APanHubActor::~APanHubActor() = default;

APanHubActor* APanHubActor::Get(const UWorld* World)
{
	if (!World) return nullptr;
	for (TActorIterator<APanHubActor> It(const_cast<UWorld*>(World)); It; ++It) return *It;
	return nullptr;
}

void APanHubActor::BeginPlay()
{
	Super::BeginPlay();
	bAuthority = GetWorld()->GetNetMode() != NM_Client;
}

void APanHubActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld()))
	{
		if (BusSink) Era0->GetBus().Unsubscribe(BusSink.Get());
		// Fermeture du jeu ou changement de carte : ne pas rééquiper les outils (sans QG, tous les nœuds
		// achetés deviennent livrés et Equip publie sur un bus dont des abonnés sont déjà détruits :
		// plantage à la sortie vu au banc G). Seul un hub détruit en cours de partie rééquipe.
		const bool bWorldEnding = EndPlayReason != EEndPlayReason::Destroyed && EndPlayReason != EEndPlayReason::RemovedFromWorld;
		if (Era0->GetHq() == Hq.get()) Era0->SetHq(nullptr, !bWorldEnding);
	}
	Super::EndPlay(EndPlayReason);
}

// ---------------------------------------------------------------------------
// Repère du hub
// ---------------------------------------------------------------------------

V3 APanHubActor::MoonToHub(double X, double Y, double Z) const
{
	const double D[3] = { X - OriginMoon[0], Y - OriginMoon[1], Z - OriginMoon[2] };
	auto Dot3 = [](const double* A, const double* B) { return A[0] * B[0] + A[1] * B[1] + A[2] * B[2]; };
	return V3{ Dot3(D, EastMoon), Dot3(D, NorthMoon), Dot3(D, UpMoon) };
}

FVector APanHubActor::HubToUnreal(const V3& P) const
{
	return OriginU + (EastU * P.X + NorthU * P.Y + UpU * P.Z) * 100.0;
}

FVector APanHubActor::HubToUnreal(double EastM, double NorthM, double UpM) const
{
	return HubToUnreal(V3{ EastM, NorthM, UpM });
}

FRotator APanHubActor::HeadingRotation(double HeadingDeg) const
{
	// Maillages importés : X = est, Y = sud (glTF main droite -> Unreal main gauche), Z = haut.
	// Cap compté depuis le nord vers l'est (sens horaire vu de dessus).
	const double H = FMath::DegreesToRadians(HeadingDeg);
	const FVector X = EastU * std::cos(H) - NorthU * std::sin(H);
	const FVector Y = -(EastU * std::sin(H) + NorthU * std::cos(H));
	return FMatrix(X, Y, UpU, FVector::ZeroVector).Rotator();
}

FRotator APanHubActor::AxisRotation(const V3& Axis) const
{
	FVector Z = (EastU * Axis.X + NorthU * Axis.Y + UpU * Axis.Z).GetSafeNormal();
	if (Z.IsNearlyZero()) Z = UpU;
	// Garde l'est du maillage aussi près que possible de l'est du hub.
	FVector X = (EastU - Z * FVector::DotProduct(EastU, Z)).GetSafeNormal();
	if (X.IsNearlyZero()) X = (NorthU - Z * FVector::DotProduct(NorthU, Z)).GetSafeNormal();
	const FVector Y = FVector::CrossProduct(Z, X);  // main gauche : Z × X = Y
	return FMatrix(X, Y, Z, FVector::ZeroVector).Rotator();
}

double APanHubActor::GroundUpAt(double EastM, double NorthM) const
{
	const FVector At = HubToUnreal(EastM, NorthM, 0.0);
	FVector Point, Normal;
	if (Georeference.IsValid() && FPanMoon::TraceGround(GetWorld(), Georeference.Get(), At, Point, Normal, this))
	{
		return FVector::DotProduct(Point - OriginU, UpU) / 100.0;
	}
	return 0.0;
}

double APanHubActor::SunElevationDeg() const
{
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		if (!It->GetLightComponent() || !It->GetLightComponent()->IsVisible()) continue;
		const FVector ToSun = -It->GetActorForwardVector();
		return FMath::RadiansToDegrees(std::asin(FMath::Clamp(FVector::DotProduct(ToSun, UpU), -1.0, 1.0)));
	}
	return 30.0;
}

V3 APanHubActor::EarthDirHub(bool& bAbove) const
{
	for (TActorIterator<APanSky> It(GetWorld()); It; ++It)
	{
		const FVector D = It->GetEarthDirection().GetSafeNormal();
		if (D.IsNearlyZero()) break;
		const V3 Out{ FVector::DotProduct(D, EastU), FVector::DotProduct(D, NorthU), FVector::DotProduct(D, UpU) };
		bAbove = Out.Z > 0.0;
		return Out;
	}
	bAbove = true;
	return V3{ 0.0, 0.0, 1.0 };
}

double APanHubActor::DirtAroundPad() const
{
	// Saleté de l'anneau autour de la dalle : part propre du disque du souffle (masque E0-1).
	const APanCleaningNet* Net = APanCleaningNet::Get(GetWorld());
	APanCleaningNet* MutableNet = const_cast<APanCleaningNet*>(Net);
	Pan::Cleanliness::CleanlinessAuthority* Mask = MutableNet ? MutableNet->GetMutableCleanliness() : nullptr;
	if (!Mask || !Hq || Hq->Sites().empty()) return 1.0;
	const Pan::Hq::SlotDef* Slot = HqData->FindSlot(KeyToId("pas_de_tir"));
	if (!Slot) return 1.0;
	const Vec3d Center = Hq->SlotWorld(Hq->Sites().front(), *Slot);
	const Pan::Hq::MaskFootprintProbe Probe(*Mask, 192, 0.5);
	return 1.0 - Probe.CleanPermil(Center, 14.0) / 1000.0;
}

// ---------------------------------------------------------------------------
// Mise en place
// ---------------------------------------------------------------------------

bool APanHubActor::TryInit()
{
	UWorld* World = GetWorld();
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
	if (!Era0) return false;
	if (!Georeference.IsValid()) Georeference = FPanMoon::Find(World);
	if (!Georeference.IsValid()) return false;
	if (!Depot.IsValid())
	{
		for (TActorIterator<APanDepotActor> It(World); It; ++It)
		{
			if (It->DepotKey == DepotKey || !Depot.IsValid()) Depot = *It;
		}
	}
	if (!Depot.IsValid() || !Depot->GetCore()) return false;
	// Le dépôt se repose sur le sol chargé toutes les 2 s : on attend qu'il ait trouvé le sol.
	if (InitWaitS < 4.0) return false;

	const Vec3d O = Depot->GetCore()->Config().Position;
	OriginMoon[0] = O.X; OriginMoon[1] = O.Y; OriginMoon[2] = O.Z;
	Vec3d E, N, U;
	LocalFrameAt(O, E, N, U);
	EastMoon[0] = E.X; EastMoon[1] = E.Y; EastMoon[2] = E.Z;
	NorthMoon[0] = N.X; NorthMoon[1] = N.Y; NorthMoon[2] = N.Z;
	UpMoon[0] = U.X; UpMoon[1] = U.Y; UpMoon[2] = U.Z;
	ACesiumGeoreference* Geo = Georeference.Get();
	OriginU = Geo->TransformEarthCenteredEarthFixedPositionToUnreal(FVector(O.X, O.Y, O.Z));
	// TransformEarthCenteredEarthFixedDirectionToUnreal suit l'échelle cm/m : normaliser.
	EastU = Geo->TransformEarthCenteredEarthFixedDirectionToUnreal(FVector(E.X, E.Y, E.Z)).GetSafeNormal();
	NorthU = Geo->TransformEarthCenteredEarthFixedDirectionToUnreal(FVector(N.X, N.Y, N.Z)).GetSafeNormal();
	UpU = Geo->TransformEarthCenteredEarthFixedDirectionToUnreal(FVector(U.X, U.Y, U.Z)).GetSafeNormal();
	SetActorLocation(OriginU);

	// Données (Data/ : mêmes règles d'empaquetage que Data/Balance).
	std::string Text, Error;
	HqData = std::make_unique<Pan::Hq::HqData>();
	if (!LoadText(TEXT("Data/Hq/qg_ere0.json"), Text) || !Pan::Hq::LoadHqData(Text, *HqData, Error))
	{
		UE_LOG(LogPanHub, Error, TEXT("Hub : Data/Hq/qg_ere0.json illisible (%s)."), UTF8_TO_TCHAR(Error.c_str()));
		HqData.reset();
		return false;
	}
	LaunchBalance = std::make_unique<Pan::Launch::LaunchBalance>();
	if (!LoadText(TEXT("Data/Launch/ere0.json"), Text) || !Pan::Launch::ParseLaunchBalance(Text, *LaunchBalance, Error))
	{
		UE_LOG(LogPanHub, Error, TEXT("Hub : Data/Launch/ere0.json illisible (%s)."), UTF8_TO_TCHAR(Error.c_str()));
		LaunchBalance.reset();
		return false;
	}
	ArtSettings = std::make_unique<Pan::HubArt::HubArtSettings>(Pan::HubArt::HubArtSettings::Defaults());
	if (!LoadText(TEXT("Data/HubArt/hub_art.json"), Text) || !Pan::HubArt::LoadHubArtSettings(Text, *ArtSettings, Error))
	{
		UE_LOG(LogPanHub, Warning, TEXT("Hub : Data/HubArt/hub_art.json illisible (%s), réglages par défaut."), UTF8_TO_TCHAR(Error.c_str()));
		*ArtSettings = Pan::HubArt::HubArtSettings::Defaults();
	}
	Pan::HubArt::RealismSliders Sliders;
	Sliders.Trail = TrailSlider;
	Sliders.DustVisibility = DustSlider;
	Scene = std::make_unique<Pan::HubArt::HubArtScene>(*ArtSettings, Sliders);
	Audio = std::make_unique<Pan::HubArt::HubAudio>(*ArtSettings);
	Frame = std::make_unique<Pan::HubArt::HubArtFrame>();
	LastView = std::make_unique<Pan::Launch::PadView>();
	PriceRawDustPerKg = UPanCleaningToolComponent::LoadToolBalance().RawDustPricePerKg;

	const int64 Now = Era0->NowMs();
	if (bAuthority && Era0->GetEconomy())
	{
		HqSink = MakeShared<FHqSink>();
		HqSink->Owner = this;
		Hq = std::make_unique<Pan::Hq::HqAuthority>(*HqData, HqSink.Get());
		HqIdValue = Hq->AddHq(HqData->HqKeyText, O, Depot->GetCore()->Config().Depot, Now);

		Pan::Launch::PadConfig Cfg;
		Cfg.Pad = KeyToId("pas_de_tir_tranquillite");
		Cfg.Channel = 0;
		if (const Pan::Hq::SlotDef* Slot = HqData->FindSlot(KeyToId("pas_de_tir")))
		{
			Cfg.Position = Hq->SlotWorld(Hq->Sites().front(), *Slot);
		}
		Pad = std::make_unique<Pan::Launch::LaunchPad>(Cfg, *LaunchBalance);

		BusSink = MakeShared<FBusSink>();
		BusSink->Owner = this;
		Era0->GetBus().Subscribe(BusSink.Get());
		Era0->SetHq(Hq.get());
		if (Depot->GetCore()->Config().bSellOnUnload)
		{
			UE_LOG(LogPanHub, Warning, TEXT("Hub : le dépôt vend encore au vidage (-PanDepotVente) : la fusée ne vendra que ce qui reste au silo."));
		}
	}

	InitVisuals();
	bReady = true;
	UE_LOG(LogPanHub, Display, TEXT("Hub prêt (%s) : QG %s au dépôt %s, pas de tir à 15 m au nord, %d fusées, %d emplacements."),
		bAuthority ? TEXT("hôte") : TEXT("client, éléments fixes seulement"), UTF8_TO_TCHAR(HqData->HqKeyText.c_str()), *DepotKey,
		int32(LaunchBalance->Rockets.size()), int32(HqData->Slots.size()));
	return true;
}

UStaticMesh* APanHubActor::LoadMesh(const TCHAR* Name)
{
	if (TObjectPtr<UStaticMesh>* Found = Meshes.Find(Name)) return Found->Get();
	const FString Path = FString::Printf(TEXT("%s/%s/StaticMeshes/%s.%s"), *AssetRoot, Name, Name, Name);
	UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Path);
	if (!Mesh) UE_LOG(LogPanHub, Warning, TEXT("Hub : maillage %s absent (lancer tools/hubart/hubart_integrate.py)."), *Path);
	Meshes.Add(Name, Mesh);
	return Mesh;
}

UStaticMeshComponent* APanHubActor::NewMeshComponent(UStaticMesh* Mesh, FName Name)
{
	UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(this, Name);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetStaticMesh(Mesh);
	C->SetupAttachment(Root);
	C->SetUsingAbsoluteLocation(true);
	C->SetUsingAbsoluteRotation(true);
	C->SetUsingAbsoluteScale(true);
	C->RegisterComponent();
	return C;
}

UStaticMeshComponent* APanHubActor::PlaceStatic(UStaticMesh* Mesh, double EastM, double NorthM, double HeadingDeg, double UpOffsetM, FVector Scale)
{
	if (!Mesh) return nullptr;
	UStaticMeshComponent* C = NewMeshComponent(Mesh, MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), Mesh->GetFName()));
	FPanHubPiece P;
	P.Comp = C;
	P.EastM = EastM;
	P.NorthM = NorthM;
	P.HeadingDeg = HeadingDeg;
	P.UpOffsetM = UpOffsetM;
	P.Scale = Scale;
	const double G = GroundUpAt(EastM, NorthM);
	P.bGrounded = G != 0.0;
	C->SetWorldLocationAndRotation(HubToUnreal(EastM, NorthM, G + UpOffsetM), HeadingRotation(HeadingDeg));
	C->SetWorldScale3D(Scale);
	Pieces.Add(P);
	return C;
}

void APanHubActor::SetEmissive(UStaticMeshComponent* Comp, FName Slot, float Intensity, float Fill)
{
	if (!Comp) return;
	const int32 Index = Comp->GetMaterialIndex(Slot);
	if (Index == INDEX_NONE) return;
	UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(Comp->GetMaterial(Index));
	if (!Mid)
	{
		Mid = Comp->CreateDynamicMaterialInstance(Index);
		if (!Mid) return;
	}
	Mid->SetScalarParameterValue(TEXT("Intensite"), Intensity);
	Mid->SetScalarParameterValue(TEXT("Remplissage"), Fill);
}

void APanHubActor::InitVisuals()
{
	const Pan::Hq::SlotDef* PadSlot = HqData->FindSlot(KeyToId("pas_de_tir"));
	const double PadE = PadSlot ? PadSlot->EastCm / 100.0 : 0.0;
	const double PadN = PadSlot ? PadSlot->NorthCm / 100.0 : 15.0;

	// Chaîne du pas de tir : trémie (sur le dépôt), convoyeur, silo, dalle et tour, érecteur.
	if (Depot.IsValid()) Depot->HideBaseForHub();
	PlaceStatic(LoadMesh(TEXT("SM_Tremie")), 0.0, 0.0, 0.0);
	SiloMesh = PlaceStatic(LoadMesh(TEXT("SM_Silo")), kSiloEastM, kSiloNorthM, 0.0);
	for (double N = kBeltStartNorthM; N + 2.0 <= kBeltEndNorthM + 0.01; N += 2.0)
	{
		// Le tronçon s'étend vers +Y source (nord) depuis son origine.
		PlaceStatic(LoadMesh(TEXT("SM_Convoyeur_Troncon")), 0.0, N, 0.0, kBeltHeightM);
	}
	for (double N = kBeltStartNorthM + 1.0; N < kBeltEndNorthM; N += 4.0)
	{
		PlaceStatic(LoadMesh(TEXT("SM_Convoyeur_Pied")), 0.0, N, 0.0, 0.0, FVector(1.0, 1.0, kBeltHeightM / 4.05));
	}
	PadMesh = PlaceStatic(LoadMesh(TEXT("SM_PasDeTir")), PadE, PadN, 0.0);
	if (const Pan::Hq::SlotDef* Team = HqData->FindSlot(KeyToId("capsule_equipe")))
	{
		PlaceStatic(LoadMesh(TEXT("SM_Module_Capsule")), Team->EastCm / 100.0, Team->NorthCm / 100.0, Team->HeadingDeg);
	}
	Erector = NewMeshComponent(LoadMesh(TEXT("SM_Erecteur")), TEXT("Erecteur"));
	RocketOnPad = NewMeshComponent(nullptr, TEXT("FuseeAuPasDeTir"));

	Grains = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, TEXT("Grains"));
	Glows = NewObject<UHierarchicalInstancedStaticMeshComponent>(this, TEXT("Lueurs"));
	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	for (UHierarchicalInstancedStaticMeshComponent* H : { Grains.Get(), Glows.Get() })
	{
		H->SetStaticMesh(Sphere);
		H->SetMobility(EComponentMobility::Movable);
		H->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		H->SetCastShadow(H == Grains.Get());
		H->SetupAttachment(Root);
		H->SetUsingAbsoluteLocation(true);
		H->SetUsingAbsoluteRotation(true);
		H->SetUsingAbsoluteScale(true);
		H->SetWorldTransform(FTransform::Identity);
		H->RegisterComponent();
	}
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *(AssetRoot + TEXT("/Materials/M_Hub_Grain.M_Hub_Grain")))) Grains->SetMaterial(0, M);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *(AssetRoot + TEXT("/Materials/M_Hub_AdditiveISM.M_Hub_AdditiveISM")))) Glows->SetMaterial(0, M);
	AdditiveMaterial = LoadObject<UMaterialInterface>(nullptr, *(AssetRoot + TEXT("/Materials/M_Hub_Additive.M_Hub_Additive")));
	GhostMaterial = AdditiveMaterial;

	Halo = NewObject<UDecalComponent>(this, TEXT("Aureole"));
	Halo->SetupAttachment(Root);
	Halo->SetUsingAbsoluteLocation(true);
	Halo->SetUsingAbsoluteRotation(true);
	Halo->SetUsingAbsoluteScale(true);
	if (UMaterialInterface* M = LoadObject<UMaterialInterface>(nullptr, *(AssetRoot + TEXT("/Materials/M_Hub_Halo.M_Hub_Halo"))))
	{
		HaloMid = UMaterialInstanceDynamic::Create(M, this);
		Halo->SetDecalMaterial(HaloMid);
	}
	Halo->RegisterComponent();
	Halo->SetVisibility(false);
}

UStaticMesh* APanHubActor::RocketMesh(uint32 RocketId)
{
	const Pan::HubArt::RocketLook* Look = ArtSettings ? ArtSettings->FindRocket(RocketId) : nullptr;
	if (!Look) return nullptr;
	const FString Name = UTF8_TO_TCHAR(Look->Mesh.c_str());
	return LoadMesh(*Name);
}

UStaticMesh* APanHubActor::ModuleMesh(uint32 ModuleKey)
{
	// Proposition de l'intégration : E0-21 n'a dessiné que le hall, le garage et la capsule-module ;
	// salle du globe, atelier et vestiaires reprennent la capsule-module en attendant leur art.
	if (ModuleKey == KeyToId("hall")) return LoadMesh(TEXT("SM_Module_Hall"));
	if (ModuleKey == KeyToId("garage")) return LoadMesh(TEXT("SM_Module_Garage"));
	if (ModuleKey == KeyToId("salle_du_globe") || ModuleKey == KeyToId("atelier") || ModuleKey == KeyToId("vestiaire"))
	{
		return LoadMesh(TEXT("SM_Module_Capsule"));
	}
	return nullptr;  // initiaux (trémie, pylône, pas de tir, capsule de l'équipe) : pièces fixes
}

UStaticMeshComponent* APanHubActor::PoolMesh(TArray<TObjectPtr<UStaticMeshComponent>>& Pool, int32& Used, UStaticMesh* Mesh)
{
	if (Used >= Pool.Num())
	{
		Pool.Add(NewMeshComponent(Mesh, MakeUniqueObjectName(this, UStaticMeshComponent::StaticClass(), TEXT("Hub"))));
	}
	UStaticMeshComponent* C = Pool[Used++];
	if (C->GetStaticMesh() != Mesh)
	{
		C->SetStaticMesh(Mesh);
		C->EmptyOverrideMaterials();
	}
	C->SetVisibility(true);
	return C;
}

void APanHubActor::HidePoolRest(TArray<TObjectPtr<UStaticMeshComponent>>& Pool, int32 Used)
{
	for (int32 I = Used; I < Pool.Num(); ++I) Pool[I]->SetVisibility(false);
}

// ---------------------------------------------------------------------------
// Événements
// ---------------------------------------------------------------------------

void APanHubActor::OnHqEvent(const Pan::Hq::HqEvent& Event)
{
	const char* Name = Pan::Hq::HqEventName(Event.Type);
	UE_LOG(LogPanHub, Display, TEXT("QG : %s (joueur %u, valeur %lld, réf %llu)"), Name ? UTF8_TO_TCHAR(Name) : TEXT("?"),
		Event.Player, (long long)Event.Value, (unsigned long long)Event.Ref);
	const double NowS = Event.TimeMs / 1000.0;
	switch (Event.Type)
	{
	case Pan::Hq::HqEventType::CapsuleDescending:
		if (Scene && Event.bHasWhere)
		{
			Pan::HubArt::CapsuleInput In;
			In.Pad = MoonToHub(Event.Where.X, Event.Where.Y, Event.Where.Z);
			In.Pad.Z += GroundUpAt(In.Pad.X, In.Pad.Y);
			In.StartS = NowS;
			In.LandS = Event.Value / 1000.0;
			In.AltitudeM = HqData ? HqData->DescentAltitudeM : 3000.0;
			In.Seed = uint32(Event.Ref);
			In.SunElevationDeg = SunElevationDeg();
			Scene->OnCapsule(In);
		}
		break;
	case Pan::Hq::HqEventType::CapsuleLanded:
		if (Audio && Event.bHasWhere) Audio->OnCapsuleLanded(NowS, MoonToHub(Event.Where.X, Event.Where.Y, Event.Where.Z));
		break;
	case Pan::Hq::HqEventType::NodeDelivered:
		if (UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld())) Era0->ResyncTools();
		break;
	default:
		break;
	}
}

void APanHubActor::OnGameEvent(uint16 Type, uint32 Player, int64 TimeMs, int64 Value, uint64 Ref, bool bHasWhere, double X, double Y, double Z)
{
	const GameEventType T = static_cast<GameEventType>(Type);
	const double NowS = TimeMs / 1000.0;
	switch (T)
	{
	case GameEventType::PurchaseCompleted:
		if (Hq)
		{
			const uint32 Capsule = Hq->OnMatrixPurchase(MatrixNodeId(Ref), Player, TimeMs);
			if (Capsule) UE_LOG(LogPanHub, Display, TEXT("QG : achat %llu -> capsule n° %u"), (unsigned long long)Ref, Capsule);
		}
		break;
	case GameEventType::PlayerJoined:
		if (Hq && Player != kNoPlayer) Hq->OnPlayerJoined(Player, TimeMs);
		break;
	case GameEventType::RocketLaunched:
		if (Scene && Pad && LastView)
		{
			const Pan::Launch::PadView View = Pad->View(TimeMs, *Depot->GetCore());
			if (View.InFlight.empty()) break;
			const Pan::Launch::Flight& F = View.InFlight.back();
			Pan::HubArt::LaunchInput In;
			In.Rocket = F.Rocket;
			In.Flight = F.Number;
			const V3 P = MoonToHub(Pad->Config().Position.X, Pad->Config().Position.Y, Pad->Config().Position.Z);
			In.Pad = V3{ P.X, P.Y, GroundUpAt(P.X, P.Y) + kSlabTopM };
			In.IgnitionS = NowS;
			In.ArrivalS = F.ArrivalMs / 1000.0;
			In.EarthDir = EarthDirHub(In.bEarthAboveHorizon);
			In.SunElevationDeg = SunElevationDeg();
			In.Dirt = DirtAroundPad();
			Scene->OnLaunch(In);
			if (Audio)
			{
				if (const Pan::HubArt::RocketLook* Look = ArtSettings->FindRocket(F.Rocket)) Audio->OnLaunch(NowS, In.Pad, *Look, In.Dirt);
			}
			UE_LOG(LogPanHub, Display, TEXT("Fusée n° %u partie (%lld g), saleté autour de la dalle %.2f, Soleil à %.1f°."), F.Number, (long long)F.PayloadG, In.Dirt, In.SunElevationDeg);
		}
		break;
	case GameEventType::RocketDelivered:
		if (Audio) Audio->OnDelivered(NowS);
		UE_LOG(LogPanHub, Display, TEXT("Livraison reçue sur Terre : +%lld CA."), (long long)Value);
		break;
	case GameEventType::SiloBacklog:
		if (Audio) Audio->OnSiloBacklog(NowS);
		break;
	case GameEventType::DepotUnloaded:
		if (Scene && Value > 0)
		{
			Pan::HubArt::PourInput In;
			const V3 Mouth{ 0.0, 0.0, GroundUpAt(0.0, 0.0) + kHopperMouthM };
			In.To = Mouth;
			In.From = bHasWhere ? MoonToHub(X, Y, Z) : V3{ 2.1, 0.0, Mouth.Z };
			In.From.Z = std::max(In.From.Z, Mouth.Z - 1.0) + 1.2;  // sortie de la réserve, dans le dos
			In.StartS = NowS;
			In.MassG = double(Value);
			In.Seed = uint32(TimeMs);
			Scene->OnUnload(In);
		}
		break;
	default:
		break;
	}
}

// ---------------------------------------------------------------------------
// Image
// ---------------------------------------------------------------------------

void APanHubActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!bReady)
	{
		InitWaitS += DeltaSeconds;
		TryInit();
		return;
	}
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld());
	const int64 Now = Era0 ? Era0->NowMs() : int64(GetWorld()->GetTimeSeconds() * 1000.0);

	// Les tuiles fines du sol arrivent après coup : reposer les pièces sur le vrai sol pendant ~30 s.
	GroundRetraceS += DeltaSeconds;
	if (GroundRetraceS > 2.0 && GroundRetraces < 15)
	{
		GroundRetraceS = 0.0;
		++GroundRetraces;
		for (FPanHubPiece& P : Pieces)
		{
			const double G = GroundUpAt(P.EastM, P.NorthM);
			P.Comp->SetWorldLocation(HubToUnreal(P.EastM, P.NorthM, G + P.UpOffsetM));
		}
	}

	if (bAuthority && Hq && Pad) TickHost(Now);
	WireVisorAndMap();
	TickVisuals(Now);
	TickAudio(Now / 1000.0);
}

void APanHubActor::TickHost(int64 NowMs)
{
	UWorld* World = GetWorld();
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
	if (APanCleaningNet* Net = APanCleaningNet::Get(World))
	{
		if (Pan::Cleanliness::CleanlinessAuthority* Mask = Net->GetMutableCleanliness())
		{
			const Pan::Hq::MaskFootprintProbe Probe(*Mask);
			Hq->Tick(NowMs, Probe);
		}
	}
	if (Era0 && Era0->GetEconomy() && Depot.IsValid() && Depot->GetMutableCore())
	{
		Pad->Tick(NowMs, *Depot->GetMutableCore(), *Era0->GetEconomy(), &Era0->GetBus());
		*LastView = Pad->View(NowMs, *Depot->GetCore());
	}
	const Pan::Launch::PadView& V = *LastView;
	if (int32(V.Phase) != LastPhase)
	{
		if (V.Phase == Pan::Launch::PadPhase::Countdown && Audio)
		{
			const V3 P = MoonToHub(Pad->Config().Position.X, Pad->Config().Position.Y, Pad->Config().Position.Z);
			Audio->OnCountdown(NowMs / 1000.0, P);
		}
		LastPhase = int32(V.Phase);
	}
	const bool bLoading = V.Phase == Pan::Launch::PadPhase::Loading && V.SiloG > 0;
	if (bLoading != bConveyorOn && Audio)
	{
		Audio->SetConveyor(bLoading, V3{ 0.0, 0.0, 0.0 });
		bConveyorOn = bLoading;
	}

	Stats.Stage = Hq->Sites().empty() ? 0 : int32(Hq->Sites().front().Stage);
	Stats.PadPhase = int32(V.Phase);
	Stats.SiloG = V.SiloG;
	Stats.LoadedG = V.LoadedG;
	Stats.PayloadG = V.PayloadG;
	Stats.FlightsLaunched = int32(V.FlightsLaunched);
	Stats.FlightsPaid = int32(V.FlightsPaid);
	Stats.CreditsEarned = V.CreditsEarned;
	Stats.CapsulesDescending = Stats.CapsulesLanded = 0;
	for (const Pan::Hq::Capsule& C : Hq->Capsules())
	{
		Stats.CapsulesDescending += C.State == Pan::Hq::CapsuleState::Descending;
		Stats.CapsulesLanded += C.State == Pan::Hq::CapsuleState::Landed;
	}
	Stats.ModulesBuilt = Stats.ModulesReserved = 0;
	for (const Pan::Hq::HqSite& S : Hq->Sites())
	{
		for (const Pan::Hq::ModuleRecord& R : S.Modules)
		{
			Stats.ModulesBuilt += R.State == Pan::Hq::ModuleState::Built;
			Stats.ModulesReserved += R.State == Pan::Hq::ModuleState::Reserved;
		}
	}
	Stats.bReady = true;
}

void APanHubActor::TickVisuals(int64 NowMs)
{
	const double NowS = NowMs / 1000.0;
	const Pan::Hq::SlotDef* PadSlot = HqData->FindSlot(KeyToId("pas_de_tir"));
	const double PadE = PadSlot ? PadSlot->EastCm / 100.0 : 0.0;
	const double PadN = PadSlot ? PadSlot->NorthCm / 100.0 : 15.0;
	const double PadGround = GroundUpAt(PadE, PadN);
	const V3 PadCenter{ PadE, PadN, PadGround + kSlabTopM };

	// --- Pas de tir : érecteur, fusée en service, jauge, feux, dégazage ---
	Frame->Clear();
	Pan::HubArt::PadVisual PV;
	const Pan::HubArt::RocketLook* Look = nullptr;
	if (Pad)
	{
		const Pan::Launch::PadView& V = *LastView;
		Look = ArtSettings->FindRocket(V.Rocket);
		Pan::HubArt::PadInput In;
		In.Phase = static_cast<Pan::HubArt::PadPhaseIn>(uint8(V.Phase));
		In.PhaseStartS = V.PhaseStartMs / 1000.0;
		In.PhaseEndS = V.PhaseEndMs < 0 ? -1.0 : V.PhaseEndMs / 1000.0;
		In.NowS = NowS;
		In.Loaded = V.PayloadG > 0 ? double(V.LoadedG) / double(V.PayloadG) : 0.0;
		In.Rocket = V.Rocket;
		In.Seed = V.FlightsLaunched + 1;
		if (Look) PV = Pan::HubArt::EvaluatePad(In, *Look, ArtSettings->Pad, PadCenter, &Frame->Sprites);
	}
	else
	{
		// Client : fusée de départ dressée, sans état (réplication à faire).
		PV.ErectorDeg = 90.0;
		PV.bRocketOnPad = false;
	}
	const double D = Look ? Look->DiameterM : 1.7;
	// Érecteur : pivot au bord de la dalle (côté kErectorSide), bras couché vers l'extérieur à 0°,
	// dressé à 90° ; sa face (Z du maillage) regarde alors la fusée.
	const double PivotOffM = D / 2.0 + 1.2;
	const double Side = kErectorSide;
	const V3 Pivot{ PadE, PadN + Side * PivotOffM, PadGround + kSlabTopM };
	const double Theta = FMath::DegreesToRadians(PV.ErectorDeg);
	const V3 ArmDir{ 0.0, Side * std::cos(Theta), std::sin(Theta) };
	const V3 FaceDir{ 0.0, -Side * std::sin(Theta), std::cos(Theta) };
	{
		// Repère du maillage importé : X = est, Y = bras (sud des sources), Z = face. (X, Y, Z) garde
		// l'orientation de (est, -nord, haut) : X passe à l'ouest quand le bras se couche au nord.
		const auto ToU = [&](const V3& V) { return (EastU * V.X + NorthU * V.Y + UpU * V.Z).GetSafeNormal(); };
		Erector->SetWorldLocationAndRotation(HubToUnreal(Pivot), FMatrix(EastU * -Side, ToU(ArmDir), ToU(FaceDir), FVector::ZeroVector).Rotator());
	}
	if (RocketOnPad)
	{
		UStaticMesh* Mesh = (Pad && PV.bRocketOnPad) ? RocketMesh(LastView->Rocket) : nullptr;
		RocketOnPad->SetVisibility(Mesh != nullptr);
		if (Mesh)
		{
			if (RocketOnPad->GetStaticMesh() != Mesh) { RocketOnPad->SetStaticMesh(Mesh); RocketOnPad->EmptyOverrideMaterials(); }
			// La fusée suit l'érecteur, posée sur sa face : couchée le long du bras à 0°, dressée au
			// centre de la dalle à 90° (le pied à la hauteur de la dalle).
			RocketOnPad->SetWorldLocationAndRotation(HubToUnreal(Pivot + FaceDir * PivotOffM), AxisRotation(ArmDir));
			SetEmissive(RocketOnPad, TEXT("M_Albedo_Jauge"), PV.Gauge > 0.0 ? 6.f : 0.f, float(PV.Gauge));
			SetEmissive(RocketOnPad, TEXT("M_Albedo_Tuyere"), 0.f);
		}
	}
	SetEmissive(PadMesh, TEXT("M_Albedo_Feux"), float(12.0 * PV.Lights));
	if (SiloMesh && Pad)
	{
		const double SiloFill = LastView->PayloadG > 0 ? FMath::Clamp(double(LastView->SiloG) / double(LastView->PayloadG * 3), 0.0, 1.0) : 0.0;
		SetEmissive(SiloMesh, TEXT("M_Albedo_Jauge"), SiloFill > 0.0 ? 4.f : 0.f, float(SiloFill));
	}
	if (Pad && LastView->Phase == Pan::Launch::PadPhase::Loading && LastView->SiloG > 0)
	{
		ConveyorTravelM += ArtSettings->Hopper.BeltSpeedMs * double(GetWorld()->GetDeltaSeconds());
		const double Belt = GroundUpAt(0.0, 4.0) + kBeltHeightM + 0.15;
		const std::vector<V3> Path{ V3{ 0.0, kBeltStartNorthM, Belt }, V3{ 0.0, kBeltEndNorthM, Belt } };
		Pan::HubArt::ConveyorPackets(ConveyorTravelM, Path, ArtSettings->Hopper, Frame->Sprites);
	}

	// --- Scène : fusées en vol, éjectas, vidages, capsules, auréole ---
	if (Scene)
	{
		Pan::HubArt::HubArtFrame SceneFrame;
		Scene->Evaluate(NowS, SceneFrame);
		Frame->Rockets = std::move(SceneFrame.Rockets);
		Frame->Capsules = std::move(SceneFrame.Capsules);
		Frame->Flashes = std::move(SceneFrame.Flashes);
		Frame->Halos = std::move(SceneFrame.Halos);
		Frame->Sprites.insert(Frame->Sprites.end(), SceneFrame.Sprites.begin(), SceneFrame.Sprites.end());
	}

	int32 FlightsUsed = 0, PlumesUsed = 0, LightsUsed = 0;
	auto Plume = [&](const V3& Tip, const V3& Axis, double Length, double HalfAngleDeg, double Radius, FLinearColor Color, float Intensity, float Opacity)
	{
		if (Length <= 0.05 || Opacity <= 0.001f || !AdditiveMaterial) return;
		static UStaticMesh* Cone = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cone.Cone"));
		UStaticMeshComponent* C = PoolMesh(PlumePool, PlumesUsed, Cone);
		C->SetCastShadow(false);
		UMaterialInstanceDynamic* Mid = Cast<UMaterialInstanceDynamic>(C->GetMaterial(0));
		if (!Mid) { Mid = UMaterialInstanceDynamic::Create(AdditiveMaterial, this); C->SetMaterial(0, Mid); }
		Mid->SetVectorParameterValue(TEXT("Couleur"), Color);
		Mid->SetScalarParameterValue(TEXT("Intensite"), Intensity);
		Mid->SetScalarParameterValue(TEXT("Opacite"), Opacity);
		Mid->SetScalarParameterValue(TEXT("FonduAxe"), 1.f);
		// Cône du moteur : pointe en +Z, base de 50 cm de rayon, centré. Pointe sur la tuyère, base vers l'aval.
		const double R = Radius > 0.0 ? Radius : Length * std::tan(FMath::DegreesToRadians(FMath::Min(HalfAngleDeg, 80.0)));
		const V3 Center = Tip - Axis * (Length / 2.0);
		C->SetWorldLocationAndRotation(HubToUnreal(Center), AxisRotation(Axis));
		C->SetWorldScale3D(FVector(R * 2.0, R * 2.0, Length));
	};
	bFlightVisible = false;
	for (const Pan::HubArt::RocketDraw& R : Frame->Rockets)
	{
		if (!R.State.bVisible) continue;
		if (!bFlightVisible) { bFlightVisible = true; FlightPosM = FVector(R.State.Pos.X, R.State.Pos.Y, R.State.Pos.Z); }
		if (UStaticMesh* Mesh = RocketMesh(R.Rocket))
		{
			UStaticMeshComponent* C = PoolMesh(FlightPool, FlightsUsed, Mesh);
			C->SetWorldLocationAndRotation(HubToUnreal(R.State.Pos), AxisRotation(R.State.Axis));
			SetEmissive(C, TEXT("M_Albedo_Tuyere"), float(8.0 * R.State.NozzleGlow));
			SetEmissive(C, TEXT("M_Albedo_Jauge"), 0.f, 0.f);
		}
		const float Lit = R.State.bSunlit ? 1.f : 0.15f;
		// Dans le vide le panache s'évase et pâlit vite : à peine visible, surtout près de la tuyère.
		Plume(R.State.Pos, R.State.Axis, R.State.PlumeLengthM, R.State.PlumeHalfAngleDeg, 0.0, FLinearColor(1.0f, 0.93f, 0.82f), 0.15f, float(R.State.PlumeAlpha) * Lit);
		Plume(R.State.Pos, R.State.Axis, R.State.CoreLengthM, 0.0, R.State.CoreRadiusM, FLinearColor(0.75f, 0.85f, 1.0f), 20.f, float(R.State.Throttle));
		if (R.State.Throttle > 0.01)
		{
			if (LightsUsed >= LightPool.Num())
			{
				UPointLightComponent* L = NewObject<UPointLightComponent>(this, MakeUniqueObjectName(this, UPointLightComponent::StaticClass(), TEXT("Moteur")));
				L->SetupAttachment(Root);
				L->SetUsingAbsoluteLocation(true);
				L->SetAttenuationRadius(6000.f);
				L->SetLightColor(FLinearColor(1.0f, 0.8f, 0.6f));
				L->SetCastShadows(false);
				L->RegisterComponent();
				LightPool.Add(L);
			}
			UPointLightComponent* L = LightPool[LightsUsed++];
			L->SetVisibility(true);
			L->SetWorldLocation(HubToUnreal(R.State.Pos - R.State.Axis * 1.0));
			L->SetIntensity(float(200000.0 * R.State.Throttle * (Look ? Look->Glow : 0.5)));
		}
		if (R.State.PointBrightness > 0.0)
		{
			// Point lumineux vu de loin : une lueur dont la taille suit la distance à la caméra.
			Pan::HubArt::Sprite S;
			S.Kind = Pan::HubArt::SpriteKind::Trail;
			S.Pos = R.State.Pos;
			S.Alpha = R.State.PointBrightness;
			S.RadiusM = -1.0;  // marqueur : taille à l'écran
			Frame->Sprites.push_back(S);
		}
	}
	HidePoolRest(FlightPool, FlightsUsed);
	for (int32 I = LightsUsed; I < LightPool.Num(); ++I) LightPool[I]->SetVisibility(false);

	// Capsules : en descente (scène E0-21), puis coques posées en attente d'un emplacement propre (E0-18).
	int32 CapsulesUsed = 0;
	bCapsuleVisible = false;
	UStaticMesh* CapsuleMesh = LoadMesh(TEXT("SM_Capsule_Station"));
	for (const Pan::HubArt::CapsuleState& Cs : Frame->Capsules)
	{
		if (!Cs.bVisible || Cs.bLanded || !CapsuleMesh) continue;
		if (!bCapsuleVisible) { bCapsuleVisible = true; CapsulePosM = FVector(Cs.Pos.X, Cs.Pos.Y, Cs.Pos.Z); }
		UStaticMeshComponent* C = PoolMesh(CapsulePool, CapsulesUsed, CapsuleMesh);
		C->SetWorldLocationAndRotation(HubToUnreal(Cs.Pos), HeadingRotation(0.0));
		SetEmissive(C, TEXT("M_Albedo_Tuyere"), float(10.0 * Cs.Retro));
		Plume(Cs.Pos + V3{ 0.0, 0.0, 0.5 }, V3{ 0.0, 0.0, 1.0 }, Cs.FlameLengthM, 0.0, 0.35, FLinearColor(0.8f, 0.85f, 1.0f), 15.f, float(Cs.Retro) * (Cs.bSunlit ? 1.f : 0.6f));
	}
	int32 ModulesUsed = 0;
	if (Hq)
	{
		for (const Pan::Hq::Capsule& Cap : Hq->Capsules())
		{
			if (Cap.State != Pan::Hq::CapsuleState::Landed || !CapsuleMesh) continue;
			const V3 P = MoonToHub(Cap.LandAt.X, Cap.LandAt.Y, Cap.LandAt.Z);
			UStaticMeshComponent* C = PoolMesh(CapsulePool, CapsulesUsed, CapsuleMesh);
			C->SetWorldLocationAndRotation(HubToUnreal(P.X, P.Y, GroundUpAt(P.X, P.Y)), HeadingRotation(0.0));
			SetEmissive(C, TEXT("M_Albedo_Tuyere"), 0.f);
		}
		// Modules : construits (coque devenue module), réservés (contour fantôme ambré).
		for (const Pan::Hq::HqSite& Site : Hq->Sites())
		{
			for (const Pan::Hq::ModuleRecord& R : Site.Modules)
			{
				if (R.State == Pan::Hq::ModuleState::Planned) continue;
				const Pan::Hq::SlotDef* Slot = HqData->FindSlot(R.Slot);
				UStaticMesh* Mesh = Slot ? ModuleMesh(R.Module) : nullptr;
				if (!Mesh) continue;
				UStaticMeshComponent* C = PoolMesh(ModulePool, ModulesUsed, Mesh);
				const double E = Slot->EastCm / 100.0, N = Slot->NorthCm / 100.0;
				C->SetWorldLocationAndRotation(HubToUnreal(E, N, GroundUpAt(E, N)), HeadingRotation(Slot->HeadingDeg));
				const bool bGhost = R.State == Pan::Hq::ModuleState::Reserved;
				C->SetCastShadow(!bGhost);
				if (bGhost && GhostMaterial)
				{
					if (!GhostMid)
					{
						GhostMid = UMaterialInstanceDynamic::Create(GhostMaterial, this);
						GhostMid->SetVectorParameterValue(TEXT("Couleur"), FLinearColor(1.0f, 0.6f, 0.15f));
						GhostMid->SetScalarParameterValue(TEXT("Intensite"), 0.6f);
						GhostMid->SetScalarParameterValue(TEXT("Opacite"), 0.35f);
						GhostMid->SetScalarParameterValue(TEXT("FonduAxe"), 0.f);
					}
					if (C->GetMaterial(0) != GhostMid)
					{
						for (int32 I = 0; I < C->GetNumMaterials(); ++I) C->SetMaterial(I, GhostMid);
					}
				}
				else if (!bGhost && C->GetNumOverrideMaterials() > 0)
				{
					C->EmptyOverrideMaterials();
				}
			}
		}
	}
	HidePoolRest(CapsulePool, CapsulesUsed);
	HidePoolRest(ModulePool, ModulesUsed);
	HidePoolRest(PlumePool, PlumesUsed);

	// Auréole de souffle autour du pas de tir.
	if (Halo)
	{
		const Pan::HubArt::HaloDraw* H = Frame->Halos.empty() ? nullptr : &Frame->Halos.front();
		const bool bShow = H && H->State.Strength > 0.0 && H->State.RadiusM > 0.0;
		Halo->SetVisibility(bShow);
		if (bShow)
		{
			const double R = H->State.RadiusM;
			Halo->SetWorldLocationAndRotation(HubToUnreal(PadE, PadN, PadGround), FMatrix(-UpU, NorthU, FVector::CrossProduct(-UpU, NorthU), FVector::ZeroVector).Rotator());
			Halo->DecalSize = FVector(300.0, R * 100.0, R * 100.0);
			Halo->MarkRenderStateDirty();
			if (HaloMid) HaloMid->SetScalarParameterValue(TEXT("Force"), float(H->State.Strength));
		}
	}

	// Sprites : grains opaques éclairés, lueurs additives (traînée, dégazage, point lointain).
	const FVector Cam = GetWorld()->GetFirstPlayerController() && GetWorld()->GetFirstPlayerController()->PlayerCameraManager
		? GetWorld()->GetFirstPlayerController()->PlayerCameraManager->GetCameraLocation() : OriginU;
	TArray<FTransform> GrainT, GlowT;
	GrainT.Reserve(int32(Frame->Sprites.size()));
	for (const Pan::HubArt::Sprite& S : Frame->Sprites)
	{
		const FVector At = HubToUnreal(S.Pos);
		double Radius = S.RadiusM;
		if (Radius < 0.0) Radius = FMath::Max(1.0, (At - Cam).Length() / 100.0 * 0.004);
		const double Scale = FMath::Max(0.002, Radius * 2.0 * FMath::Clamp(S.Alpha, 0.05, 1.0));
		const FTransform T(FRotator::ZeroRotator, At, FVector(Scale));
		if (S.Kind == Pan::HubArt::SpriteKind::Grain || S.Kind == Pan::HubArt::SpriteKind::Packet)
		{
			if (S.bSunlit || S.Kind == Pan::HubArt::SpriteKind::Packet) GrainT.Add(T);
		}
		else if (S.bSunlit || S.Kind == Pan::HubArt::SpriteKind::Vent)
		{
			GlowT.Add(T);
		}
	}
	Grains->ClearInstances();
	Grains->AddInstances(GrainT, false, true);
	Glows->ClearInstances();
	Glows->AddInstances(GlowT, false, true);
	Stats.Sprites = GrainT.Num() + GlowT.Num();
	Stats.RocketsDrawn = FlightsUsed;
}

void APanHubActor::TickAudio(double NowS)
{
	if (!Audio) return;
	APlayerController* PC = GetWorld()->GetFirstPlayerController();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn) return;
	Pan::HubArt::ListenerState L;
	Vec3d M;
	const FVector P = Pawn->GetActorLocation();
	const FVector D = (P - OriginU) / 100.0;
	L.Pos = V3{ FVector::DotProduct(D, EastU), FVector::DotProduct(D, NorthU), FVector::DotProduct(D, UpU) };
	const double Ground = GroundUpAt(L.Pos.X, L.Pos.Y);
	L.bGrounded = L.Pos.Z - Ground < 1.2;  // capsule de 0,9 m sous le centre du personnage
	std::vector<Pan::Audio::SoundCommand> Commands;
	Audio->Tick(NowS, L, Commands);
	if (Commands.empty()) return;
	if (UPanSoundComponent* Sound = Pawn->FindComponentByClass<UPanSoundComponent>())
	{
		Sound->ExecuteExternal(Commands);
	}
	(void)M;
	(void)kSoundSilenceS;
}

void APanHubActor::WireVisorAndMap()
{
	TWeakObjectPtr<APanHubActor> Weak(this);
	if (!bWiredVisor && Hq)
	{
		APlayerController* PC = GetWorld()->GetFirstPlayerController();
		if (APanVisorHUD* Visor = PC ? Cast<APanVisorHUD>(PC->GetHUD()) : nullptr)
		{
			Visor->CompassMarkers = [Weak](std::vector<Pan::Visor::CompassMarkerInput>& Out)
			{
				if (Weak.IsValid() && Weak->Hq) Pan::Visor::AppendHqMarkers(*Weak->Hq, Out);
			};
			Visor->WallPoint = [Weak](Vec3d& Out)
			{
				if (!Weak.IsValid() || !Weak->Hq) return false;
				return Pan::Visor::WallPointOf(*Weak->Hq, Pan::Visor::HomeHqOf(*Weak->Hq, kNoPlayer), Out);
			};
			Visor->LaunchState = [Weak](Pan::Visor::LaunchInput& Out)
			{
				if (!Weak.IsValid() || !Weak->Pad || !Weak->LastView) return false;
				Out = Pan::Visor::LaunchFromPad(*Weak->LastView, *Weak->LaunchBalance, Weak->Pad->Config().Position, Amount(Weak->PriceRawDustPerKg));
				return true;
			};
			bWiredVisor = true;
		}
	}
	if (!bWiredMap)
	{
		if (UPanMapSubsystem* Map = UPanMapSubsystem::Get(GetWorld()))
		{
			Map->AddMarkerProvider([Weak](std::vector<Pan::Map::MapMarker>& Out)
			{
				if (!Weak.IsValid() || !Weak->Hq) return;
				const Pan::Hq::HqAuthority& Q = *Weak->Hq;
				std::vector<Pan::Hq::SalePoint> Points;
				Q.GetSalePoints(Points);
				for (const Pan::Hq::SalePoint& P : Points)
				{
					Pan::Map::MapMarker M;
					M.Kind = P.bHq ? Pan::Map::MarkerKind::Hq : Pan::Map::MarkerKind::Depot;
					M.Where = P.Where;
					M.Id = P.Depot;
					M.Label = P.bHq ? "QG" : "Dépôt avancé";
					Out.push_back(M);
				}
				UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(Weak->GetWorld());
				const int64 Now = Era0 ? Era0->NowMs() : 0;
				for (const Pan::Hq::Capsule& Cap : Q.Capsules())
				{
					if (Cap.State != Pan::Hq::CapsuleState::Descending) continue;
					Pan::Map::MapMarker M;
					M.Kind = Pan::Map::MarkerKind::Capsule;
					M.Where = Cap.LandAt;
					M.Id = Cap.Id;
					const int64 Span = FMath::Max<int64>(1, Cap.LandMs - Cap.DepartMs);
					M.ProgressPermil = int32(FMath::Clamp<int64>((Now - Cap.DepartMs) * 1000 / Span, 0, 1000));
					Out.push_back(M);
				}
				if (Weak->Pad && Weak->LastView)
				{
					for (const Pan::Launch::Flight& F : Weak->LastView->InFlight)
					{
						Pan::Map::MapMarker M;
						M.Kind = Pan::Map::MarkerKind::Rocket;
						M.Where = Weak->Pad->Config().Position;
						M.Id = F.Number;
						const int64 Span = FMath::Max<int64>(1, F.ArrivalMs - F.LaunchMs);
						M.ProgressPermil = int32(FMath::Clamp<int64>((Now - F.LaunchMs) * 1000 / Span, 0, 1000));
						Out.push_back(M);
					}
				}
			});
			bWiredMap = true;
		}
	}
}

bool APanHubActor::GetSlotLocation(const FString& SlotKey, FVector& Out) const
{
	if (!HqData) return false;
	const FTCHARToUTF8 Key(*SlotKey);
	const uint32 Id = KeyToId(Key.Get());
	double E = 0.0, N = 0.0;
	if (const Pan::Hq::SlotDef* Slot = HqData->FindSlot(Id))
	{
		E = Slot->EastCm / 100.0; N = Slot->NorthCm / 100.0;
	}
	else
	{
		bool bFound = false;
		for (const Pan::Hq::PadDef& P : HqData->Pads)
		{
			if (P.Id == Id) { E = P.EastCm / 100.0; N = P.NorthCm / 100.0; bFound = true; break; }
		}
		if (!bFound) return false;
	}
	Out = HubToUnreal(E, N, GroundUpAt(E, N));
	return true;
}

void APanHubActor::BenchFillSilo(int64 G)
{
	if (Depot.IsValid() && Depot->GetMutableCore() && G > 0)
	{
		Depot->GetMutableCore()->ReturnStock(MassG(G));
		UE_LOG(LogPanHub, Display, TEXT("Banc : %lld g versés au silo (stock %lld g)."), (long long)G, (long long)Depot->GetCore()->StockG());
	}
}
