// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Colle Unreal (voir PanNarrativeComponent.h). NON COMPILÉ DANS LE CLOUD.
#include "Narrative/PanNarrativeComponent.h"

#include "CesiumGeoreference.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

#include <string>
#include <vector>

namespace Ct = Pan::Contracts;
namespace Nr = Pan::Narrative;

const FName UPanNarrativeComponent::StringTableId(TEXT("PanNarrative"));

namespace PanNarrativeGlue
{
	bool LoadUtf8(const FString& RelativePath, std::string& Out)
	{
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), RelativePath);
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path, FILEREAD_Silent)) return false;
		Out.assign(reinterpret_cast<const char*>(Bytes.GetData()), static_cast<size_t>(Bytes.Num()));
		return true;
	}

	FString ToFString(const std::string& Utf8)
	{
		return FString(UTF8_TO_TCHAR(Utf8.c_str()));
	}
}

UPanNarrativeComponent::UPanNarrativeComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
}

UPanNarrativeComponent::~UPanNarrativeComponent() = default;

bool UPanNarrativeComponent::LoadData()
{
	if (Data) return true;
	std::string Text;
	if (!PanNarrativeGlue::LoadUtf8(NarrativeFile, Text))
	{
		UE_LOG(LogTemp, Error, TEXT("Pénélope : fichier introuvable %s"), *NarrativeFile);
		return false;
	}
	TUniquePtr<Nr::NarrativeData> Loaded = MakeUnique<Nr::NarrativeData>();
	std::string Error;
	if (!Nr::LoadNarrativeData(Text, *Loaded, Error))
	{
		UE_LOG(LogTemp, Error, TEXT("Pénélope : %s"), *PanNarrativeGlue::ToFString(Error));
		return false;
	}
	Data = MoveTemp(Loaded);

	// Table de chaînes (titres d'objectifs, sous-titres), lue une fois par processus.
	if (!FStringTableRegistry::Get().FindStringTable(StringTableId).IsValid())
	{
		FStringTableRegistry::Get().Internal_LocTableFromFile(StringTableId, TEXT("PanNarrative"), StringTableFile, FPaths::ProjectDir());
	}
	return true;
}

void UPanNarrativeComponent::InitNarrative(uint32 LocalPlayerId, bool bAuthority, Ct::IGameEventSink* Output)
{
	if (!LoadData()) return;
	if (bUsesLocalBus && Director) LocalBus.Unsubscribe(Director.Get());
	bUsesLocalBus = false;
	Director = MakeUnique<Nr::NarrativeDirector>(*Data, bAuthority ? Nr::DirectorRole::Authority : Nr::DirectorRole::Mirror, LocalPlayerId);
	Director->SetOutput(Output);

	std::string VoiceText;
	if (PanNarrativeGlue::LoadUtf8(VoiceFile, VoiceText))
	{
		std::vector<Nr::VoiceDuration> Durations;
		std::string Error;
		if (Nr::LoadVoiceDurations(VoiceText, Durations, Error)) Director->SetVoiceDurations(Durations);
		else UE_LOG(LogTemp, Warning, TEXT("Pénélope : %s (durées estimées)"), *PanNarrativeGlue::ToFString(Error));
	}
}

Ct::IGameEventSink* UPanNarrativeComponent::GetEventSink() const
{
	return Director.Get();
}

const Ct::INarrativeView* UPanNarrativeComponent::GetView() const
{
	return Director.Get();
}

void UPanNarrativeComponent::BeginPlay()
{
	Super::BeginPlay();
	if (Director) return;  // déjà branché par InitNarrative
	// Essai autonome : bus local, joueur 1, autorité si cette machine fait autorité sur l'acteur.
	const AActor* Owner = GetOwner();
	InitNarrative(1, Owner && Owner->HasAuthority(), &LocalBus);
	if (Director)
	{
		LocalBus.Subscribe(Director.Get());
		bUsesLocalBus = true;
	}
}

void UPanNarrativeComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (bUsesLocalBus && Director) LocalBus.Unsubscribe(Director.Get());
	Director.Reset();
	Super::EndPlay(EndPlayReason);
}

int64 UPanNarrativeComponent::GameTimeMs() const
{
	const UWorld* World = GetWorld();
	if (!World) return 0;
	const AGameStateBase* GameState = World->GetGameState();
	const double Seconds = GameState ? GameState->GetServerWorldTimeSeconds() : World->GetTimeSeconds();
	return static_cast<int64>(Seconds * 1000.0);
}

