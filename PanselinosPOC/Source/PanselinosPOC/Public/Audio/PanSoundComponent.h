// Pansélinos - Son de l'ère 0 (lot E0-9) : colle Unreal.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "Audio/PanFootsteps.h"
#include "Audio/PanSoundDirector.h"

#include "PanSoundComponent.generated.h"

class UAudioComponent;
class USoundBase;
class UPanSoundComponent;

/** Récepteur du bus d'événements (contrat 6) qui renvoie vers le composant. */
class FPanSoundEventSink final : public Pan::Contracts::IGameEventSink
{
public:
	UPanSoundComponent* Owner = nullptr;
	virtual void OnGameEvent(const Pan::Contracts::GameEvent& Event) override;
};

/**
 * Son du joueur local, à poser sur le personnage (lot E0-9).
 *
 * Silence lunaire (GDD §6) : tout est joué en 2D, « dans la combinaison » :
 * contacts (pas, outil, caisse du dépôt, filtrés en basses fréquences), casque
 * (respiration, ventilation, bips) et radio (P.É.N.É.L.O.P.E., bips Quindar).
 * Aucun son n'est placé dans le monde, et le composant ne joue rien sur le
 * personnage d'un autre joueur.
 *
 * Les décisions sont prises par Pan::Audio::SoundDirector (C++ pur, testé hors
 * moteur) ; ce composant charge les sons, suit les pas dans CharacterMovement
 * et exécute les ordres. Intégration : voir tools/audio/INTEGRATION.md.
 */
UCLASS(ClassGroup = (Panselinos), meta = (BlueprintSpawnableComponent))
class PANSELINOSPOC_API UPanSoundComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPanSoundComponent();

	/** Récepteur à abonner au bus d'événements du jeu (sous-système de E0-12). */
	Pan::Contracts::IGameEventSink& GetEventSink() { return Sink; }

	/** Identifiant stable (contrats) du joueur local ; kNoPlayer en partie seule. */
	void SetLocalPlayerId(Pan::Contracts::PlayerId InPlayer);

	/** Débogage : joue un son de la banque par sa clé (« bip_achat », « pas_regolithe »...). */
	UFUNCTION(BlueprintCallable, Category = "Pan|Son")
	void DebugPlayCue(const FString& Key);

	/** Débogage : publie un événement de jeu par son nom stable (« outil_debut », « penelope »...). */
	UFUNCTION(BlueprintCallable, Category = "Pan|Son")
	void DebugEvent(const FString& EventName, int64 Value, int64 Ref);

	/** Dossier des sons importés par tools/audio/audio_integrate.py. */
	UPROPERTY(EditAnywhere, Category = "Pan|Son")
	FString AssetRoot = TEXT("/Game/Audio/Ere0");

	/** Table des voix écrite par tools/audio/make_voice.py, relative au dossier du projet. */
	UPROPERTY(EditAnywhere, Category = "Pan|Son")
	FString VoiceTablePath = TEXT("Data/Audio/voix_penelope.json");

	/** Étiquette (acteur ou composant) d'un sol métallique : plateforme du dépôt (Proposition). */
	UPROPERTY(EditAnywhere, Category = "Pan|Son")
	FName MetalSurfaceTag = TEXT("Pan.Surface.Metal");

	UPROPERTY(EditAnywhere, Category = "Pan|Son", meta = (ClampMin = "0.0", ClampMax = "2.0"))
	float MasterVolume = 1.0f;

	/** Ordres venus d'un autre module (sons du hub, E0-21 : poignées à partir de 0x48000000). */
	void ExecuteExternal(const std::vector<Pan::Audio::SoundCommand>& Commands);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	friend class FPanSoundEventSink;

	void HandleEvent(const Pan::Contracts::GameEvent& Event);
	bool IsLocalListener() const;
	int64 NowMs() const;
	void RebuildDirector();
	void LoadVoiceTable();
	void PreloadSounds();
	USoundBase* FindSound(const FString& AssetPath);
	USoundBase* SoundFor(const Pan::Audio::SoundCommand& Command);
	void Execute();
	void ExecuteOne(const Pan::Audio::SoundCommand& Command);
	void UpdateFootsteps(float DeltaTime);
	Pan::Audio::SurfaceKind SurfaceUnderFeet() const;

	FPanSoundEventSink Sink;
	TUniquePtr<Pan::Audio::SoundDirector> Director;
	Pan::Audio::VoiceBank Voices;
	Pan::Audio::FootstepTracker Footsteps;
	Pan::Contracts::PlayerId LocalPlayer = Pan::Contracts::kNoPlayer;
	TMap<uint32, FString> VoiceAssetByLine;
	TSet<FString> MissingSounds;
	std::vector<Pan::Audio::SoundCommand> Scratch;
	bool bAmbienceStarted = false;

	UPROPERTY(Transient)
	TMap<FString, TObjectPtr<USoundBase>> Sounds;

	/** Boucles et voix en cours, par poignée du directeur. */
	UPROPERTY(Transient)
	TMap<uint32, TObjectPtr<UAudioComponent>> Playing;
};
