// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Colle Unreal mince autour du directeur du récit (cœur C++17 pur).
//
// NON COMPILÉ DANS LE CLOUD : vérifié à l'intégration par le fil POC (voir
// tools/narrative/INTEGRATION.md). Toute la logique est dans
// NarrativeDirector, testé hors moteur par tools/narrative/.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "Contracts/PanGameEvents.h"
#include "Narrative/PanNarrativeDirector.h"

#include "PanNarrativeComponent.generated.h"

class ACesiumGeoreference;

/**
 * P.É.N.É.L.O.P.E. pour un joueur local : à poser sur le PlayerController local
 * (un par machine). Charge Data/Narrative/ere0.json, la table de chaînes
 * textes_fr.csv et, s'il existe, Data/Audio/voix_penelope.json (durées des voix, E0-9).
 *
 * Branchement normal (E0-12) : InitNarrative(joueur, autorité, bus), puis abonner
 * GetEventSink() à ce bus. Sans appel à InitNarrative, le composant se branche
 * seul sur un bus local au BeginPlay (pratique pour essayer : DebugPublishEvent).
 *
 * Interface (E0-7) : GetObjective et GetSubtitle, ou GetView() en C++ (INarrativeView).
 * Son (E0-9) : événements penelope et bip_radio sur le bus.
 */
UCLASS(ClassGroup = (Pan), meta = (BlueprintSpawnableComponent))
class PANSELINOSPOC_API UPanNarrativeComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPanNarrativeComponent();
	virtual ~UPanNarrativeComponent() override;

	/** Branche le directeur. bAuthority : cette machine tient la chaîne d'objectifs (hôte).
	 *  Output : le bus de la partie (le directeur doit aussi y être abonné, via GetEventSink). */
	void InitNarrative(uint32 LocalPlayerId, bool bAuthority, Pan::Contracts::IGameEventSink* Output);

	/** À abonner au bus d'événements de la partie. nullptr si les données n'ont pas pu être lues. */
	Pan::Contracts::IGameEventSink* GetEventSink() const;
	const Pan::Contracts::INarrativeView* GetView() const;
	Pan::Narrative::NarrativeDirector* GetDirector() const { return Director.Get(); }

	/** Ancre de marqueur (« depot », « chantier »...) en coordonnées Unreal. */
	UFUNCTION(BlueprintCallable, Category = "Pénélope")
	void SetAnchor(FName Key, FVector UnrealLocation);

	/** Objectif courant : titre (table de chaînes), progression (dans l'unité de l'objectif ;
	 *  bAreaUnit : cm², à afficher en m²), marqueur dans le monde, ou écran de la Matrice. */
	UFUNCTION(BlueprintPure, Category = "Pénélope")
	bool GetObjective(FText& Title, int64& Progress, int64& Target, bool& bAreaUnit, bool& bHasMarker, FVector& MarkerLocation, bool& bMatrixMarker) const;

	/** Sous-titre de la ligne en cours et temps restant (s). */
	UFUNCTION(BlueprintPure, Category = "Pénélope")
	bool GetSubtitle(FText& Text, float& RemainingSeconds) const;

	/** Publie un événement sur le bus local (essais sans le reste de la slice). Nom : kGameEventInfos. */
	UFUNCTION(BlueprintCallable, Category = "Pénélope|Débogage")
	void DebugPublishEvent(FName EventName, int32 Player, int64 Value, int64 Ref);

	/** Chemins relatifs au dossier du projet (FPaths::ProjectDir). */
	UPROPERTY(EditAnywhere, Category = "Pénélope")
	FString NarrativeFile = TEXT("Data/Narrative/ere0.json");

	UPROPERTY(EditAnywhere, Category = "Pénélope")
	FString StringTableFile = TEXT("Data/Narrative/textes_fr.csv");

	UPROPERTY(EditAnywhere, Category = "Pénélope")
	FString VoiceFile = TEXT("Data/Audio/voix_penelope.json");

	/** Identifiant de la table de chaînes. */
	static const FName StringTableId;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

private:
	bool LoadData();
	int64 GameTimeMs() const;
	ACesiumGeoreference* FindGeoreference();
	bool ToMoonFixed(const FVector& UnrealLocation, Pan::Contracts::Vec3d& Out);
	bool ToUnreal(const Pan::Contracts::Vec3d& MoonFixed, FVector& Out) const;

	TUniquePtr<Pan::Narrative::NarrativeData> Data;
	TUniquePtr<Pan::Narrative::NarrativeDirector> Director;
	Pan::Contracts::GameEventBus LocalBus;  // utilisé seulement sans InitNarrative
	bool bUsesLocalBus = false;
	TWeakObjectPtr<ACesiumGeoreference> Georeference;
};
