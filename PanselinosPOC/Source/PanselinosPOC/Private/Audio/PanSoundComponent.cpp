// Pansélinos - Son de l'ère 0 (lot E0-9) : colle Unreal.
#include "Audio/PanSoundComponent.h"

#include "Components/AudioComponent.h"
#include "Dom/JsonObject.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "HAL/PlatformTime.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Sound/SoundBase.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanSound, Log, All);

using namespace Pan::Audio;
using namespace Pan::Contracts;

void FPanSoundEventSink::OnGameEvent(const GameEvent& Event)
{
	if (Owner)
	{
		Owner->HandleEvent(Event);
	}
}

UPanSoundComponent::UPanSoundComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;  // après le déplacement : pas de la trame
	Sink.Owner = this;
}

void UPanSoundComponent::BeginPlay()
{
	Super::BeginPlay();
	Sink.Owner = this;
	if (GetNetMode() == NM_DedicatedServer)
	{
		SetComponentTickEnabled(false);
		return;
	}
	LoadVoiceTable();
	PreloadSounds();  // tout est chargé d'avance : pas d'attente au premier appui (< 50 ms)
	RebuildDirector();
}

void UPanSoundComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Director)
	{
		Director->StopAll();
		Execute();
	}
	for (const TPair<uint32, TObjectPtr<UAudioComponent>>& Pair : Playing)
	{
		if (IsValid(Pair.Value))
		{
			Pair.Value->Stop();
		}
	}
	Playing.Empty();
	Super::EndPlay(EndPlayReason);
}

void UPanSoundComponent::SetLocalPlayerId(PlayerId InPlayer)
{
	if (InPlayer == LocalPlayer)
	{
		return;
	}
	LocalPlayer = InPlayer;
	if (Director)
	{
		Director->StopAll();
		Execute();
		RebuildDirector();
		bAmbienceStarted = false;
	}
}

void UPanSoundComponent::RebuildDirector()
{
	SoundDirectorSettings Settings;
	Settings.LocalPlayer = LocalPlayer;
	Director = MakeUnique<SoundDirector>(Settings, &Voices);
}

bool UPanSoundComponent::IsLocalListener() const
{
	if (GetNetMode() == NM_DedicatedServer)
	{
		return false;
	}
	if (const APawn* Pawn = Cast<APawn>(GetOwner()))
	{
		return Pawn->IsLocallyControlled();
	}
	return true;
}

int64 UPanSoundComponent::NowMs() const
{
	return static_cast<int64>(FPlatformTime::Seconds() * 1000.0);
}

void UPanSoundComponent::LoadVoiceTable()
{
	const FString Path = FPaths::Combine(FPaths::ProjectDir(), VoiceTablePath);
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *Path))
	{
		UE_LOG(LogPanSound, Warning, TEXT("Table des voix introuvable : %s (P.É.N.É.L.O.P.E. sans voix, bips seulement)"), *Path);
		return;
	}
	TSharedPtr<FJsonObject> Root;
	const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Text);
	const TSharedPtr<FJsonObject>* Lines = nullptr;
	if (!FJsonSerializer::Deserialize(Reader, Root) || !Root.IsValid() || !Root->TryGetObjectField(TEXT("lignes"), Lines) || !Lines)
	{
		UE_LOG(LogPanSound, Warning, TEXT("Table des voix illisible : %s"), *Path);
		return;
	}
	for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Lines)->Values)
	{
		const TSharedPtr<FJsonObject> Line = Pair.Value.IsValid() ? Pair.Value->AsObject() : nullptr;
		if (!Line.IsValid())
		{
			continue;
		}
		const uint32 Id = KeyToId(TCHAR_TO_UTF8(*Pair.Key));
		if (static_cast<uint32>(Line->GetNumberField(TEXT("id"))) != Id)
		{
			UE_LOG(LogPanSound, Warning, TEXT("Voix %s : id différent de KeyToId, ligne ignorée"), *Pair.Key);
			continue;
		}
		Voices.Add(Id, static_cast<uint32>(Line->GetNumberField(TEXT("voix_ms"))));
		VoiceAssetByLine.Add(Id, Pair.Key);
	}
	UE_LOG(LogPanSound, Log, TEXT("%d voix de P.É.N.É.L.O.P.E. chargées"), VoiceAssetByLine.Num());
}

