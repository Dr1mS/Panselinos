// Pansélinos - Télémétrie de playtest (lot E0-11) : colle Unreal.
//
// Possède le SessionRecorder (cœur C++17 pur) et l'alimente : touches du joueur
// local (préprocesseur d'entrée Slate), vitesse du pion local et images par
// seconde, échantillonnées chaque seconde, événements du bus (E0-12 abonne GetEventSink() au bus de l'ère 0).
// Écrit <Projet>/Saved/Telemetry/session_<date>_<pid>.jsonl.
//
// Désactivée par l'option de ligne de commande -PanNoTelemetry.
// Demande d'intégration : modules Slate et SlateCore (voir tools/ci/INTEGRATION.md).
#pragma once

#include "CoreMinimal.h"
#include "Containers/Ticker.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "Telemetry/PanTelemetry.h"
#include "PanTelemetrySubsystem.generated.h"

class IInputProcessor;

UCLASS()
class PANSELINOSPOC_API UPanTelemetrySubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Deinitialize() override;

	/** Ouvre le journal et commence l'enregistrement. Appelé par le mode de jeu de la slice (E0-12)
	 *  quand le joueur local est connu. SessionKey doit être le même sur toutes les machines de la partie. */
	void StartSession(const FString& SessionKey, const FString& MapName, uint32 LocalPlayerId, bool bIsHost, uint32 PlayersAtStart);

	/** Écrit la ligne de fin et ferme le journal. Appelé aussi par Deinitialize. */
	void EndSession();

	/** À abonner au bus d'événements de l'ère 0. Nul tant qu'aucune session n'est ouverte.
	 *  Le pointeur reste valide jusqu'à Deinitialize, même après EndSession (les événements sont alors ignorés). */
	Pan::Contracts::IGameEventSink* GetEventSink() const;

	bool IsRecording() const;
	FString GetLogPath() const { return LogPath; }

private:
	bool TickSample(float DeltaTime);

	TUniquePtr<Pan::Telemetry::ILogWriter> Writer;
	TUniquePtr<Pan::Telemetry::SessionRecorder> Recorder;
	TSharedPtr<IInputProcessor> InputProcessor;
	FTSTicker::FDelegateHandle TickHandle;
	FString LogPath;
	double SessionStartSeconds = 0.0;
	double LastSampleSeconds = 0.0;
	int32 FramesSinceSample = 0;
};
