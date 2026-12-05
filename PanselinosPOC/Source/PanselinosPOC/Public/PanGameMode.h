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
	virtual void Tick(float DeltaSeconds) override;
	virtual APawn* SpawnDefaultPawnAtTransform_Implementation(AController* NewPlayer, const FTransform& SpawnTransform) override;

	/** Hauteur du soleil au-dessus de l'horizon d'Apollo 11, degrés ; réglable par -PanSunElevation=. */
	UPROPERTY(EditAnywhere, Category = "Lumière") float SunElevationDeg = 12.f;
	/** Azimut du soleil, degrés depuis le nord vers l'est ; réglable par -PanSunAzimuth=. */
	UPROPERTY(EditAnywhere, Category = "Lumière") float SunAzimuthDeg = 90.f; // Apollo 11 : le Soleil se lève à l'est (88 à 92°)
	/** Lumière d'appoint (ombres légèrement débouchées), fraction du soleil ; -PanFill=. */
	UPROPERTY(EditAnywhere, Category = "Lumière") float FillFraction = 0.04f;

	/** Correction d'exposition en diaphragmes (exposition manuelle) ; -PanExposure=. */
	UPROPERTY(EditAnywhere, Category = "Lumière") float ExposureBias = 0.0f;
	/** Éclairement du soleil (lux, avec l'exposition fixe du projet) ; -PanSunLux=. */
	UPROPERTY(EditAnywhere, Category = "Lumière") float SunIntensityLux = 10.f;

	/** Erreur d'écran maximale des tuiles Cesium (px). Plus bas = terrain plus fin au loin. -PanCesiumSSE= */
	UPROPERTY(EditAnywhere, Category = "Pansélinos")
	float CesiumMaxScreenSpaceError = 16.f;

	/**
	 * Nuit (soleil sous l'horizon) : l'exposition suit le clair de Terre (~1/8 000 du soleil) au lieu
	 * de rester celle du jour. 0 = exposition physique du clair de Terre ; négatif = nuit plus sombre
	 * (diaphragmes). Choix de DA, -PanNightExposure=.
	 */
	UPROPERTY(EditAnywhere, Category = "Lumière") float NightExposureOffset = -1.f;

private:
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> MoonParameters;
	UPROPERTY(Transient) TObjectPtr<class ADirectionalLight> SunActor;
	UPROPERTY(Transient) TObjectPtr<class ADirectionalLight> FillActor;
	UPROPERTY(Transient) TObjectPtr<class ADirectionalLight> EarthshineActor;
	UPROPERTY(Transient) TObjectPtr<class APanSky> Sky;
	UPROPERTY(Transient) TObjectPtr<class APostProcessVolume> PostVolume;

	/** Clair de Terre, lumière principale de nuit et exposition (appelé à chaque image). */
	void UpdateNightLighting();

	void SetupLighting();
	void SetupPostProcess();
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