USoundBase* UPanSoundComponent::FindSound(const FString& AssetPath)
{
	if (const TObjectPtr<USoundBase>* Found = Sounds.Find(AssetPath))
	{
		return *Found;
	}
	if (MissingSounds.Contains(AssetPath))
	{
		return nullptr;
	}
	const FString Name = FPaths::GetBaseFilename(AssetPath);
	USoundBase* Sound = LoadObject<USoundBase>(nullptr, *FString::Printf(TEXT("%s.%s"), *AssetPath, *Name));
	if (!Sound)
	{
		MissingSounds.Add(AssetPath);
		UE_LOG(LogPanSound, Warning, TEXT("Son absent : %s (lancer tools/audio/audio_integrate.py)"), *AssetPath);
		return nullptr;
	}
	Sounds.Add(AssetPath, Sound);
	return Sound;
}

void UPanSoundComponent::PreloadSounds()
{
	for (const SoundCueInfo& Info : kSoundCues)
	{
		const FString Key = UTF8_TO_TCHAR(Info.Key);
		if (Info.NumVariants == 1)
		{
			FindSound(AssetRoot / Key);
		}
		for (int32 V = 1; Info.NumVariants > 1 && V <= Info.NumVariants; ++V)
		{
			FindSound(AssetRoot / FString::Printf(TEXT("%s_%02d"), *Key, V));
		}
	}
	for (const TPair<uint32, FString>& Pair : VoiceAssetByLine)
	{
		FindSound(AssetRoot / TEXT("Voix") / Pair.Value);
	}
}

USoundBase* UPanSoundComponent::SoundFor(const SoundCommand& Command)
{
	if (Command.Cue == CueId::Voice)
	{
		const FString* Name = VoiceAssetByLine.Find(Command.Line);
		return Name ? FindSound(AssetRoot / TEXT("Voix") / *Name) : nullptr;
	}
	const SoundCueInfo* Info = FindCue(Command.Cue);
	if (!Info)
	{
		return nullptr;
	}
	const FString Key = UTF8_TO_TCHAR(Info->Key);
	return FindSound(AssetRoot / (Command.Variant ? FString::Printf(TEXT("%s_%02d"), *Key, Command.Variant) : Key));
}

void UPanSoundComponent::HandleEvent(const GameEvent& Event)
{
	if (!Director || !IsLocalListener())
	{
		return;
	}
	Director->Tick(NowMs());
	Director->OnGameEvent(Event);
	Execute();  // tout de suite, pas à la trame suivante : latence de l'outil
}

void UPanSoundComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Director)
	{
		return;
	}
	if (!IsLocalListener())
	{
		if (bAmbienceStarted)
		{
			Director->StopAll();
			Execute();
			bAmbienceStarted = false;
		}
		return;
	}
	if (!bAmbienceStarted)
	{
		Director->StartHelmetAmbience();
		bAmbienceStarted = true;
	}
	Director->Tick(NowMs());
	UpdateFootsteps(DeltaTime);
	Execute();
}

void UPanSoundComponent::UpdateFootsteps(float DeltaTime)
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Move)
	{
		return;
	}
	// Verticale locale : opposée à la gravité radiale du POC (RadialGravityComponent).
	const FVector Up = -Move->GetGravityDirection();
	const FVector Velocity = Move->Velocity;  // cm/s
	const double Vertical = FVector::DotProduct(Velocity, Up);
	const double Horizontal = (Velocity - Up * Vertical).Size();

	FootstepInput In;
	In.DtMs = static_cast<int32>(DeltaTime * 1000.0f);
	In.bGrounded = Move->IsMovingOnGround();
	In.HorizontalSpeedMmPerS = static_cast<int32>(Horizontal * 10.0);
	In.VerticalSpeedMmPerS = static_cast<int32>(Vertical * 10.0);
	const FootstepEvent Step = Footsteps.Update(In);
	if (Step.Kind != FootstepKind::None)
	{
		Director->OnFootstep(Step, SurfaceUnderFeet());
	}
}

SurfaceKind UPanSoundComponent::SurfaceUnderFeet() const
{
	const ACharacter* Character = Cast<ACharacter>(GetOwner());
	const UCharacterMovementComponent* Move = Character ? Character->GetCharacterMovement() : nullptr;
	if (!Move || !Move->CurrentFloor.IsWalkableFloor())
	{
		return SurfaceKind::Regolith;
	}
	const FHitResult& Hit = Move->CurrentFloor.HitResult;
	const AActor* Actor = Hit.GetActor();
	const UPrimitiveComponent* Component = Hit.GetComponent();
	if ((Actor && Actor->ActorHasTag(MetalSurfaceTag)) || (Component && Component->ComponentHasTag(MetalSurfaceTag)))
	{
		return SurfaceKind::Metal;
	}
	return SurfaceKind::Regolith;
}

