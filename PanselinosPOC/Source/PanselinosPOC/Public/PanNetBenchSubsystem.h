#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "PanNetBenchSubsystem.generated.h"

class ACesiumGeoreference;
class ACesium3DTileset;
class AMoonCharacter;
class APanPlayerController;

/**
 * Banc réseau de la coop, phase A (deux instances sur le même PC), tests R1 à R6 et R9 du document
 * « Pansélinos : architecture réseau de la coop ».
 *
 *   hôte  : UnrealEditor.exe <uproject> /Game/Maps/Apollo11_Balade?listen -game -PanNet -PanNetRole=A -PanNetScenario=R2
 *   client: UnrealEditor.exe <uproject> 127.0.0.1 -game -PanNet -PanNetRole=B -PanNetScenario=R2
 *
 * Chaque instance écrit Saved/Measurements/net_<scénario>_<rôle>.csv : positions ECEF (m, doubles)
 * de chaque personnage telles que cette machine les voit, hauteur du sol local sous chacun, mode
 * de déplacement, octets par seconde. tools/net/analyse_net.py compare les deux fichiers.
 *
 * Scénarios : R1 côte à côte (B à 3 m à l'est de A) ; R2 B aux antipodes, immobile puis marche
 * vers l'est ; R5 A part aux antipodes, B arrive au site ; R6 B rejoint A puis repart.
 * Options : -PanNetHold=<s> -PanNetWalkKm=<km> -PanNetSpeed=<m/s> -PanNetDuration=<s>.
 */
UCLASS()
class PANSELINOSPOC_API UPanNetBenchSubsystem : public UTickableWorldSubsystem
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
	void TickHubScenario(class APanPlayerController* PC, class AMoonCharacter* Me, float DeltaTime);
	void TickGearScenario(class APanPlayerController* PC, class AMoonCharacter* Me, float DeltaTime);
	/** Scénario J : partie automatique de l'ère 0 jusqu'à l'autolaveuse (PanNetBenchBot.cpp). */
	void TickBotScenario(class APanPlayerController* PC, class AMoonCharacter* Me, float DeltaTime);
	struct FBotState
	{
		bool bFrame = false;
		FVector Origin = FVector::ZeroVector;
		FVector Away = FVector::ForwardVector;
		FVector Side = FVector::RightVector;
		int32 Lane = 0;
		int32 Block = 0;
		double LaneOffsetM = 0.0;
		bool bBack = false;
		double LaneProgressM = 0.0;
		int32 State = 0;
		double StateAt = 0.0;
		int32 Sub = 0;
		double SubAt = 0.0;
		int32 Buys = 0;
		int64 CreditsBefore = 0;
		bool bScanTried = false;
		double LastProgressAt = 0.0;
		FVector LastProgressPos = FVector::ZeroVector;
		int32 Stuck = 0;
		int32 LastMinute = -1;
		int32 LastEquipCheck = -1;
		double TimelapseS = -1.0;
		int32 TlPhase = 0;
		double TlAt = 0.0;
		int32 TlFrame = 0;
		FString NextKey;
		double LaneLenM = 36.0;
		double StripM = 40.0;
		uint32 SlotJob = 0;
		double SlotRetryAt = 0.0;
		struct FSavedLane { FVector Origin = FVector::ZeroVector; int32 Block = 0; int32 Lane = 0; double Offset = 0.0; double Progress = 0.0; bool bBack = false; } Saved;
	} Bot;
	FVector GearJumpStart = FVector::ZeroVector;
	double GearJumpPeak = 0.0;
	/** Caméra de vue d'ensemble du scénario H (vue large du hub, décollage vu de loin). */
	TWeakObjectPtr<class ACameraActor> HubCamera;
	enum class EPhase : uint8 { Connect, Place, Ground, Hold, Walk, Visit, Leave, Done };

	void Log(float DeltaTime);
	void SampleGrid(const FVector& Around, const FString& Tag);
	void Append(const FString& File, const FString& Line) const;
	void Finish(const FString& Reason);
	void Enter(EPhase NewPhase);
	FVector GroundLlhOr(const FVector& Location, bool& bHit) const;

	bool bActive = false;
	bool bIsA = true;
	FString RoleName = TEXT("A");   // A = hôte, B, C, D = clients
	int32 RoleIndex = 0;
	FString Scenario = TEXT("R1");
	FString CsvPath;
	FString GridPath;
	EPhase Phase = EPhase::Connect;
	double PhaseTime = 0.0;
	double TotalTime = 0.0;
	double StableTime = 0.0;
	double LogTimer = 0.0;

	double HoldSeconds = 120.0;
	double WalkKm = 10.0;
	double SpeedMs = 20.0;
	double DurationSeconds = 300.0;
	bool bGridDone = false;

	FVector WalkStart = FVector::ZeroVector;
	double OtherSeenAt = -1.0;
	double OtherLostAt = -1.0;
	double VisitStartedAt = -1.0;
	double LeaveStartedAt = -1.0;
	// Scénario F (creusé du nettoyage, PR 15) : brosse passée 1 à 4 fois sur le même rang.
	int32 FeelPasses = 0;
	int32 FeelPrevRow = -1;
	int32 FeelPrevPass = -1;
	double FeelShotAt = -1.0;
	double FeelEndAt = -1.0;
	double FeelClock = 0.0;
	// Scénario P (session de la brosse au premier achat).
	// Scénario V (performances à 4).
	int32 PerfPhase = 0;
	double PerfAt = 0.0;
	TArray<float> PerfFrames, PerfGpuMs, PerfGameMs, PerfRenderMs;
	int32 SessionStep = 0;
	int32 SessionTrips = 0;
	double SessionStepAt = 0.0;
	double SessionStartedAt = 0.0;
	FVector FeelBaseFwd = FVector::ForwardVector;
	bool bFootLoadDone = false;
	FVector FootTarget = FVector::ZeroVector;   // banc E : empreinte visée par la brosse

	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;
	UPROPERTY(Transient) TObjectPtr<ACesium3DTileset> Tileset;
};
