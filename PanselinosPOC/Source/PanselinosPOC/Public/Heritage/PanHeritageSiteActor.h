// Pansélinos - lot E0-8 : colle Unreal de la Base Tranquillité.
// Mince par règle du découpage : tout le calcul est dans les cœurs C++17 purs
// (PanHeritageCatalog, PanHeritageScan, PanHeritageGround), testés hors moteur.
// Compilée seulement à l'intégration par le fil POC (voir tools/heritage/INTEGRATION.md).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "Heritage/PanHeritageCatalog.h"
#include "Heritage/PanHeritageScan.h"

#include <functional>
#include <memory>

#include "PanHeritageSiteActor.generated.h"

class ACesiumGeoreference;
class UStaticMesh;
class UStaticMeshComponent;

namespace PanGround { struct PanGroundParams; }

/**
 * Site patrimonial d'Apollo 11 dans la carte :
 * - pose au sol des formes de remplacement de chaque objet (en attendant les modèles NASA,
 *   voir art/heritage/manifest.json), à leur position réelle ou estimée ;
 * - balise le périmètre (75 m, limite des artefacts recommandée par la NASA) par des piquets ;
 * - convertit Unreal <-> lune-fixe pour les cœurs (repère « ECEF » de la georeference Cesium) ;
 * - trouve l'objet visé pour un scan, et transmet le scan à l'hôte ;
 * - émet « site_proche » / « site_quitte » pour le joueur local.
 * Un seul acteur par carte. Il ne touche ni au déplacement, ni au réseau (E0-10), ni à l'économie (E0-4).
 */
UCLASS()
class PANSELINOSPOC_API APanHeritageSiteActor : public AActor
{
	GENERATED_BODY()

public:
	APanHeritageSiteActor();

	/** Formes simples à la place des modèles 3D (désactiver une fois les modèles importés). */
	UPROPERTY(EditAnywhere, Category = "Patrimoine")
	bool bSpawnPlaceholders = true;

	/** Piquets sur le bord des zones interdites. */
	UPROPERTY(EditAnywhere, Category = "Patrimoine")
	bool bSpawnPerimeterBeacons = true;

	/** Écart entre deux piquets du périmètre, en m (Proposition). */
	UPROPERTY(EditAnywhere, Category = "Patrimoine", meta = (ClampMin = "2"))
	float BeaconSpacingM = 15.f;

	/** Hauteur des piquets, en m (Proposition). */
	UPROPERTY(EditAnywhere, Category = "Patrimoine", meta = (ClampMin = "0.2"))
	float BeaconHeightM = 1.2f;

	/** Joueur local (identifiant stable attribué par l'hôte, E0-10) pour les événements de proximité. */
	UPROPERTY(EditAnywhere, Category = "Patrimoine")
	int32 LocalPlayerId = 1;

	/** Catalogue chargé au démarrage (positions sourcées, zones, textes par clé). */
	const Pan::Heritage::HeritageCatalog& GetCatalog() const { return *Catalog; }
	/** Faux tant que BeginPlay n'a pas chargé le catalogue (client qui arrive : l'acteur peut tiquer après le contrôleur). */
	bool HasCatalog() const { return Catalog != nullptr; }

	/** Branche le bus d'événements (E0-12) : sans lui, aucun événement n'est émis. */
	void SetEventSink(Pan::Contracts::IGameEventSink* InSink);

	/** Sur l'hôte seulement : branche l'économie (E0-4) pour accepter les scans. */
	void BindHostServices(Pan::Contracts::IEconomyAuthority& Economy, std::function<Pan::Contracts::CommandId()> NextHostTxId);

	/** Sur l'hôte : traite un scan reçu d'un joueur (transporté par E0-10). */
	Pan::Heritage::ScanOutcome HostRequestScan(const Pan::Heritage::ScanRequest& Request);

	/** Objet scannable le plus proche de l'axe de visée (cône de MaxAngleDeg), à portée de scan. NAME_None sinon. */
	UFUNCTION(BlueprintCallable, Category = "Patrimoine")
	FName FindScanTarget(const FVector& ViewLocation, const FVector& ViewDirection, float MaxAngleDeg = 5.f) const;

	/** Emplacement au sol d'un objet (après BeginPlay). */
	UFUNCTION(BlueprintCallable, Category = "Patrimoine")
	bool GetObjectLocation(FName ObjectKey, FVector& OutLocation) const;

	/** Vrai si l'emplacement est dans une zone où les outils se coupent. */
	UFUNCTION(BlueprintCallable, Category = "Patrimoine")
	bool IsForbiddenAt(const FVector& Location) const;

	/** Unreal (cm) -> lune-fixe (m), et inverse. */
	Pan::Contracts::Vec3d ToMoonFixed(const FVector& Location) const;
	FVector FromMoonFixed(const Pan::Contracts::Vec3d& Where) const;

	/** Pour le patch de sol (E0-12) : densités nulles de cratères et de blocs sous les objets. */
	static void ApplyToGroundParams(PanGround::PanGroundParams& InOut);

	virtual void Tick(float DeltaSeconds) override;

	/** Intégration POC : pose différée des objets, une fois le sol fin chargé sous le site. */
	void PlaceObjectsWhenGroundReady(float DeltaSeconds);
	bool bObjectsPlaced = false;
	float PlaceWaitS = 0.f;

protected:
	virtual void BeginPlay() override;

private:
	bool PlaceOnGround(double LatDeg, double LonDeg, FVector& OutLocation, FVector& OutEast, FVector& OutNorth, FVector& OutUp) const;
	void SpawnObjectPlaceholders(const Pan::Heritage::ObjectInfo& Object, const FVector& Base, const FVector& East, const FVector& North, const FVector& Up);
	void SpawnPerimeter();
	UStaticMeshComponent* AddMesh(UStaticMesh* Mesh, const FTransform& Transform);

	std::unique_ptr<Pan::Heritage::HeritageCatalog> Catalog;
	std::unique_ptr<Pan::Heritage::SiteProximityTracker> Proximity;
	std::unique_ptr<Pan::Heritage::HeritageScanAuthority> ScanAuthority;
	Pan::Contracts::IGameEventSink* EventSink = nullptr;

	UPROPERTY(Transient)
	TObjectPtr<ACesiumGeoreference> Georeference;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> SpawnedMeshes;

	TMap<FName, FVector> PlacedLocations;
	double ElapsedMs = 0.0;
};
