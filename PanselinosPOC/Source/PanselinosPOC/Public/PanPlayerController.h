#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Cleaning/PanCleaningNet.h"

class APanDepotActor;
#include "PanPlayerController.generated.h"

class ACesiumGeoreference;
class AMoonRover;

UENUM()
enum class EPanMode : uint8
{
	Foot,
	Rover,
	Flyer
};

/**
 * Contrôleur de la balade : lit le clavier et la souris (ZQSD et WASD), les passe au véhicule
 * piloté, et change de mode avec 1 / 2 / 3 (aussi & é " sur clavier AZERTY, et F1 à F3).
 * R ramène au site d'Apollo 11. Échap quitte.
 */
UCLASS()
class PANSELINOSPOC_API APanPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APanPlayerController();

	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;

	EPanMode GetMode() const { return Mode; }
	ACesiumGeoreference* GetGeoreference() const { return Georeference; }

	/** Change de mode à l'endroit où se trouve le joueur. */
	void SwitchTo(EPanMode NewMode);

	/** Replace le joueur au-dessus du site d'Apollo 11, en vol. */
	void ResetToSite();

	/**
	 * Téléporte le joueur à pied en (latitude, longitude), avec la porte d'apparition (il attend le
	 * sol fin). Pour les bancs (-PanNet) ; le cap est l'est local.
	 */
	void TeleportOnFoot(double LatDeg, double LonDeg);

	/** Le pion piloté vient de changer (possession reçue) : applique le cap mémorisé. */
	virtual void AcknowledgePossession(APawn* P) override;

	// --- Premier geste de nettoyage (PROVISOIRE, remplacé par les lots E0-3 et E0-10) ---
	/** Outil choisi (index dans kGddEra0Tools, T pour changer). */
	int32 GetToolIndex() const { return ToolIndex; }
	int64 GetDustG() const { return DustG; }
	int64 GetMyCleanedCm2() const { return MyCleanedCm2; }
	int32 GetLastRefusal() const { return LastRefusal; }
	bool IsCleaning() const { return bCleaning; }
	/** Banc : nettoie sans souris, tête d'outil 1,5 m devant le joueur. */
	bool bBenchClean = false;

private:
	bool AnyJustPressed(std::initializer_list<FKey> Keys) const;
	bool AnyDown(std::initializer_list<FKey> Keys) const;
	/** Point d'apparition calculé sur la machine qui pilote (elle seule a le sol fin sous le joueur). */
	bool ComputeSpawn(EPanMode NewMode, const FVector& Near, const FVector& Heading, FVector& OutLocation, FRotator& OutRotation) const;

	/** Apparition et possession par l'hôte, au point fourni par le client. */
	UFUNCTION(Server, Reliable)
	void ServerSpawnAndPossess(EPanMode NewMode, FVector Location, FRotator Rotation);
	void SpawnAndPossess(EPanMode NewMode, const FVector& Location, const FRotator& Rotation);

	/** Geste de nettoyage : tête d'outil au sol devant le joueur, passages envoyés à l'hôte. */
	void TickCleaning(float DeltaTime);

	UFUNCTION(Server, Reliable)
	void ServerCleanStroke(FPanNetStroke Stroke);

	/** Hôte : « vider ma réserve » au dépôt (E0-3). */
	UFUNCTION(Server, Reliable)
	void ServerUnload(APanDepotActor* Depot, int32 Seq);

	UFUNCTION(Client, Reliable)
	void ClientReserve(int64 ReserveG, bool bUnloaded);

	UFUNCTION(Client, Reliable)
	void ClientCleanResult(int64 CleanedTotalCm2, int64 ReserveG, int32 Refusal, int64 StrokeCleanedCm2, int64 StrokeDustG, int32 Flags);

	void CycleTool();
	void TickSlice();
	bool bSliceWired = false;
	bool bVisorWired = false;

	/** P.É.N.É.L.O.P.E. (E0-6) sur la machine du joueur. */
	UPROPERTY(VisibleAnywhere, Category = "Récit") TObjectPtr<class UPanNarrativeComponent> Narrative;
	/** Composant d'outils déjà branché (routeurs, bus, économie). */
	UPROPERTY(Transient) TObjectPtr<class UPanCleaningToolComponent> WiredTools;

public:
	/** Arrivée d'un joueur : l'hôte lui envoie l'état de propreté de la partie (provisoire, E0-10). */
	UFUNCTION(Server, Reliable)
	void ServerRequestCleanSnapshot();
	UFUNCTION(Client, Reliable)
	void ClientCleanTile(const TArray<uint8>& Rle);
	UFUNCTION(Client, Reliable)
	void ClientCleanSnapshotDone(int64 SnapshotOrder, int64 TotalCleanedCm2);
private:

	int32 ToolIndex = 2;
	bool bCleaning = false;
	int64 DustG = 0;          // réserve (tenue par l'hôte, recopiée chez le client)
	int64 MyCleanedCm2 = 0;   // aire nettoyée par ce joueur
	int32 LastRefusal = 0;
	bool bRequestedCleanSnapshot = false;

	/** Cap à appliquer au prochain pion reçu. */
	FVector PendingHeading = FVector::ZeroVector;

	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;
	UPROPERTY(Transient) TObjectPtr<AMoonRover> ParkedRover;

	/** Multiplicateur du déplacement de la souris ; réglable par -PanMouse=<valeur>. */
	double MouseScale = 15.0;

	EPanMode Mode = EPanMode::Flyer;
	bool bAutoLanded = false;
	double LoadStableTime = 0.0;
};
