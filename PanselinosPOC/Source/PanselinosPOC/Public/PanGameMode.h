#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "PanGameMode.generated.h"

/** Mode de jeu de la balade : contrôleur à 3 modes, HUD, lumière lunaire, départ au-dessus d'Apollo 11. */
UCLASS()
class PANSELINOSPOC_API APanGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APanGameMode();

	virtual void StartPlay() override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

	/** Hauteur du soleil au-dessus de l'horizon d'Apollo 11, degrés ; réglable par -PanSunElevation=. */
	UPROPERTY(EditAnywhere, Category = "Lumière") float SunElevationDeg = 20.f;
	/** Azimut du soleil, degrés depuis le nord vers l'est ; réglable par -PanSunAzimuth=. */
	UPROPERTY(EditAnywhere, Category = "Lumière") float SunAzimuthDeg = 110.f;
	/** Lumière d'appoint (ombres légèrement débouchées), fraction du soleil ; -PanFill=. */
	UPROPERTY(EditAnywhere, Category = "Lumière") float FillFraction = 0.04f;

private:
	void SetupLighting();
};

/** Affichage : mode, vitesse, altitude, position, images par seconde, aide des touches. */
UCLASS()
class PANSELINOSPOC_API APanHUD : public AHUD
{
	GENERATED_BODY()

public:
	virtual void DrawHUD() override;

private:
	FVector LastLocation = FVector::ZeroVector;
	double SmoothedSpeedMs = 0.0;
	double SmoothedFrameMs = 16.6;
	bool bHasLast = false;
};
