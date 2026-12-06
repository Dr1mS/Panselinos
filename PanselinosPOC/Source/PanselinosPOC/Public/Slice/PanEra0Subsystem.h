// Pansélinos - E0-12 : la partie de l'ère 0 dans un monde Unreal.
// Un sous-système de monde (il existe avant le BeginPlay de tout acteur) possède le bus d'événements
// (contrat 6), et, sur l'hôte ou en solo, l'économie (E0-4) et l'hôte des outils (E0-3). La
// propreté (E0-1) reste dans APanCleaningNet, seul écrivain de l'état du masque.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include <cstdint>

#include "PanEra0Subsystem.generated.h"

namespace Pan::Contracts { class GameEventBus; class IEconomyAuthority; struct GameEvent; }
namespace Pan::Economy { class EconomyAuthority; }
namespace Pan::CleaningTools { class ToolHost; }

UCLASS()
class PANSELINOSPOC_API UPanEra0Subsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	UPanEra0Subsystem();
	virtual ~UPanEra0Subsystem() override;

	static UPanEra0Subsystem* Get(const UWorld* World);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;

	/** Bus de la partie (sur chaque machine). */
	Pan::Contracts::GameEventBus& GetBus() const { return *Bus; }
	/** Économie qui fait foi (hôte et solo), nulle sur un client tant que E0-10 ne la réplique pas. */
	Pan::Economy::EconomyAuthority* GetEconomy() const;
	/** Hôte des outils (hôte et solo) : limites des passages et réserves qui font foi. */
	Pan::CleaningTools::ToolHost* GetToolHost() const { return Tools.Get(); }
	/** Horloge de la partie (ms depuis le début du monde). */
	int64 NowMs() const;
	/** Publie un événement daté maintenant (Player 0 = équipe). */
	void Publish(uint16 Type, uint32 Player, int64 Value = 0, uint64 Ref = 0);
	/** Hôte / solo : publie session_debut une fois, quand le joueur local est branché. */
	void StartSessionOnce();

private:
	struct FSink;
	TUniquePtr<Pan::Contracts::GameEventBus> Bus;
	TSharedPtr<Pan::Economy::EconomyAuthority> Economy; // partagé : type incomplet ici
	TSharedPtr<Pan::CleaningTools::ToolHost> Tools;
	TSharedPtr<FSink> PurchaseSink;
	bool bTelemetry = false;
	bool bSessionStarted = false;
};
