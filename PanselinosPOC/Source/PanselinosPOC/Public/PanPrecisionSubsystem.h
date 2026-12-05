#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PanPrecisionSubsystem.generated.h"

class ACameraActor;
class ACesiumGeoreference;
class ACesium3DTileset;

/**
 * Banc de précision du POC (critères P1, P2 et P4), activé par -PanPrecision.
 *
 * P4 : aller-retour latitude/longitude/hauteur -> Unreal -> latitude/longitude/hauteur sur
 *      1 000 points aléatoires de la Lune.
 * P1/P2 : sur 4 sites (origine, 1 000 km, pôle, antipodes) et 2 hauteurs (1,8 m et 1 km),
 *      caméra immobile, anticrénelage coupé : on compare l'image à 60 frames d'écart, puis
 *      après un aller-retour de 0,5 mm de la caméra. Une image qui bouge = tremblement.
 */
UCLASS()
class PANSELINOSPOC_API UPanPrecisionSubsystem : public UTickableWorldSubsystem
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
	struct FSite
	{
		FString Name;
		double Latitude = 0.0;
		double Longitude = 0.0;
		double HeightAboveGround = 0.0;
		/** Inclinaison du regard sous l'horizon, en degrés. */
		double PitchDown = 0.0;
	};

	enum class EPhase : uint8
	{
		Preload,
		WaitLoad,
		FrameA,
		WaitStatic,
		FrameB,
		NudgeForward,
		FrameC,
		NudgeBack,
		FrameD,
		NudgeControl,
		FrameE,
		MireStep,
		MireFrame,
		Next,
		Done
	};

	void RunRoundTripTest();
	void StartSite();
	/** Demande une capture ; le résultat arrive dans Out via OnScreenshotCaptured. */
	void RequestFrame(TArray<FColor>& Out);
	void OnScreenshot(int32 Width, int32 Height, const TArray<FColor>& Colors);
	static void CompareFrames(const TArray<FColor>& A, const TArray<FColor>& B, int32& OutChanged, int32& OutMaxDiff);
	FVector LlhToUnreal(double Latitude, double Longitude, double Height) const;
	FVector UpAt(const FVector& UnrealLocation) const;
	bool TraceGroundHeight(double Latitude, double Longitude, double& OutHeight) const;
	void Append(const FString& Line) const;
	void Finish();

	bool bActive = false;
	TArray<FSite> Sites;
	int32 Index = 0;
	EPhase Phase = EPhase::Preload;
	double PhaseTime = 0.0;
	double StableTime = 0.0;
	int32 FrameCounter = 0;
	double GroundHeight = 0.0;
	FVector CameraLocation = FVector::ZeroVector;
	FVector CameraForward = FVector::ForwardVector;
	TArray<FColor> FrameA, FrameB, FrameC, FrameD, FrameE;
	FString CsvPath;
	TArray<FColor>* PendingFrame = nullptr;
	TArray<FColor> MireImage;
	TArray<double> MireOffsetsMm;
	TArray<double> MireCentroidsPx;
	int32 MireIndex = 0;
	FVector MireCameraBase = FVector::ZeroVector;
	FVector MireRight = FVector::RightVector;
	FRotator MireRotation = FRotator::ZeroRotator;
	void StartMire();
	void FinishMire();
	static bool MaskCentroidX(const TArray<FColor>& Image, int32 Width, double& OutX, int32& OutCount);
	bool bFrameReady = false;
	bool bFrameRequested = false;
	FDelegateHandle ScreenshotHandle;

	UPROPERTY(Transient)
	TObjectPtr<ACesiumGeoreference> Georeference;

	UPROPERTY(Transient)
	TObjectPtr<ACesium3DTileset> Tileset;

	UPROPERTY(Transient)
	TObjectPtr<ACameraActor> Camera;

	UPROPERTY(Transient)
	TObjectPtr<class ADirectionalLight> Sun;

	UPROPERTY(Transient)
	TObjectPtr<class AStaticMeshActor> Mire;

	int32 FrameWidth = 0;
};
