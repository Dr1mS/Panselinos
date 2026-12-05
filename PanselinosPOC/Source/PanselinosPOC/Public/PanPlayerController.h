#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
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

private:
	bool AnyJustPressed(std::initializer_list<FKey> Keys) const;
	bool AnyDown(std::initializer_list<FKey> Keys) const;
	/** Point d'apparition calculé sur la machine qui pilote (elle seule a le sol fin sous le joueur). */
	bool ComputeSpawn(EPanMode NewMode, const FVector& Near, const FVector& Heading, FVector& OutLocation, FRotator& OutRotation) const;

	/** Apparition et possession par l'hôte, au point fourni par le client. */
	UFUNCTION(Server, Reliable)
	void ServerSpawnAndPossess(EPanMode NewMode, FVector Location, FRotator Rotation);
	void SpawnAndPossess(EPanMode NewMode, const FVector& Location, const FRotator& Rotation);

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
