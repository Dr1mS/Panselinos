// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Colle Unreal du composant d'outil (voir PanCleaningToolComponent.h).
#include "CleaningTools/PanCleaningToolComponent.h"
#include "CleanFeel/PanCleanFeelSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "CesiumGeoreference.h"
#include "Depot/PanDepotActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PanMoon.h"

#include <string>

DEFINE_LOG_CATEGORY_STATIC(LogPanTools, Log, All);

using namespace Pan::Contracts;
using namespace Pan::CleaningTools;

UPanCleaningToolComponent::UPanCleaningToolComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;  // après le déplacement du personnage
}

ToolBalance UPanCleaningToolComponent::LoadToolBalance()
{
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), TEXT("Balance"), TEXT("ere0.json"));
	FString Text;
	if (FFileHelper::LoadFileToString(Text, *Path))
	{
		ToolBalance Balance;
		std::string Error;
		const FTCHARToUTF8 Utf8(*Text);
		if (LoadToolBalanceJson(std::string(Utf8.Get(), Utf8.Length()), Balance, Error))
		{
			return Balance;
		}
		UE_LOG(LogPanTools, Error, TEXT("%s illisible : %s"), *Path, UTF8_TO_TCHAR(Error.c_str()));
	}
	else
	{
		UE_LOG(LogPanTools, Warning, TEXT("%s absent : valeurs de référence du GDD (tests seulement)."), *Path);
	}
	return FromGddReference();
}

void UPanCleaningToolComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// Le creusé lit nos outils à chaque trame (passage en cours, tête) : il les lâche avant leur destruction.
	if (UPanCleanFeelSubsystem* Feel = UPanCleanFeelSubsystem::Get(GetWorld()))
	{
		if (Core && Feel->GetLocalTools() == Core.Get()) { Feel->SetLocalTools(nullptr); }
	}
	Super::EndPlay(EndPlayReason);
}

void UPanCleaningToolComponent::BeginPlay()
{
	Super::BeginPlay();
	Georeference = FPanMoon::Find(GetWorld());
	Core = MakeUnique<PlayerTools>(static_cast<PlayerId>(PanPlayerId), LoadToolBalance());
	RefreshEconomy();
}

bool UPanCleaningToolComponent::ToMoonFixed(const FVector& Unreal, Vec3d& Out) const
{
	if (!Georeference) return false;
	const FVector P = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Unreal);
	Out = Vec3d{ P.X, P.Y, P.Z };
	return true;
}

int64 UPanCleaningToolComponent::NowMs() const
{
	return GameClockMs ? GameClockMs() : static_cast<int64>(LocalClockMs);
}

void UPanCleaningToolComponent::RefreshEconomy()
{
	if (Core) Core->SyncEconomy(Economy, NowMs(), EventSink);
}

bool UPanCleaningToolComponent::EquipTool(uint8 Tool)
{
	return Core && Core->Equip(static_cast<ToolId>(Tool), NowMs(), EventSink);
}

uint8 UPanCleaningToolComponent::GetEquippedTool() const { return Core ? static_cast<uint8>(Core->Equipped()) : 0; }
int64 UPanCleaningToolComponent::GetReserveG() const { return Core ? Core->GetReserve().AmountG() : 0; }
int64 UPanCleaningToolComponent::GetReserveCapacityG() const { return Core ? Core->GetReserve().CapacityG() : 0; }

FVector UPanCleaningToolComponent::GetHeadWorldLocation() const
{
	if (Core && Georeference && bFollowAim && !Core->Head().IsHeadDown())
	{
		// Mode curseur, brosse levée : l'anneau montre où elle se posera (le point visé, s'il est à portée).
		if (bAimInReach) return AimWorld;
		return GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
	}
	if (!Core || !Georeference || !(Core->Head().HasRow() || Core->Head().IsHeadDown())) return GetOwner() ? GetOwner()->GetActorLocation() : FVector::ZeroVector;
	const Vec3d H = Core->Head().HeadPosition();
	return Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector(H.X, H.Y, H.Z));
}

void UPanCleaningToolComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Core || !Pawn || !Georeference) return;

	// Horloge : ms entières, le reste est reporté à la trame suivante.
	const double Before = LocalClockMs;
	LocalClockMs += double(DeltaTime) * 1000.0;
	const uint32 DtMs = static_cast<uint32>(FMath::FloorToDouble(LocalClockMs) - FMath::FloorToDouble(Before));
	if (DtMs == 0) return;

	// Pieds : sol sous le personnage ; regard : rotation de contrôle.
	FVector FeetU, GroundN;
	if (!FPanMoon::TraceGround(GetWorld(), Georeference, Pawn->GetActorLocation(), FeetU, GroundN, Pawn)) return;
	FVector EyeU;
	FRotator EyeRot;
	Pawn->GetActorEyesViewPoint(EyeU, EyeRot);
	// Intégration POC : le regard du personnage lunaire est celui de la caméra (cap + inclinaison), pas
	// la rotation du contrôleur.
	const FVector ViewDir = EyeRot.Vector();

	ToolHeadInput In;
	In.bAction = bPrimaryHeld;
	In.bPrecision = bPrecisionHeld;
	Core->Mode = bFollowAim ? Pan::CleaningTools::HeadMode::FollowAim : Pan::CleaningTools::HeadMode::Pattern;
	ToMoonFixed(FeetU, In.Feet);
	// Intégration POC : la conversion de direction de Cesium passe aussi les cm en m (longueur 0,01).
	const FVector Dir = Georeference->TransformUnrealDirectionToEarthCenteredEarthFixed(ViewDir).GetSafeNormal();
	In.Facing = Vec3d{ Dir.X, Dir.Y, Dir.Z };

	// Point visé : impact du regard sur le sol, s'il est assez proche.
	FHitResult Hit;
	bAimInReach = false;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(PanToolAim), false, Pawn);
	if (GetWorld()->LineTraceSingleByChannel(Hit, EyeU, EyeU + ViewDir * AimTraceCm, ECC_Visibility, Params))
	{
		In.bHasAim = ToMoonFixed(Hit.ImpactPoint, In.Aim);
		AimWorld = Hit.ImpactPoint;
		bAimInReach = FVector::Dist(Hit.ImpactPoint, FeetU) <= double(Pan::CleaningTools::DefaultHeadParams(Core->Equipped()).FollowReachMm) * 0.1;
		const FVector N = Georeference->TransformUnrealDirectionToEarthCenteredEarthFixed(Hit.ImpactNormal).GetSafeNormal();
		In.bHasGroundUp = true;
		In.GroundUp = Vec3d{ N.X, N.Y, N.Z };
	}

	Pending.clear();
	Core->Tick(In, DtMs, NowMs(), EventSink, Pending);
	if (FParse::Param(FCommandLine::Get(), TEXT("PanLatency")))
	{
		// Mesure (-PanLatency) : un point du sol balayé attend la fin de son passage avant de partir ;
		// en moyenne la moitié de la durée du passage, au plus toute la durée. Plus la trame.
		static double SumDur = 0, MaxDur = 0, SumDt = 0, MaxDt = 0, Since = 0;
		static int32 Strokes = 0, Frames = 0;
		for (const CleanStroke& S : Pending) { SumDur += S.DurationMs; MaxDur = FMath::Max(MaxDur, double(S.DurationMs)); ++Strokes; }
		SumDt += DeltaTime * 1000.0; MaxDt = FMath::Max(MaxDt, double(DeltaTime) * 1000.0); ++Frames;
		Since += DeltaTime;
		if (Since >= 5.0)
		{
			UE_LOG(LogTemp, Display, TEXT("Latence (outil) : %d passages en %.1f s (%.1f/s), durée moyenne %.1f ms, max %.0f ms ; trame moyenne %.1f ms, max %.1f ms"),
				Strokes, Since, Strokes / Since, Strokes ? SumDur / Strokes : 0.0, MaxDur, Frames ? SumDt / Frames : 0.0, MaxDt);
			SumDur = MaxDur = SumDt = MaxDt = Since = 0; Strokes = Frames = 0;
		}
	}
	for (const CleanStroke& S : Pending)
	{
		if (StrokeRouter)
		{
			StrokeRouter(S);
		}
		else if (LocalHost && LocalAuthority)
		{
			Core->OnStrokeResult(LocalHost->ProcessStroke(S, *LocalAuthority), NowMs(), EventSink);
		}
	}
}

void UPanCleaningToolComponent::ReceiveStrokeResult(const CleanResult& Result)
{
	if (Core) Core->OnStrokeResult(Result, NowMs(), EventSink);
}

void UPanCleaningToolComponent::ReceiveReserveFromHost(int64 AmountG)
{
	if (Core) Core->SetReserveFromHost(AmountG);
}

bool UPanCleaningToolComponent::Interact()
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Core || !Pawn) return false;
	APanDepotActor* Best = nullptr;
	double BestDist = TNumericLimits<double>::Max();
	for (TActorIterator<APanDepotActor> It(GetWorld()); It; ++It)
	{
		const double D = FVector::Dist(It->GetActorLocation(), Pawn->GetActorLocation());
		if (D < BestDist && It->IsInReach(Pawn->GetActorLocation()))
		{
			BestDist = D;
			Best = *It;
		}
	}
	if (!Best) return false;

	const CommandId Id{ static_cast<PlayerId>(PanPlayerId), NextTxSeq ? NextTxSeq() : FallbackTxSeq++ };
	if (UnloadRouter)
	{
		UnloadRouter(Id, Best);
		return true;
	}
	// Solo / hôte : le dépôt traite tout de suite, avec la réserve de l'hôte.
	if (LocalHost)
	{
		const Pan::Depot::UnloadResult R = Best->HostUnload(Id, NowMs(), Pawn->GetActorLocation(), LocalHost->ReserveOf(Id.Player), EventSink);
		if (R.IsAccepted()) Core->SetReserveFromHost(LocalHost->ReserveOf(Id.Player).AmountG());
		return R.IsAccepted();
	}
	return false;
}
