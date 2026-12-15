// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Colle Unreal : composant d'outil posé sur le personnage à pied.
//
// Mince par construction (règle du découpage) : il lit le regard et le sol,
// convertit en repère lune-fixe avec la georeference Cesium, et appelle le cœur
// pur (Pan::CleaningTools::PlayerTools). Il ne décide rien lui-même.
// Écrit dans le cloud, compilé seulement à l'intégration par le fil POC.
//
// Branchements attendus (voir tools/cleaningtools/INTEGRATION.md) :
// - E0-12 : SetEventSink (bus d'événements), et, en solo ou sur l'hôte,
//   SetLocalAuthority (ToolHost + autorité de propreté de E0-1) ;
// - E0-10 : StrokeRouter pour envoyer les passages à l'hôte, puis
//   ReceiveStrokeResult quand le résultat revient ;
// - E0-12 / E0-10 : NextTxSeq, le compteur du canal « transactions » du joueur,
//   partagé avec les achats de E0-4 ;
// - touches : StartPrimary / StopPrimary, SetPrecision, Interact.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "CleaningTools/PanPlayerTools.h"
#include "PanCleaningToolComponent.generated.h"

class ACesiumGeoreference;
class APanDepotActor;

UCLASS(ClassGroup = (Panselinos), meta = (BlueprintSpawnableComponent))
class PANSELINOSPOC_API UPanCleaningToolComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPanCleaningToolComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	/** Action principale (clic gauche / gâchette droite). */
	UFUNCTION(BlueprintCallable, Category = "Outils") void StartPrimary() { bPrimaryHeld = true; }
	UFUNCTION(BlueprintCallable, Category = "Outils") void StopPrimary() { bPrimaryHeld = false; }
	/** Vrai tant que l'action principale est tenue (le personnage garde alors l'allure de l'outil). */
	bool IsPrimaryHeld() const { return bPrimaryHeld; }
	/** Action secondaire : mode précision (liée à partir de l'ère 1, voir PanInputScheme.h). */
	UFUNCTION(BlueprintCallable, Category = "Outils") void SetPrecision(bool bHeld) { bPrecisionHeld = bHeld; }
	/** Interagir : vide la réserve au dépôt le plus proche s'il est à portée. Renvoie vrai si une commande est partie. */
	UFUNCTION(BlueprintCallable, Category = "Outils") bool Interact();
	/** Choix d'un outil depuis la visière (E0-7). */
	UFUNCTION(BlueprintCallable, Category = "Outils") bool EquipTool(uint8 Tool);

	UFUNCTION(BlueprintPure, Category = "Outils") uint8 GetEquippedTool() const;
	UFUNCTION(BlueprintPure, Category = "Outils") int64 GetReserveG() const;
	UFUNCTION(BlueprintPure, Category = "Outils") int64 GetReserveCapacityG() const;
	/** Position de la tête d'outil, pour l'animation. */
	UFUNCTION(BlueprintPure, Category = "Outils") FVector GetHeadWorldLocation() const;

	/** Identifiant stable du joueur (attribué par l'hôte, E0-10/E0-12). */
	UPROPERTY(EditAnywhere, Category = "Outils") int32 PanPlayerId = 1;
	/** Longueur du tracé du regard vers le sol (cm). */
	UPROPERTY(EditAnywhere, Category = "Outils") double AimTraceCm = 600.0;
	/** La tête suit le point visé (retour d'Adrien du 6 décembre 2026) ; false = motif automatique en rangs. */
	UPROPERTY(EditAnywhere, Category = "Outils") bool bFollowAim = true;
	/** Point visé (Unreal) à la dernière trame, et s'il est à portée de la brosse. */
	FVector AimWorld = FVector::ZeroVector;
	bool bAimInReach = false;

	// ---- Branchements C++ (pas de Blueprint : types du cœur) ----

	void SetEventSink(Pan::Contracts::IGameEventSink* InSink) { EventSink = InSink; }
	/** Solo et hôte : traite les passages tout de suite. */
	void SetLocalAuthority(Pan::CleaningTools::ToolHost* InHost, Pan::Contracts::ICleanAuthority* InAuthority) { LocalHost = InHost; LocalAuthority = InAuthority; }
	/** Coop : envoie le passage à l'hôte (E0-10). Prioritaire sur l'autorité locale. */
	TFunction<void(const Pan::Contracts::CleanStroke&)> StrokeRouter;
	/** Coop : envoie la commande de dépôt à l'hôte (E0-10). Sans routeur, appel direct du dépôt (solo). */
	TFunction<void(const Pan::Contracts::CommandId&, APanDepotActor*)> UnloadRouter;
	/** Compteur du canal « transactions » du joueur, partagé avec E0-4. */
	TFunction<uint32()> NextTxSeq;
	/** Horloge de partie de l'hôte (ms) ; sans elle, horloge locale. */
	TFunction<int64()> GameClockMs;
	/** Économie vue de ce joueur (E0-4), relue par RefreshEconomy. */
	void SetEconomy(const Pan::Contracts::IEconomyAuthority* InEconomy) { Economy = InEconomy; }
	/** À appeler après chaque achat (événement « achat ») : déblocages, multiplicateurs, outil auto. */
	void RefreshEconomy();

	void ReceiveStrokeResult(const Pan::Contracts::CleanResult& Result);
	void ReceiveReserveFromHost(int64 AmountG);

	Pan::CleaningTools::PlayerTools* GetCore() const { return Core.Get(); }

	/** Lit PanselinosPOC/Data/Balance/ere0.json ; à défaut, valeurs de référence du GDD (avec un avertissement). */
	static Pan::CleaningTools::ToolBalance LoadToolBalance();

private:
	bool ToMoonFixed(const FVector& Unreal, Pan::Contracts::Vec3d& Out) const;
	int64 NowMs() const;

	TUniquePtr<Pan::CleaningTools::PlayerTools> Core;
	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;
	Pan::Contracts::IGameEventSink* EventSink = nullptr;
	Pan::CleaningTools::ToolHost* LocalHost = nullptr;
	Pan::Contracts::ICleanAuthority* LocalAuthority = nullptr;
	const Pan::Contracts::IEconomyAuthority* Economy = nullptr;
	std::vector<Pan::Contracts::CleanStroke> Pending;
	bool bPrimaryHeld = false;
	bool bPrecisionHeld = false;
	double LocalClockMs = 0.0;
	uint32 FallbackTxSeq = 1;
};
