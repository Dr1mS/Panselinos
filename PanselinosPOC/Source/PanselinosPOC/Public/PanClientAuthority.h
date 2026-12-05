#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "PanClientAuthority.generated.h"

/**
 * Déplacement décidé par le client pour les véhicules (rover, véhicule volant), comme le prévoit
 * l'architecture réseau du POC (validée le 2026-12-05) : la machine qui pilote envoie sa position
 * à l'hôte, qui l'applique telle quelle et la diffuse aux autres par le mouvement répliqué.
 * Sur les machines qui ne pilotent pas, la physique du véhicule est coupée.
 * Le personnage à pied passe, lui, par le Character Movement (voir UPanCharacterMovement).
 */
UCLASS(ClassGroup = (Panselinos), meta = (BlueprintSpawnableComponent))
class PANSELINOSPOC_API UPanClientAuthorityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPanClientAuthorityComponent();

	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Envois par seconde vers l'hôte. */
	UPROPERTY(EditAnywhere, Category = "Réseau") float SendRateHz = 30.f;

	/** Vrai si cette machine pilote le véhicule (c'est elle qui décide de sa position). */
	bool IsDrivenHere() const;

private:
	UFUNCTION(Server, Unreliable)
	// Position en doubles complets : à 1 737 km de l'origine, pas de quantification à risque (H1).
	void ServerSetTransform(FVector Location, FQuat Rotation, FVector_NetQuantize10 Velocity);

	bool bWantsPhysics = false;
	double SendTimer = 0.0;
};