void UPanSoundComponent::Execute()
{
	if (!Director)
	{
		return;
	}
	Scratch.clear();
	Director->DrainCommands(Scratch);
	for (const SoundCommand& Command : Scratch)
	{
		ExecuteOne(Command);
	}
	Scratch.clear();
	for (auto It = Playing.CreateIterator(); It; ++It)
	{
		if (!IsValid(It->Value))
		{
			It.RemoveCurrent();  // voix finie (composant détruit automatiquement)
		}
	}
}

void UPanSoundComponent::ExecuteExternal(const std::vector<Pan::Audio::SoundCommand>& Commands)
{
	for (const Pan::Audio::SoundCommand& Command : Commands)
	{
		ExecuteOne(Command);
	}
}

void UPanSoundComponent::ExecuteOne(const SoundCommand& Command)
{
	const float Gain = static_cast<float>(Command.Gain) / 1000.0f;
	const float FadeS = static_cast<float>(Command.FadeMs) / 1000.0f;
	switch (Command.Op)
	{
	case SoundOp::PlayOneShot:
	case SoundOp::StartLoop:
	{
		USoundBase* Sound = SoundFor(Command);
		if (!Sound)
		{
			return;
		}
		// 2D : le son est dans la combinaison, jamais à une position du monde (silence lunaire).
		UAudioComponent* AudioComp = UGameplayStatics::CreateSound2D(this, Sound, MasterVolume, 1.0f, 0.0f, nullptr, false, true);
		if (!AudioComp)
		{
			return;
		}
		const SoundCueInfo* Info = FindCue(Command.Cue);
		if (Info && Info->Channel == SoundChannel::Contact)
		{
			AudioComp->SetLowPassFilterEnabled(true);
			AudioComp->SetLowPassFilterFrequency(static_cast<float>(kContactLowPassHz));
		}
		if (Command.Op == SoundOp::StartLoop && Command.FadeMs > 0)
		{
			AudioComp->FadeIn(FadeS, Gain);
		}
		else
		{
			AudioComp->SetVolumeMultiplier(MasterVolume * Gain);
			AudioComp->Play();
		}
		if (Command.Handle)
		{
			Playing.Add(Command.Handle, AudioComp);
		}
		break;
	}
	case SoundOp::StopLoop:
	{
		TObjectPtr<UAudioComponent> AudioComp;
		if (Playing.RemoveAndCopyValue(Command.Handle, AudioComp) && IsValid(AudioComp))
		{
			if (Command.FadeMs > 0)
			{
				AudioComp->FadeOut(FadeS, 0.0f);
			}
			else
			{
				AudioComp->Stop();
			}
		}
		break;
	}
	case SoundOp::SetGain:
	{
		const TObjectPtr<UAudioComponent>* Found = Playing.Find(Command.Handle);
		if (Found && IsValid(*Found))
		{
			(*Found)->AdjustVolume(FadeS, Gain);
		}
		break;
	}
	}
}

void UPanSoundComponent::DebugPlayCue(const FString& Key)
{
	for (const SoundCueInfo& Info : kSoundCues)
	{
		if (Key.Equals(UTF8_TO_TCHAR(Info.Key)))
		{
			SoundCommand Command;
			Command.Cue = Info.Id;
			Command.Variant = Info.NumVariants > 1 ? 1 : 0;
			ExecuteOne(Command);
			return;
		}
	}
	UE_LOG(LogPanSound, Warning, TEXT("Son inconnu : %s"), *Key);
}

void UPanSoundComponent::DebugEvent(const FString& EventName, int64 Value, int64 Ref)
{
	const GameEventInfo* Info = FindGameEventInfo(TCHAR_TO_UTF8(*EventName));
	if (!Info)
	{
		UE_LOG(LogPanSound, Warning, TEXT("Événement inconnu : %s"), *EventName);
		return;
	}
	GameEvent Event;
	Event.Type = Info->Type;
	Event.Player = LocalPlayer;
	Event.Value = Value;
	Event.Ref = static_cast<uint64>(Ref);
	HandleEvent(Event);
}
