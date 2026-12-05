#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PanDrivable.h"
#include "MoonRover.generated.h"

class UBoxComponent;
class UCameraComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class ACesiumGeoreference;

/**
 * Rover lunaire : caisse physique, suspension par rayons sur 4 roues, gravité radiale.
 * Ne dépend pas de Chaos Vehicles, qui suppose une gravité verticale fixe.
 * Unités internes en SI (kg, m, s), converties en unités Unreal (cm) aux frontières.
 */
UCLASS()
class PANSELINOSPOC_API AMoonRover : public APawn, public IPanDrivable
{
	GENERATED_BODY()

public:
	AMoonRover();

	virtual void Tick(float DeltaTime) override;

	// IPanDrivable
	virtual void PanApplyInput(const FPanInput& Input, float DeltaTime) override;
	virtual FString PanModeName() const override { return TEXT("Rover"); }
	virtual FVector PanHeading() const override;
	virtual void PanSetHeading(const FVector& InHeading) override {}

	UPROPERTY(EditAnywhere, Category = "Rover") float MassKg = 900.f;
	UPROPERTY(EditAnywhere, Category = "Rover") float RestLengthM = 0.45f;
	UPROPERTY(EditAnywhere, Category = "Rover") float WheelRadiusM = 0.4f;
	UPROPERTY(EditAnywhere, Category = "Rover") float SpringNPerM = 9000.f;
	UPROPERTY(EditAnywhere, Category = "Rover") float DamperNsPerM = 2200.f;
	/** Force motrice maximale totale, N. */
	UPROPERTY(EditAnywhere, Category = "Rover") float DriveForceN = 3500.f;
	/** Vitesse de pointe, m/s (normal / boost). */
	UPROPERTY(EditAnywhere, Category = "Rover") float TopSpeedMs = 20.f;
	UPROPERTY(EditAnywhere, Category = "Rover") float BoostTopSpeedMs = 40.f;
	/** Adhérence latérale : taux de suppression du glissement, 1/s. */
	UPROPERTY(EditAnywhere, Category = "Rover") float LateralGrip = 6.f;
	UPROPERTY(EditAnywhere, Category = "Rover") float MaxSteerDeg = 28.f;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UPanClientAuthorityComponent> Authority;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Chassis;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Mast;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USpringArmComponent> Arm;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UStaticMeshComponent>> WheelMeshes;

private:
	void SimulateSuspension(float DeltaTime);

	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;

	TArray<FVector> WheelOffsetsCm;
	TArray<float> WheelCompressionM;
	TArray<float> WheelSpinDeg;
	float Throttle = 0.f;
	float Steer = 0.f;
	bool bHandbrake = false;
	bool bBoost = false;
	float CamYaw = 0.f;
	float CamPitch = -12.f;
};
