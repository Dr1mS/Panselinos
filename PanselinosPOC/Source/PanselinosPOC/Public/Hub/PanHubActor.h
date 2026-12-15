// Pansélinos - Hub de l'ère 0 dans Unreal (intégration PC, vague 3 du hub)
//
// Colle des lots du hub, sans logique de jeu propre : tout se décide dans les cœurs C++ purs.
//   - E0-18 QG évolutif (Pan::Hq::HqAuthority) : fondé au dépôt du QG, capsules à chaque achat
//     d'outil, modules posés sur du sol nettoyé ;
//   - E0-16 fusée et silo (Pan::Launch::LaunchPad) : le dépôt passe en mode silo, la fusée part
//     pleine et l'équipe est payée à l'arrivée sur Terre ;
//   - E0-21 art et son (Pan::HubArt::HubArtScene, HubAudio) : maillages /Game/Hub (importés par
//     tools/hubart/hubart_integrate.py), panache, éjectas, auréole, capsules, sons par le sol ;
//   - E0-20 visière (boussole, mur d'équipement, livraison) et E0-19 carte (repères) : branchées
//     par les fournisseurs que ces lots ont prévus.
//
// Tenu par l'hôte (et en solo). Sur un client, seuls les éléments fixes du QG (pas de tir, trémie,
// silo, capsule de l'équipe) sont posés : la réplication du QG et du pas de tir (WriteSnapshot,
// PadView) reste à faire avec la coop (E0-10), comme la sauvegarde.
//
// Repère du hub : plan tangent au dépôt du QG (est, nord, haut), le même qu'E0-18 et E0-21.
// Créé par UPanEra0Subsystem quand la carte a un dépôt ; -PanSansHub pour s'en passer.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include <cstdint>
#include <memory>
#include <vector>

#include "PanHubActor.generated.h"

class ACesiumGeoreference;
class APanDepotActor;
class UDecalComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMesh;
class UStaticMeshComponent;

namespace Pan::Hq { class HqAuthority; struct HqData; struct HqEvent; }
namespace Pan::Launch { class LaunchPad; struct LaunchBalance; struct PadView; }
namespace Pan::HubArt { class HubArtScene; class HubAudio; struct HubArtSettings; struct HubArtFrame; struct V3; }

/** Compteurs lus par le banc du hub (scénario H). */
struct FPanHubStats
{
	bool bReady = false;
	int32 Stage = 0;              // HqStage du QG
	int32 PadPhase = 0;           // Launch::PadPhase
	int64 SiloG = 0;
	int64 LoadedG = 0;
	int64 PayloadG = 0;
	int32 FlightsLaunched = 0;
	int32 FlightsPaid = 0;
	int64 CreditsEarned = 0;
	int32 CapsulesDescending = 0;
	int32 CapsulesLanded = 0;
	int32 ModulesBuilt = 0;
	int32 ModulesReserved = 0;
	int32 Sprites = 0;
	int32 RocketsDrawn = 0;
};

/** Une pièce fixe du QG, posée sur le sol dans le repère du hub. */
struct FPanHubPiece
{
	UStaticMeshComponent* Comp = nullptr;  // possédé par l'acteur (OwnedComponents)
	double EastM = 0.0;
	double NorthM = 0.0;
	double HeadingDeg = 0.0;
	double UpOffsetM = 0.0;
	FVector Scale = FVector::OneVector;
	bool bGrounded = false;
};

UCLASS(NotPlaceable)
class PANSELINOSPOC_API APanHubActor : public AActor
{
	GENERATED_BODY()

public:
	APanHubActor();
	APanHubActor(FVTableHelper& Helper);
	virtual ~APanHubActor() override;

	static APanHubActor* Get(const UWorld* World);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	/** Clé du QG fondé au dépôt (Data/Hq/qg_ere0.json, champ « qg »). */
	UPROPERTY(EditAnywhere, Category = "Hub") FString DepotKey = TEXT("depot_tranquillite");
	/** Dossier des maillages importés par tools/hubart/hubart_integrate.py. */
	UPROPERTY(EditAnywhere, Category = "Hub") FString AssetRoot = TEXT("/Game/Hub");
	/** Curseurs d'écart au réel du créateur de partie (GDD §6) : traînée (0 = réelle, 1 = 12 s). */
	UPROPERTY(EditAnywhere, Category = "Hub") float TrailSlider = 1.0f;
	/** Poussière soulevée plus visible (0 = réel). */
	UPROPERTY(EditAnywhere, Category = "Hub") float DustSlider = 0.0f;

	bool IsReady() const { return bReady; }
	const Pan::Hq::HqAuthority* GetHq() const { return Hq.get(); }
	const Pan::Launch::LaunchPad* GetPad() const { return Pad.get(); }
	FPanHubStats GetStats() const { return Stats; }

	/** Position Unreal (au sol) d'un emplacement ou d'une aire du QG (clé de qg_ere0.json). */
	bool GetSlotLocation(const FString& SlotKey, FVector& Out) const;
	/** Point du repère du hub (m : est, nord, haut) en position Unreal. */
	FVector HubToUnreal(double EastM, double NorthM, double UpM) const;
	FVector GetUpVector() const { return UpU; }
	FVector GetNorthVector() const { return NorthU; }

