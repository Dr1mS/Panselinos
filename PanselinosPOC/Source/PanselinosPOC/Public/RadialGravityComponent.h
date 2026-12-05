#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "RadialGravityComponent.generated.h"

class ACesiumGeoreference;
class UCharacterMovementComponent;

/**
 * Oriente la gravité du Character Movement vers le centre de la Lune, à chaque frame.
 *
 * La direction est recalculée localement sur chaque machine (serveur et clients) à partir
 * de la position : le moteur ne synchronise pas SetGravityDirection, et la calculer des
 * deux côtés évite une source de désynchronisation.
 */
UCLASS(ClassGroup = (Panselinos), meta = (BlueprintSpawnableComponent))
class PANSELINOSPOC_API URadialGravityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	URadialGravityComponent();

	/** Accélération de la pesanteur lunaire, en cm/s² (1,62 m/s², fiche NASA NSSDC). */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gravité")
	double SurfaceGravity = 162.0;

	/** Garde la verticale de l'acteur alignée sur la verticale locale à chaque frame. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Gravité")
	bool bAlignActorToGravity = true;

	/** Centre de la Lune dans les coordonnées Unreal, mis à jour à chaque frame. */
	UFUNCTION(BlueprintPure, Category = "Gravité")
	FVector GetMoonCenter() const { return MoonCenter; }

	/** Direction de gravité appliquée à la dernière frame (vecteur unitaire vers le centre). */
	UFUNCTION(BlueprintPure, Category = "Gravité")
	FVector GetGravityDirection() const { return GravityDirection; }

	/** Altitude au-dessus de la sphère de référence (rayon 1 737,4 km), en cm. */
	UFUNCTION(BlueprintPure, Category = "Gravité")
	double GetAltitudeAboveReference() const;

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	void UpdateGravity();

	UPROPERTY(Transient)
	TObjectPtr<ACesiumGeoreference> Georeference;

	UPROPERTY(Transient)
	TObjectPtr<UCharacterMovementComponent> Movement;

	FVector MoonCenter = FVector::ZeroVector;
	FVector GravityDirection = FVector(0.0, 0.0, -1.0);
};
