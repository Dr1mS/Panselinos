// Pansélinos - PROVISOIRE (fil POC, 2026-12-05) : premier geste de nettoyage en coop.
// Chemin d'un passage (contrats E0-0, PanCleaning.h) : le client découpe le geste en CleanStroke,
// l'envoie à l'hôte (APanPlayerController::ServerCleanStroke) ; l'hôte l'applique avec les limites
// du joueur, puis diffuse le passage accepté (ReplicatedStroke) que chaque client rejoue dans le
// même ordre. L'état est celui du lot E0-1 (Pan::Cleanliness::CleanlinessAuthority) ; les lots
// E0-3 / E0-10 remplaceront le reste de cette colle (réserve, contrôles, arrivée d'un joueur).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PanCleaningNet.generated.h"

namespace Pan::Cleanliness { class CleanlinessAuthority; }
class UTexture2D;

/** Passage d'outil sur le réseau (CleanStroke + limites + ordre de l'hôte). */
USTRUCT()
struct FPanNetStroke
{
	GENERATED_BODY()

	UPROPERTY() FVector From = FVector::ZeroVector; // lune-fixe, m (doubles)
	UPROPERTY() FVector To = FVector::ZeroVector;
	UPROPERTY() FVector Up = FVector::ZeroVector;
	UPROPERTY() int32 WidthMm = 0;
	UPROPERTY() int32 Tool = 0;
	UPROPERTY() int32 Player = 0;
	UPROPERTY() int32 Seq = 0;
	UPROPERTY() int64 TimeMs = 0;
	UPROPERTY() int32 DurationMs = 0;
	UPROPERTY() int64 HostOrder = 0;
	UPROPERTY() int64 LimitDustG = 0;
	UPROPERTY() int32 LimitWidthMm = 0;
	UPROPERTY() int32 LimitHeadSpeedMmPerS = 0;
};

/**
 * Propreté partagée de la partie (provisoire) : une copie de l'état sur chaque machine, l'hôte fait
 * autorité. Affiche aussi le masque autour du joueur local : fenêtre de 64 × 64 m à 4 cm, écrite
 * dans la texture /Game/Regolith/T_CleanMask que lit le matériau régolithe (MPC_Lune.CleanMask*).
 */
UCLASS(NotPlaceable)
class PANSELINOSPOC_API APanCleaningNet : public AActor
{
	GENERATED_BODY()

public:
	APanCleaningNet();
	virtual ~APanCleaningNet() override;

	static APanCleaningNet* Get(const UWorld* World);

	/** Hôte : applique un passage reçu d'un joueur. Renvoie l'aire nettoyée (cm²) et la poussière (g). */
	bool HostApply(FPanNetStroke Stroke, int64& OutCleanedCm2, int64& OutDustG, int32& OutRefusal);

	virtual void Tick(float DeltaSeconds) override;

	/** Hôte : instantané de tout l'état pour un joueur qui arrive (tuiles compressées en RLE). */
	void HostSendSnapshot(class APanPlayerController* To);
	/** Client : une tuile de l'instantané, puis la fin (ordre de l'hôte au moment de l'instantané). */
	void ClientReceiveTile(const TArray<uint8>& Rle);
	void ClientSnapshotDone(int64 SnapshotOrder, int64 InTotalCleanedCm2);

	/** Totaux de la partie, vus par cette machine. */
	int64 GetTotalCleanedCm2() const { return TotalCleanedCm2; }
	uint64 GetStateHash() const;

protected:
	virtual void BeginPlay() override;

private:
	UFUNCTION(NetMulticast, Reliable)
	void MulticastStroke(const FPanNetStroke& Stroke);

	void Apply(const FPanNetStroke& Stroke, int64& OutCleanedCm2, int64& OutDustG, int32& OutRefusal);
	void UpdateDisplay(bool bForce);

	void UpdateResidency();

	TSharedPtr<Pan::Cleanliness::CleanlinessAuthority> State; // partagé : le type est incomplet ici (en-tête C++ pur)
	double ResidencyTimer = 1.0;
	int64 NextHostOrder = 1;
	// Client : passages reçus avant la fin de l'instantané, rejoués ensuite dans l'ordre de l'hôte.
	bool bSnapshotReady = false;
	int64 SnapshotOrder = 0;
	TArray<FPanNetStroke> Queued;
	int64 TotalCleanedCm2 = 0;
	uint32 Revision = 0;
	uint32 DisplayedRevision = 0;
	double DisplayTimer = 0.0;

	// Fenêtre d'affichage (repère lune-fixe, m).
	FVector WindowCenter = FVector::ZeroVector;
	bool bWindowValid = false;
	TArray<uint8> WindowTexels;

	UPROPERTY(Transient) TObjectPtr<UTexture2D> MaskTexture;
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> MoonParameters;
	UPROPERTY(Transient) TObjectPtr<class ACesiumGeoreference> Georeference;
};
