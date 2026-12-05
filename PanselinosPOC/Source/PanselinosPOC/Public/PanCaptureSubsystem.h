#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PanCaptureSubsystem.generated.h"

class ACameraActor;
class ACesiumGeoreference;
class ACesium3DTileset;
class ADirectionalLight;

/**
 * Banc de captures automatiques du POC, activé par l'option de ligne de commande -PanCapture.
 *
 * Place une caméra sur une liste de points de vue (latitude, longitude, hauteur), attend que
 * Cesium ait fini de charger les tuiles, prend une capture d'écran, puis quitte le jeu.
 * Écrit aussi un CSV (temps de chargement, altitude du sol trouvée par trace verticale).
 */
UCLASS()
class PANSELINOSPOC_API UPanCaptureSubsystem : public UTickableWorldSubsystem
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
	struct FViewpoint
	{
		FString Name;
		double Latitude = 0.0;
		double Longitude = 0.0;
		/** Hauteur de la caméra : au-dessus du sol si bAboveGround, sinon au-dessus de l'ellipsoïde (m). */
		double Height = 0.0;
		bool bAboveGround = false;
		/** Point visé ; si bLookAtCenter, la caméra regarde le centre de la Lune. */
		double TargetLatitude = 0.0;
		double TargetLongitude = 0.0;
		double TargetHeightAboveGround = 0.0;
		bool bLookAtCenter = false;
		float FieldOfView = 60.f;
	};

	enum class EPhase : uint8
	{
		Start,
		PreloadForGround,
		WaitLoad,
		Shoot,
		AfterShot,
		Done
	};

	void BuildViewpoints();
	void PlaceSun();
	void PlaceCamera(const FVector& Location, const FVector& LookAt, float Fov);
	bool TraceGroundHeight(double Latitude, double Longitude, double& OutHeight) const;
	FVector LlhToUnreal(double Latitude, double Longitude, double Height) const;
	FVector UpAt(const FVector& UnrealLocation) const;
	void StartViewpoint();
	void WriteCsvLine(const FString& Line);
	void Finish();

	bool bActive = false;
	TArray<FViewpoint> Viewpoints;
	int32 Index = 0;
	EPhase Phase = EPhase::Start;
	double PhaseTime = 0.0;
	double ViewpointTime = 0.0;
	double StableTime = 0.0;
	double GroundHeight = 0.0;
	bool bGroundFound = false;
	FString OutputDir;
	FString CsvPath;

	UPROPERTY(Transient)
	TObjectPtr<ACesiumGeoreference> Georeference;

	UPROPERTY(Transient)
	TObjectPtr<ACesium3DTileset> Tileset;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	UPROPERTY(Transient)
	TObjectPtr<ADirectionalLight> Sun;
};
