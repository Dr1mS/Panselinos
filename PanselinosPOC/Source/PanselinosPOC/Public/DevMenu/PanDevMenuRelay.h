// Pansélinos - Menu de test (lot E0-13, Proposition : rien de ce menu n'est dans le GDD).
//
// NON COMPILÉ DANS LE CLOUD : le fil POC le compile (tools/devmenu/INTEGRATION.md).
//
// Un relais par joueur, créé par l'hôte (UPanDevMenuSubsystem) avec le contrôleur du joueur pour
// propriétaire, répliqué à ce seul joueur. Il porte :
// - deux RPC fiables à lui (ServerRun / ClientResult), pour que les commandes du menu passent par
//   l'hôte sans toucher à APanPlayerController ni au protocole de la coop (E0-10) ;
// - sur la machine du joueur : la touche F7, le widget SPanDevMenu et ce qui reste local
//   (téléportation, vitesses, Soleil, rendu, 2e joueur), car la position est décidée par le
//   client et la mise en scène n'est pas répliquée.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"

#include <vector>

#include "PanDevMenuRelay.generated.h"

namespace Pan::DevMenu { class MenuModel; struct Activation; struct Command; struct Result; struct ToolOverride; }
class APlayerController;
class SPanDevMenu;
class SWidget;

UCLASS(NotPlaceable)
class PANSELINOSPOC_API APanDevMenuRelay : public AActor
{
	GENERATED_BODY()

public:
	APanDevMenuRelay();
	/** Déclaré ici pour que le code généré ne détruise pas les TUniquePtr de types incomplets. */
	APanDevMenuRelay(FVTableHelper& Helper);
	virtual ~APanDevMenuRelay() override;

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Touche du menu (Proposition : F4 est pris par le HUD de mesure, Tab par la visière). */
	UPROPERTY(EditAnywhere, Category = "Menu de test") FKey MenuKey = EKeys::F7;

	/** Machine du joueur : envoie une commande à l'hôte (exécutée tout de suite sur l'hôte et en solo). */
	void SendCommand(const Pan::DevMenu::Command& Command);

	UFUNCTION(Server, Reliable)
	void ServerRun(const TArray<uint8>& Packet);
	UFUNCTION(Client, Reliable)
	void ClientResult(const TArray<uint8>& Packet);

	/** Réglage de partie demandé par un client (Op : 0 = valeur, 1 = défaut, 2 = toute la partie). */
	UFUNCTION(Server, Reliable)
	void ServerSetTuning(const FString& Id, double Value, uint8 Op);
	/** Client qui arrive : demande la liste des réglages de partie. */
	UFUNCTION(Server, Reliable)
	void ServerRequestTuning();
	/** Liste complète des réglages de partie de l'hôte (« id=valeur » par ligne). */
	UFUNCTION(Client, Reliable)
	void ClientTuning(const FString& Snapshot);

private:
	APlayerController* GetOwningPC() const;
	bool IsLocal() const;

	void TickLocal(float DeltaSeconds);
	void SetOpen(bool bOpen);
	void EnsureWidget();
	void RemoveWidget();
	void BuildMenu();
	void RefreshDynamicOptions();
	void Run(const Pan::DevMenu::Activation& A);
	void ShowResult(const Pan::DevMenu::Result& R);
	void Status(const FString& Text, bool bError = false);

	void ApplySun();
	void ApplySpeeds();
	void ApplyLocalOverrides();
	void TryPendingEquip();
	void RefreshTunings(bool bForce);
	bool PawnFeetMoonFixed(double& X, double& Y, double& Z) const;
	void ConsoleToggle(const TCHAR* On, const TCHAR* Off, bool bOn);

	TSharedPtr<Pan::DevMenu::MenuModel> Model;
	TSharedPtr<SPanDevMenu> Widget;
	TSharedPtr<SWidget> Container;
	bool bBuilt = false;

	/** Lieux de « Aller à » : clé -> (latitude, longitude). */
	TMap<FString, FVector2D> Places;
	uint32 ScrubberNode = 0;

	double WalkFactor = 1.0;
	double FlyFactor = 1.0;
	bool bSpeedTouched = false;
	bool bTickOrdered = false;
	double LunarHour = -1.0;  // < 0 : Soleil du POC tant qu'on n'y touche pas
	double SunCompression = 0.0;
	double SunApplyTimer = 0.0;

	/** Aperçu d'outil demandé par ce joueur, appliqué aussi à son propre catalogue. */
	TUniquePtr<std::vector<Pan::DevMenu::ToolOverride>> LocalOverrides;
	uint64 TuningSignature = 0;
	double TuningRefreshTimer = 0.0;
	uint8 PendingEquipTool = 0;
	double PendingEquipUntil = 0.0;
};
