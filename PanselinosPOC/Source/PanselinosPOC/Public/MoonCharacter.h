#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Interfaces/MovementBaseInterface.h"
#include "PanDrivable.h"
#include "MoonCharacter.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class USpotLightComponent;
class URadialGravityComponent;

/**
 * Character Movement du POC en réseau (architecture validée le 2026-12-05) :
 * - position décidée par le client (l'hôte n'a pas le sol sous un joueur éloigné) ;
 * - pas d'extrapolation sur les personnages distants : ils suivent les positions reçues, lissées,
 *   sans tomber quand la machine n'a pas le sol sous eux.
 */
class UPanCleaningToolComponent;
class UPanSoundComponent;

UCLASS()
class PANSELINOSPOC_API UPanCharacterMovement : public UCharacterMovementComponent
{
	GENERATED_BODY()

public:
	UPanCharacterMovement();

	/**
	 * Pas de mise à jour forcée par l'hôte quand le client se tait (attente du sol, chargement) :
	 * l'hôte simulerait une chute sur un sol qu'il n'a pas, et avancerait son horloge de mouvement,
	 * ce qui lui fait ensuite rejeter toutes les positions du client (« TimeStamp expired »).
	 */
	virtual bool ForcePositionUpdate(float DeltaTime) override { return false; }

	// Diagnostic (R6) : corrections de position reçues de l'hôte, journalisées.
	virtual void ClientAdjustPosition_Implementation(float TimeStamp, FVector NewLoc, FVector NewVel, FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode, TOptional<FRotator> OptionalRotation = TOptional<FRotator>()) override;
	virtual void ClientVeryShortAdjustPosition_Implementation(float TimeStamp, FVector NewLoc, FMovementBaseInterfaceData* NewMovementBaseInterfaceData, FName NewBaseBoneName, bool bHasBase, bool bBaseRelativePosition, uint8 ServerMovementMode) override;

protected:
	virtual void SimulateMovement(float DeltaTime) override;
};

/** Personnage à pied : gravité radiale vers le centre de la Lune, vue à la première personne. */
UCLASS()
class PANSELINOSPOC_API AMoonCharacter : public ACharacter, public IPanDrivable
{
	GENERATED_BODY()

public:
	AMoonCharacter(const FObjectInitializer& ObjectInitializer);

	virtual void Tick(float DeltaSeconds) override;
	virtual void SetBase(UPrimitiveComponent* NewBase, const FName BoneName = NAME_None, bool bNotifyActor = true) override;
	virtual void SetBase(FMovementBaseInterfaceData* MovementBaseInterfaceData, const FName BoneName = NAME_None, bool bNotifyActor = true) override;

	UFUNCTION(BlueprintPure, Category = "Gravité")
	URadialGravityComponent* GetRadialGravity() const { return RadialGravity; }

	// IPanDrivable
	virtual void PanApplyInput(const FPanInput& Input, float DeltaTime) override;
	virtual FString PanModeName() const override { return TEXT("À pied"); }
	virtual FVector PanHeading() const override;
	virtual void PanSetHeading(const FVector& InHeading) override;

	/**
	 * Porte d'apparition : le personnage reste figé tant que le terrain fin n'est pas chargé sous
	 * lui (tracé vers le bas qui touche, et chargement Cesium stable 1 s). À appeler après une
	 * apparition ou une téléportation. Agit seulement sur la machine qui pilote.
	 */
	void HoldUntilGround();
	bool IsWaitingForGround() const { return bWaitingForGround; }
	/** Secondes passées à attendre le sol à la dernière apparition. */
	double GetLastGroundWaitSeconds() const { return LastGroundWait; }

	/** Vitesses de marche et de course, cm/s. */
	UPROPERTY(EditAnywhere, Category = "Déplacement")
	float WalkSpeed = 350.f;

	UPROPERTY(EditAnywhere, Category = "Déplacement")
	float SprintSpeed = 900.f;

	/** Sensibilité de la souris, degrés par unité de déplacement. */
	UPROPERTY(EditAnywhere, Category = "Déplacement")
	float LookSensitivity = 0.15f;

	/** Inclinaison du regard imposée par un banc (degrés, négatif = vers le bas). */
	void SetBenchPitch(float InPitch);

	/** Vitesse imposée par un banc (cm/s, 0 = vitesses normales). */
	float BenchSpeedOverride = 0.f;

	/** Yeux = caméra (le regard vient du cap et de l'inclinaison, pas de la rotation du contrôleur). */
	virtual void GetActorEyesViewPoint(FVector& OutLocation, FRotator& OutRotation) const override;

	/** Outils de nettoyage (E0-3) et sons (E0-9) du joueur. */
	UPanCleaningToolComponent* GetTools() const { return Tools; }
	UPanSoundComponent* GetSound() const { return Sound; }

protected:
	virtual void BeginPlay() override;
	/** Désabonne le son du bus de la partie : le personnage disparaît quand on change de mode (1/2/3, R). */
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gravité")
	TObjectPtr<URadialGravityComponent> RadialGravity;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Caméra")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Outils")
	TObjectPtr<UPanCleaningToolComponent> Tools;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Son")
	TObjectPtr<UPanSoundComponent> Sound;

	/** Lampe frontale (amélioration « lampe_frontale » de la Matrice), éteinte tant qu'elle n'est pas achetée. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Apparence")
	TObjectPtr<USpotLightComponent> HeadLamp;

	/** Amortisseurs : à la réception d'un saut, l'élan est gardé ce temps-là (s). */
	UPROPERTY(EditAnywhere, Category = "Déplacement")
	float ShockAbsorberGlide = 0.35f;

	/** Hauteur de saut de base : vitesse verticale au décollage (cm/s, ~2,8 m sous 1,62 m/s²). */
	UPROPERTY(EditAnywhere, Category = "Déplacement")
	float BaseJumpZVelocity = 300.f;

	virtual void Landed(const FHitResult& Hit) override;

	/** Silhouette vue par les autres joueurs (cachée à son propre pilote). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Apparence")
	TObjectPtr<UStaticMeshComponent> Body;

private:
	/** Le cap n'est pas dans le mouvement répliqué du Character : le pilote l'envoie à l'hôte. */
	UFUNCTION(Server, Unreliable)
	void ServerSetHeading(FVector_NetQuantizeNormal InHeading);

	FVector Heading = FVector::ZeroVector;
	FVector SentHeading = FVector::ZeroVector;
	double HeadingSendTimer = 0.0;
	float Pitch = 0.f;

	/** Applique les améliorations de la Matrice (bottes, saut, amortisseurs, lampe) au mouvement. */
	void ApplyGear(double DeltaSeconds, bool bBoost);
	/** Temps restant de glisse après réception (amortisseurs). */
	double LandingGlide = 0.0;
	bool bAbsorbersUnlocked = false;

	bool bWaitingForGround = false;
	double GroundWait = 0.0;
	double LastGroundWait = 0.0;
	/** Diagnostic : position au tick précédent (saut de plus de 1 km journalisé). */
	FVector LastTickLocation = FVector::ZeroVector;
public:
	/** Diagnostic : cible de la dernière téléportation, vérifiée au tick suivant. */
	FVector TeleportProbe = FVector::ZeroVector;
private:
	double StableLoad = 0.0;
};
