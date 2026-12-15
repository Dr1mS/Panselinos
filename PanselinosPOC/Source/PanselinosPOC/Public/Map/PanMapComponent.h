// Pansélinos - Carte et globe (lot E0-19) : colle Unreal, côté joueur local.
//
// NON COMPILÉ DANS LE CLOUD (tools/map/INTEGRATION.md). La logique est dans
// Pan::Map::PocketMap et Pan::Map::HqGlobe (PanMapModel.h), testés par tools/map/.
//
// Composant du contrôleur du joueur local :
//   - M ou « , » (les deux : c'est la même touche physique en AZERTY et en QWERTY,
//     décision d'Adrien) ouvre et ferme la carte de poche, partout, sans arrêter
//     la marche ni prendre la souris ; la molette zoome tant qu'elle est ouverte ;
//   - le globe du QG (APanHqGlobeActor) emprunte le même affichage en mode globe :
//     glisser pour tourner, molette pour zoomer, F pour revenir sur le QG ;
//   - l'image (relief gris + zones propres en blanc) est refaite quand le cœur le
//     demande (bImageDirty : zoom, déplacement d'un demi-pixel, couverture à 2 Hz
//     au plus), sur le thread du jeu, puis copiée dans une texture ;
//   - le widget Slate SPanMap dessine l'image, les repères, l'échelle et les chiffres.
// N'écrit rien dans la partie : la carte ne fait que lire.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "InputCoreTypes.h"
#include "Async/Future.h"
#include "Map/PanMapView.h"

#include <vector>

#include "PanMapComponent.generated.h"

namespace Pan::Map { class PocketMap; class HqGlobe; struct MapFrame; struct MapInputs; }
class SPanMap;
class SWidget;
class UTexture2D;
class APanHqGlobeActor;
struct FPanMapDisplay;

UCLASS(ClassGroup = (Panselinos), meta = (BlueprintSpawnableComponent))
class PANSELINOSPOC_API UPanMapComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPanMapComponent();
	UPanMapComponent(FVTableHelper& Helper);
	virtual ~UPanMapComponent() override;

	/** Ajoute le composant au contrôleur local s'il n'y est pas (appelé par E0-12 ou par le contrôleur). */
	static UPanMapComponent* EnsureOn(APlayerController* PC);

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	// ---- Commandes (liées par E0-12 aux actions d'entrée ; en attendant, interrogées au Tick) ----

	UFUNCTION(BlueprintCallable, Category = "Carte") void ToggleMap();
	UFUNCTION(BlueprintCallable, Category = "Carte") void ZoomIn();
	UFUNCTION(BlueprintCallable, Category = "Carte") void ZoomOut();

	/** Globe du QG : ouvre l'affichage en mode globe (appelé par APanHqGlobeActor). */
	void OpenGlobe(APanHqGlobeActor* Globe);
	void CloseGlobe();
	bool IsGlobeOpen() const { return Globe.IsValid(); }
	bool IsMapOpen() const;

	UPROPERTY(EditAnywhere, Category = "Carte") bool bPollKeys = true;
	/** Les deux touches de la carte (décision d'Adrien) : même touche physique en AZERTY et en QWERTY. */
	UPROPERTY(EditAnywhere, Category = "Carte") TArray<FKey> MapKeys = { EKeys::M, EKeys::Comma };
	/** Manette (Proposition) : la croix vers le bas, libre dans le POC. */
	UPROPERTY(EditAnywhere, Category = "Carte") FKey MapGamepadKey = EKeys::Gamepad_DPad_Down;
	UPROPERTY(EditAnywhere, Category = "Carte") FKey ZoomInKey = EKeys::MouseScrollUp;
	UPROPERTY(EditAnywhere, Category = "Carte") FKey ZoomOutKey = EKeys::MouseScrollDown;
	/** Globe : revenir sur le QG (Proposition). */
	UPROPERTY(EditAnywhere, Category = "Carte") FKey GlobeRecenterKey = EKeys::F;
	/** Taille de l'image de la carte de poche (px), avant mise à l'échelle de l'écran. */
	UPROPERTY(EditAnywhere, Category = "Carte") int32 PocketImagePx = 720;
	/** Mise à jour des chiffres et des repères (s). */
	UPROPERTY(EditAnywhere, Category = "Carte") float UpdateIntervalS = 0.1f;

	/** Surface nettoyée par le joueur local (cm²) : outils d'E0-3 à l'intégration. Sans elle : non affichée. */
	TFunction<int64()> SelfCleanedCm2;
	/** Sites balisés comptés comme traités (cm²) : E0-8 à l'intégration. Sans elle : 0. */
	TFunction<int64()> HeritageTreatedCm2;
	/** Horloge de partie (ms). Sans elle : temps du monde. */
	TFunction<int64()> GameClockMs;

private:
	void PollKeys();
	void GatherInputs(Pan::Map::MapInputs& In);
	void RebuildImage(const Pan::Map::MapFrame& Frame, bool bRound);
	void Composite(const std::vector<uint8_t>& Relief, const std::vector<uint8_t>& Clean, const Pan::Map::MapViewParams& View, bool bRound);
	void PushDisplay(const Pan::Map::MapFrame& Frame, bool bGlobe);
	void EnsureWidget();
	void RemoveWidget();
	void EnsureTexture(int32 Size);

	TUniquePtr<Pan::Map::PocketMap> Pocket;
	TUniquePtr<Pan::Map::HqGlobe> GlobeModel;
	TWeakObjectPtr<APanHqGlobeActor> Globe;
	TSharedPtr<FPanMapDisplay> Display;
	TSharedPtr<SPanMap> Widget;
	TSharedPtr<SWidget> WidgetContainer;

	TArray<uint8> ImageBGRA;
	// Relief : ~7 ms pour 720 px, ombré dans une tâche de fond ; la propreté (~2 ms) reste sur le
	// thread du jeu, où le masque est écrit. Les deux sont tirés de la même vue, puis assemblés.
	TFuture<std::vector<uint8_t>> ReliefTask;
	bool bReliefRunning = false;
	bool bRebuildWanted = false;
	bool bPendingRound = true;
	Pan::Map::MapViewParams PendingView;
	std::vector<uint8_t> PendingClean;
	Pan::Map::MapViewParams CachedReliefView;
	std::vector<uint8_t> CachedRelief;
	double UpdateTimerS = 1e9;
	double PendingDtS = 0.0;
	FVector2D LastMouse = FVector2D::ZeroVector;
	bool bDragging = false;

	UPROPERTY(Transient) TObjectPtr<UTexture2D> ImageTexture;
};
