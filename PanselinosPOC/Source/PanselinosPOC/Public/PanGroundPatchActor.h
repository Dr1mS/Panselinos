#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Tasks/Task.h"
#include "GroundPatch/PanGroundPatch.h"
#include "GroundDetail/PanPebbles.h"
#include "PanGroundPatchActor.generated.h"

class ACesiumGeoreference;
class ACesium3DTileset;
class UProceduralMeshComponent;
class UHierarchicalInstancedStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UMaterialParameterCollection;

/**
 * Patch de sol local autour du joueur (étude « sol beau à hauteur de joueur », approche C).
 *
 * Le cœur de génération (lot B, PanGround::BuildGroundPatch) tourne en tâche de fond ; cet acteur
 * fournit la hauteur brute, construit le maillage et les collisions, pose les blocs, et masque le
 * terrain Cesium sous le patch (enfoncement par le matériau, collisions Cesium ignorées).
 *
 * Hauteur brute : pour l'instant échantillonnée sur les tuiles Cesium chargées (grille de 8 m),
 * donc PAS identique d'une machine à l'autre. Le MNT brut (NAC 2 m, SLDEM 59 m) la remplacera.
 */
UCLASS()
class PANSELINOSPOC_API APanGroundPatchActor : public AActor
{
	GENERATED_BODY()

public:
	APanGroundPatchActor();

	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	/** Graine de la partie (identique pour tous les joueurs). */
	UPROPERTY(EditAnywhere, Category = "Patch") int64 Seed = 1969;
	/** Le patch est reconstruit quand le joueur s'éloigne de plus de cette distance du centre (m). */
	UPROPERTY(EditAnywhere, Category = "Patch") double RebuildDistanceM = 128.0;
	/** Au-delà de cette hauteur au-dessus du sol, pas de patch (m). */
	UPROPERTY(EditAnywhere, Category = "Patch") double MaxAltitudeM = 1500.0;
	/** Pas du maillage affiché (multiple de 0,5 m) et du maillage de collision. */
	UPROPERTY(EditAnywhere, Category = "Patch") double RenderStepM = 1.0;
	UPROPERTY(EditAnywhere, Category = "Patch") double CollisionStepM = 2.0;

	/** Dernier temps de génération, ms (pour le HUD et les mesures). */
	double GetLastBuildMs() const { return LastBuildMs; }
	bool HasPatch() const { return bHasPatch; }

private:
	struct FPending
	{
		PanGround::PanPatchResult Result;
		FVector CenterUnreal = FVector::ZeroVector;
		double SampleMs = 0.0;
		double StartTime = 0.0;
		double RawAtCenterM = 0.0;
		double DemOffsetM = 0.0;
		bool bUsedDem = false;
	};

	void StartBuild(const FVector& PawnLocation);
	/** Sol proche (PR 17) : blocs fracturés (12 maillages) et cailloux semés autour du joueur. */
	void LoadRockMeshes();
	void UpdatePebbles(const FVector& PawnFeet);
	void ApplyPebbles(const std::vector<Pan::GroundDetail::PebbleInstance>& Pebbles);
	void ApplyResult(FPending& Pending);
	void SetCesiumSuppressed(bool bSuppressed);
	void UpdateMaterialParameters();
	FVector EcefToUnreal(const double P[3]) const;

	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;
	UPROPERTY(Transient) TObjectPtr<ACesium3DTileset> Tileset;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> Material;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> MoonParameters;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UProceduralMeshComponent>> Meshes;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UHierarchicalInstancedStaticMeshComponent> Rocks;
	/** Sol proche (PR 17) : un HISM par maillage de bloc (collision) et par maillage de caillou (sans). */
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UHierarchicalInstancedStaticMeshComponent>> BlocVariants;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UInstancedStaticMeshComponent>> PebbleVariants;
	TArray<double> BlocHeightM, PebbleHeightM;   // hauteur des maillages (diamètre 1)
	bool bRockMeshesTried = false;
	bool bHasRockMeshes = false;
	/** Patch affiché et son repère (cm Unreal par m) pour semer les cailloux. */
	TSharedPtr<FPending> ShownPatch;
	FVector PatchO = FVector::ZeroVector, PatchE = FVector::ZeroVector, PatchN = FVector::ZeroVector, PatchU = FVector::ZeroVector;
	FVector LastPebbleFeet = FVector(1e30);
	TSharedPtr<FPending> PebblePatchUsed;
	UE::Tasks::TTask<TSharedPtr<std::vector<Pan::GroundDetail::PebbleInstance>>> PebbleTask;
	bool bPebbleBuilding = false;

	UE::Tasks::TTask<TSharedPtr<FPending>> Task;
	/** MNT local (NAC 2 m d'Apollo 11) s'il est présent dans data/dem/ ; sinon hauteur lue sur Cesium. */
	TSharedPtr<const class FPanDem> Dem;
	bool bDemTried = false;
	bool bBuilding = false;
	bool bHasPatch = false;
	/** Hauteur du sol sous le dernier patch, gardée après son retrait (évite de le reconstruire puis
	 *  le retirer en boucle quand la caméra vole au-dessus de MaxAltitudeM). */
	double LastGroundM = 0.0;
	bool bKnowGround = false;
	bool bCesiumSuppressed = false;
	int32 ActiveMesh = 0;
	/** Maillage construit dont la collision cuit encore (-1 : aucun). */
	int32 PendingMesh = -1;
	double PendingTime = 0.0;
	FVector PendingCenter = FVector::ZeroVector;
	void FinishSwap();
	FVector PatchCenter = FVector::ZeroVector;
	double LastBuildMs = 0.0;
	double SuppressRefreshTimer = 0.0;
	double LoadStableTime = 0.0;
};
