#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PanDrivable.h"
#include "MoonFlyer.generated.h"

class UCameraComponent;
class USphereComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class ACesiumGeoreference;

/**
 * Véhicule volant de balade : pas de physique, déplacement direct avec balayage de collision.
 * La vitesse suit l'altitude au-dessus du sol (lent près du sol, très rapide en orbite).
 */
UCLASS()
class PANSELINOSPOC_API AMoonFlyer : public APawn, public IPanDrivable
{
	GENERATED_BODY()

public:
	AMoonFlyer();

	virtual void Tick(float DeltaTime) override;

	// IPanDrivable
	virtual void PanApplyInput(const FPanInput& Input, float DeltaTime) override;
	virtual FString PanModeName() const override { return TEXT("Vol"); }
	virtual FVector PanHeading() const override { return Heading; }
	virtual void PanSetHeading(const FVector& InHeading) override { Heading = InHeading; Pitch = -10.f; }

	/** Altitude au-dessus du sol mesurée à la dernière frame, en m (-1 si inconnue). */
	double GetAltitudeAboveGroundM() const { return AltitudeAboveGroundM; }

	UPROPERTY(EditAnywhere, Category = "Vol") float MinSpeedMs = 15.f;
	UPROPERTY(EditAnywhere, Category = "Vol") float MaxSpeedMs = 30000.f;
	/** Vitesse en m/s par mètre d'altitude. */
	UPROPERTY(EditAnywhere, Category = "Vol") float SpeedPerAltitude = 0.8f;
	UPROPERTY(EditAnywhere, Category = "Vol") float BoostFactor = 5.f;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<USphereComponent> Collision;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Hull;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Wing;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UPanClientAuthorityComponent> Authority;

private:
	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;

	FVector Heading = FVector::ZeroVector;
	float Pitch = -10.f;
	FVector Velocity = FVector::ZeroVector; // cm/s
	FVector WishDirection = FVector::ZeroVector;
	bool bBoost = false;
	double AltitudeAboveGroundM = -1.0;
};
