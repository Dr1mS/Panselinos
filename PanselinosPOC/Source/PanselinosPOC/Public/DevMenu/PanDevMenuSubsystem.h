// Pansélinos - Menu de test (lot E0-13, Proposition : rien de ce menu n'est dans le GDD).
//
// NON COMPILÉ DANS LE CLOUD : le fil POC le compile (tools/devmenu/INTEGRATION.md). Aucune
// classe du POC n'est modifiée : ce sous-système de monde se branche tout seul.
//
// - Sur l'hôte (ou en solo), il crée un relais (APanDevMenuRelay) pour chaque contrôleur qui
//   arrive (FGameModeEvents::GameModePostLoginEvent), et tient l'exécuteur des commandes
//   (Pan::DevMenu::DevHost) branché sur les cœurs de l'ère 0 : économie et hôte des outils
//   (UPanEra0Subsystem), masque de propreté (APanCleaningNet).
// - Chaque trame, sur l'hôte : réserves vendues à mesure, planchers des fonds, aperçu d'outil.
//
// Inerte en Shipping (ShouldCreateSubsystem renvoie faux) et avec -PanNoDevMenu.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "PanDevMenuSubsystem.generated.h"

namespace Pan::DevMenu { class DevHost; class TuningState; struct Command; struct Result; struct MenuContext; }
class AGameModeBase;
class APlayerController;
class APanDevMenuRelay;

DECLARE_LOG_CATEGORY_EXTERN(LogPanDevMenu, Log, All);

UCLASS()
class PANSELINOSPOC_API UPanDevMenuSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UPanDevMenuSubsystem();
	/** Déclaré ici pour que le code généré ne détruise pas le TUniquePtr d'un type incomplet. */
	UPanDevMenuSubsystem(FVTableHelper& Helper);
	virtual ~UPanDevMenuSubsystem() override;

	static UPanDevMenuSubsystem* Get(const UWorld* World);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Hôte ou solo : exécute une commande reçue d'un relais, au nom de l'hôte. */
	Pan::DevMenu::Result ExecuteOnHost(const Pan::DevMenu::Command& Command, const FString& From);

	/** Vrai une fois l'exécuteur branché sur les cœurs de l'hôte (première commande reçue). */
	bool HasHost() const;

	/**
	 * 2e joueur sur ce PC : lance une instance qui rejoint cette partie. En solo, recharge d'abord la
	 * carte en hôte (?listen) et lance l'instance une fois la nouvelle partie prête.
	 */
	void LaunchSecondPlayer(APlayerController* Requester, bool bHidden);

	// --- Réglages (PanDevMenuTuning.h) ---

	/** Réglage changé dans le menu de ce joueur. Local : appliqué ici. Partie : appliqué ici
	 *  (en attendant la liste de l'hôte) et envoyé à l'hôte par le relais. Op : 0 = valeur,
	 *  1 = défaut de ce réglage. */
	void SetTuningFromMenu(APanDevMenuRelay* From, const FString& Id, double Value, uint8 Op);
	/** Remet par défaut les réglages de cette machine. */
	void ResetLocalTunings();
	/** Hôte : change un réglage de partie (Op 0 = valeur, 1 = défaut, 2 = toute la partie) et
	 *  renvoie la liste à tous les joueurs. */
	void SetGameTuningAsHost(const FString& Id, double Value, uint8 Op, const FString& From);
	/** Liste des réglages de partie de l'hôte (« id=valeur » par ligne). */
	FString GameTuningSnapshot() const;
	/** Client : liste reçue de l'hôte (remplace tous les réglages de partie). */
	void ApplyGameTuningSnapshot(const FString& Snapshot);
	/** Valeurs, défauts et disponibilité, pour le menu. */
	void FillTuningViews(Pan::DevMenu::MenuContext& Ctx) const;

private:
	void OnPostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer);
	void EnsureRelay(APlayerController* PC);
	/** Crée ou recâble l'exécuteur sur les cœurs de ce monde (ils apparaissent après le sous-système). */
	bool RefreshHost();
	void SpawnSecondPlayerProcess(bool bHidden) const;
	void LoadTunings();
	void SaveTuningsIfChanged();
	void ApplyTunings();
	void BroadcastGameTunings();
	bool IsClient() const;

	TUniquePtr<Pan::DevMenu::DevHost> Host;
	FDelegateHandle PostLoginHandle;
	TMap<TWeakObjectPtr<APlayerController>, TWeakObjectPtr<APanDevMenuRelay>> Relays;
	double PendingSecondPlayerAt = -1.0;
	double CoresTimer = 0.0;
	bool bPendingHidden = false;

	TUniquePtr<Pan::DevMenu::TuningState> Tunings;
	TArray<bool> TuningAvailable;      // dans l'ordre de TuningDefs()
	TSet<FString> TuningsWritten;      // réglages déjà écrits sur leur cible (à rétablir au défaut si remis)
	uint64 AppliedRevision = MAX_uint64;
	double TuningTimer = 0.0;
	bool bPersistTunings = false;      // faux en essai automatique (-RenderOffscreen) et avec -PanNoReglages
	FString LastSavedTunings;
	FString ClientFileGameTunings;     // client : lignes de partie de son propre fichier, gardées telles quelles
};
