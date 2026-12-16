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
namespace Pan::Hq { class HqAuthority; }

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

	// ---- Hub (intégration vague 3) ----
	/** Économie vue par les outils (E0-3) : un outil ou une machine qui arrive en capsule (E0-18)
	 *  ne sert qu'une fois la capsule posée (IsNodeDelivered). Sans QG : l'économie elle-même. */
	const Pan::Contracts::IEconomyAuthority* GetToolEconomy() const;
	/** Le QG de la partie (hôte et solo), posé par APanHubActor ; nul pour le retirer. */
	/** bResync = false à la fermeture du monde : rééquiper les outils publierait sur un bus dont les abonnés sont déjà détruits. */
	void SetHq(const Pan::Hq::HqAuthority* InHq, bool bResync = true);
	const Pan::Hq::HqAuthority* GetHq() const { return Hq; }
	/** Après une livraison (capsule posée) : les outils relisent l'économie. */
	void ResyncTools();

private:
	struct FSink;
	struct FToolEconomyView;
	TUniquePtr<Pan::Contracts::GameEventBus> Bus;
	TSharedPtr<FToolEconomyView> ToolEconomy;
	const Pan::Hq::HqAuthority* Hq = nullptr;
	TSharedPtr<Pan::Economy::EconomyAuthority> Economy; // partagé : type incomplet ici
	TSharedPtr<Pan::CleaningTools::ToolHost> Tools;
	TSharedPtr<FSink> PurchaseSink;
	bool bTelemetry = false;
	bool bSessionStarted = false;
};
