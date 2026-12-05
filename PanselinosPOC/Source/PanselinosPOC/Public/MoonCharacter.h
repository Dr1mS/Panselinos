#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "PanDrivable.h"
#include "MoonCharacter.generated.h"

class UCameraComponent;
class URadialGravityComponent;

/** Personnage à pied : gravité radiale vers le centre de la Lune, vue à la première personne. */
UCLASS()
class PANSELINOSPOC_API AMoonCharacter : public ACharacter, public IPanDrivable
{
	GENERATED_BODY()

public:
	AMoonCharacter();

	UFUNCTION(BlueprintPure, Category = "Gravité")
	URadialGravityComponent* GetRadialGravity() const { return RadialGravity; }

	// IPanDrivable
	virtual void PanApplyInput(const FPanInput& Input, float DeltaTime) override;
	virtual FString PanModeName() const override { return TEXT("À pied"); }
	virtual FVector PanHeading() const override;
	virtual void PanSetHeading(const FVector& InHeading) override;

	/** Vitesses de marche et de course, cm/s. */
	UPROPERTY(EditAnywhere, Category = "Déplacement")
	float WalkSpeed = 350.f;

	UPROPERTY(EditAnywhere, Category = "Déplacement")
	float SprintSpeed = 900.f;

	/** Sensibilité de la souris, degrés par unité de déplacement. */
	UPROPERTY(EditAnywhere, Category = "Déplacement")
	float LookSensitivity = 0.15f;

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gravité")
	TObjectPtr<URadialGravityComponent> RadialGravity;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Caméra")
	TObjectPtr<UCameraComponent> Camera;

private:
	FVector Heading = FVector::ZeroVector;
	float Pitch = 0.f;
};
