#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PanWalkSubsystem.generated.h"

class ACesiumGeoreference;
class ACesium3DTileset;
class AMoonCharacter;

/**
 * Banc de marche du POC (critères P3, M1, M2), activé par -PanWalk.
 *
 * Fait apparaître un AMoonCharacter (gravité radiale) au-dessus d'un site, le laisse se poser,
 * mesure sa dérive au repos (P3), puis le fait avancer vers l'est en ligne droite sur la
 * distance demandée (M2) en relevant à chaque seconde l'écart entre sa verticale et la
 * verticale locale (M1) et sa hauteur au-dessus du sol (chute à travers le terrain).
 *
 * Options : -PanWalkSite=origine|antipodes  -PanWalkKm=10  -PanIdleSeconds=600  -PanWalkSpeed=2000 (cm/s)
 */
UCLASS()
class PANSELINOSPOC_API UPanWalkSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return bActive; }

protected:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

private:
	enum class EPhase : uint8
	{
		Preload,
		Land,
		Idle,
		Walk,
		Done
	};

	FVector LlhToUnreal(double Latitude, double Longitude, double Height) const;
	FVector UnrealToLlh(const FVector& Location) const;
	FVector UpAt(const FVector& Location) const;
	FVector EastAt(const FVector& Location) const;
	bool TraceGroundHeight(const FVector& Location, double& OutHeight) const;
	double GreatCircleKm(const FVector& LlhA, const FVector& LlhB) const;
	void Sample();
	void Append(const FString& Line) const;
	void Finish(const FString& Reason);

	bool bActive = false;
	EPhase Phase = EPhase::Preload;
	double PhaseTime = 0.0;
	double StableTime = 0.0;
	double SampleTimer = 0.0;
	double TotalTime = 0.0;

	double SiteLat = 0.0;
	double SiteLon = 0.0;
	double WalkKm = 10.0;
	double IdleSeconds = 600.0;
	double WalkSpeed = 2000.0;

	FVector IdleStartLocation = FVector::ZeroVector;
	FVector WalkStartLlh = FVector::ZeroVector;
	double IdleDriftMm = -1.0;
	double MaxUpAngleDeg = 0.0;
	double MaxGravityAngleDeg = 0.0;
	double MinHeightAboveGroundM = TNumericLimits<double>::Max();
	double FallingSeconds = 0.0;
	int32 FallThroughCount = 0;
	FString CsvPath;
	FString SummaryPath;

	UPROPERTY(Transient)
	TObjectPtr<ACesiumGeoreference> Georeference;

	UPROPERTY(Transient)
	TObjectPtr<ACesium3DTileset> Tileset;

	UPROPERTY(Transient)
	TObjectPtr<AMoonCharacter> Character;
};