ACesiumGeoreference* UPanNarrativeComponent::FindGeoreference()
{
	if (!Georeference.IsValid() && GetOwner()) Georeference = ACesiumGeoreference::GetDefaultGeoreferenceForActor(GetOwner());
	return Georeference.Get();
}

bool UPanNarrativeComponent::ToMoonFixed(const FVector& UnrealLocation, Ct::Vec3d& Out)
{
	ACesiumGeoreference* Geo = FindGeoreference();
	if (!Geo) return false;
	const FVector P = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(UnrealLocation);
	Out = Ct::Vec3d{ P.X, P.Y, P.Z };
	return true;
}

bool UPanNarrativeComponent::ToUnreal(const Ct::Vec3d& MoonFixed, FVector& Out) const
{
	const ACesiumGeoreference* Geo = Georeference.Get();
	if (!Geo) return false;
	Out = Geo->TransformEarthCenteredEarthFixedPositionToUnreal(FVector(MoonFixed.X, MoonFixed.Y, MoonFixed.Z));
	return true;
}

void UPanNarrativeComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Director) return;

	const APawn* Pawn = Cast<APawn>(GetOwner());
	if (!Pawn)
	{
		if (const APlayerController* PC = Cast<APlayerController>(GetOwner())) Pawn = PC->GetPawn();
	}
	Ct::Vec3d Where;
	if (Pawn && ToMoonFixed(Pawn->GetActorLocation(), Where)) Director->SetLocalPlayerPosition(Where);

	Director->Tick(GameTimeMs());
}

void UPanNarrativeComponent::SetAnchor(FName Key, FVector UnrealLocation)
{
	Ct::Vec3d Where;
	if (Director && ToMoonFixed(UnrealLocation, Where)) Director->SetAnchor(TCHAR_TO_UTF8(*Key.ToString()), Where);
}

bool UPanNarrativeComponent::GetObjective(FText& Title, int64& Progress, int64& Target, bool& bAreaUnit, bool& bHasMarker, FVector& MarkerLocation,
	bool& bMatrixMarker) const
{
	Ct::ObjectiveView View;
	const Nr::ObjectiveDef* Def = Director ? Director->GetCurrentObjectiveDef() : nullptr;
	if (!Def || !Director->GetCurrentObjective(View)) return false;
	Title = FText::FromStringTable(StringTableId, PanNarrativeGlue::ToFString(View.TitleKey));
	Progress = View.Progress;
	Target = View.Target;
	bAreaUnit = Def->Unit == Nr::ObjectiveUnit::Cm2;
	bMatrixMarker = Def->Marker == Nr::MarkerKind::MatrixScreen;
	bHasMarker = View.bHasMarker && ToUnreal(View.Marker, MarkerLocation);
	return true;
}

bool UPanNarrativeComponent::GetSubtitle(FText& Text, float& RemainingSeconds) const
{
	Ct::PenelopeLineView View;
	if (!Director || !Director->GetActiveLine(View)) return false;
	Text = FText::FromStringTable(StringTableId, PanNarrativeGlue::ToFString(View.TextKey));
	const int64 EndMs = View.StartMs + static_cast<int64>(View.DurationMs);
	RemainingSeconds = static_cast<float>(FMath::Max<int64>(0, EndMs - GameTimeMs())) / 1000.f;
	return true;
}

void UPanNarrativeComponent::DebugPublishEvent(FName EventName, int32 Player, int64 Value, int64 Ref)
{
	if (!Director) return;
	const std::string Name = TCHAR_TO_UTF8(*EventName.ToString());
	const Ct::GameEventInfo* Info = Ct::FindGameEventInfo(Name.c_str());
	if (!Info)
	{
		UE_LOG(LogTemp, Warning, TEXT("Pénélope : événement inconnu %s"), *EventName.ToString());
		return;
	}
	Ct::GameEvent Event;
	Event.Type = Info->Type;
	Event.Player = static_cast<Ct::PlayerId>(FMath::Max(0, Player));
	Event.TimeMs = GameTimeMs();
	Event.Value = Value;
	Event.Ref = static_cast<uint64>(Ref);
	if (bUsesLocalBus) LocalBus.Publish(Event);
	else Director->OnGameEvent(Event);
}