	// ---- Banc (scénario H) ----
	/** Verse G grammes au silo, comme des vidages (hôte). */
	void BenchFillSilo(int64 G);
	/** Banc : position (m, repère du hub) de la première fusée en vol / capsule en descente visibles. */
	bool GetFlightPosM(FVector& Out) const { Out = FlightPosM; return bFlightVisible; }
	bool GetCapsulePosM(FVector& Out) const { Out = CapsulePosM; return bCapsuleVisible; }

private:
	struct FHqSink;
	struct FBusSink;

	bool TryInit();
	void InitVisuals();
	void TickHost(int64 NowMs);
	void TickVisuals(int64 NowMs);
	void TickAudio(double NowS);
	void WireVisorAndMap();
	void OnHqEvent(const Pan::Hq::HqEvent& Event);
	void OnGameEvent(uint16 Type, uint32 Player, int64 TimeMs, int64 Value, uint64 Ref, bool bHasWhere, double X, double Y, double Z);

	// Repère
	Pan::HubArt::V3 MoonToHub(double X, double Y, double Z) const;
	FVector HubToUnreal(const Pan::HubArt::V3& P) const;
	FRotator HeadingRotation(double HeadingDeg) const;
	FRotator AxisRotation(const Pan::HubArt::V3& Axis) const;
	double GroundUpAt(double EastM, double NorthM) const;
	double SunElevationDeg() const;
	Pan::HubArt::V3 EarthDirHub(bool& bAbove) const;
	double DirtAroundPad() const;

	// Dessin
	UStaticMesh* LoadMesh(const TCHAR* Name);
	UStaticMeshComponent* NewMeshComponent(UStaticMesh* Mesh, FName Name);
	UStaticMeshComponent* PlaceStatic(UStaticMesh* Mesh, double EastM, double NorthM, double HeadingDeg, double UpOffsetM = 0.0, FVector Scale = FVector::OneVector);
	void SetEmissive(UStaticMeshComponent* Comp, FName Slot, float Intensity, float Fill = 1.f);
	UStaticMeshComponent* PoolMesh(TArray<TObjectPtr<UStaticMeshComponent>>& Pool, int32& Used, UStaticMesh* Mesh);
	void HidePoolRest(TArray<TObjectPtr<UStaticMeshComponent>>& Pool, int32 Used);
	UStaticMesh* RocketMesh(uint32 RocketId);
	UStaticMesh* ModuleMesh(uint32 ModuleKey);

	TWeakObjectPtr<ACesiumGeoreference> Georeference;
	TWeakObjectPtr<APanDepotActor> Depot;
	bool bReady = false;
	bool bAuthority = false;
	bool bWiredVisor = false;
	bool bWiredMap = false;
	double InitWaitS = 0.0;
	double GroundRetraceS = 0.0;
	int32 GroundRetraces = 0;

	// Repère du hub
	double OriginMoon[3] = { 0, 0, 0 };
	double EastMoon[3] = { 1, 0, 0 };
	double NorthMoon[3] = { 0, 1, 0 };
	double UpMoon[3] = { 0, 0, 1 };
	FVector OriginU = FVector::ZeroVector;
	FVector EastU = FVector::XAxisVector;
	FVector NorthU = FVector::YAxisVector;
	FVector UpU = FVector::ZAxisVector;

	// Cœurs
	std::unique_ptr<Pan::Hq::HqData> HqData;
	std::unique_ptr<Pan::Hq::HqAuthority> Hq;
	std::unique_ptr<Pan::Launch::LaunchBalance> LaunchBalance;
	std::unique_ptr<Pan::Launch::LaunchPad> Pad;
	std::unique_ptr<Pan::Launch::PadView> LastView;
	std::unique_ptr<Pan::HubArt::HubArtSettings> ArtSettings;
	std::unique_ptr<Pan::HubArt::HubArtScene> Scene;
	std::unique_ptr<Pan::HubArt::HubAudio> Audio;
	std::unique_ptr<Pan::HubArt::HubArtFrame> Frame;
	TSharedPtr<FHqSink> HqSink;
	TSharedPtr<FBusSink> BusSink;
	uint32 HqIdValue = 0;
	int32 LastPhase = -1;
	uint32 LastFlightsLaunched = 0;
	bool bConveyorOn = false;
	double ConveyorTravelM = 0.0;
	int64 PriceRawDustPerKg = 0;
	FPanHubStats Stats;
	FVector FlightPosM = FVector::ZeroVector;
	FVector CapsulePosM = FVector::ZeroVector;
	bool bFlightVisible = false;
	bool bCapsuleVisible = false;

	// Pièces fixes (posées sur le sol, re-tracées tant que les tuiles fines arrivent)
	TArray<FPanHubPiece> Pieces;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> RocketOnPad;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> Erector;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> PadMesh;
	UPROPERTY(Transient) TObjectPtr<UStaticMeshComponent> SiloMesh;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> FlightPool;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> CapsulePool;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ModulePool;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> PlumePool;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> LightPool;
	UPROPERTY(Transient) TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Grains;
	UPROPERTY(Transient) TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Glows;
	UPROPERTY(Transient) TObjectPtr<UDecalComponent> Halo;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> HaloMid;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> AdditiveMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> GhostMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> GhostMid;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UStaticMesh>> Meshes;
};
