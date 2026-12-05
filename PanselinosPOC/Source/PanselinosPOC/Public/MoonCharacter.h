#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "MoonCharacter.generated.h"

class URadialGravityComponent;

/** Personnage de base du POC : gravité radiale vers le centre de la Lune. */
UCLASS()
class PANSELINOSPOC_API AMoonCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AMoonCharacter();

	UFUNCTION(BlueprintPure, Category = "Gravité")
	URadialGravityComponent* GetRadialGravity() const { return RadialGravity; }

protected:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Gravité")
	TObjectPtr<URadialGravityComponent> RadialGravity;
};
