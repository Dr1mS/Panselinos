// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Colle Unreal : l'acteur dépôt et son pylône lumineux.
//
// Le dépôt qui fait foi (Pan::Depot::Depot) vit sur l'hôte ; sur les autres
// machines, l'acteur ne sert qu'à l'affichage et à la portée. Le pylône est un
// faisceau de kPylonHeightM (100 m, Proposition) dont la largeur suit la
// distance à la caméra locale pour garder kPylonMinPixels à l'écran
// (document de gameplay : visible au-delà de l'horizon).
//
// Assets : formes de base du moteur et matériau M_PanDepotBeam créé par
// tools/cleaningtools/cleaningtools_integrate.py (aucun .uasset fait à la main).
// Écrit dans le cloud, compilé seulement à l'intégration par le fil POC.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Depot/PanDepot.h"
#include "PanDepotActor.generated.h"

class ACesiumGeoreference;
class UPointLightComponent;
class UStaticMeshComponent;

UCLASS()
class PANSELINOSPOC_API APanDepotActor : public AActor
{
	GENERATED_BODY()

public:
	APanDepotActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Clé du dépôt (Data/, journaux) ; l'identifiant est KeyToId(clé). */
	UPROPERTY(EditAnywhere, Category = "Dépôt") FString DepotKey = TEXT("depot_tranquillite");
	/** Portée de l'interaction (m, Proposition). */
	UPROPERTY(EditAnywhere, Category = "Dépôt") double InteractRadiusM = 4.0;

	/** Économie de la Vérité (E0-4), à fournir sur l'hôte par E0-12. */
	void SetEconomy(Pan::Contracts::IEconomyAuthority* InEconomy) { Economy = InEconomy; }

	/** Le joueur (position Unreal) est-il à portée ? */
	bool IsInReach(const FVector& PlayerLocation) const;

	/** Hôte seulement : traite la commande « vider ma réserve ». Le résultat
	 *  part au joueur (E0-10), qui recale sa réserve à zéro. */
	Pan::Depot::UnloadResult HostUnload(const Pan::Contracts::CommandId& Id, int64 NowMs, const FVector& PlayerLocation,
		Pan::CleaningTools::Reserve& PlayerReserve, Pan::Contracts::IGameEventSink* Events);

	const Pan::Depot::Depot* GetCore() const { return Core.Get(); }

private:
	bool ToMoonFixed(const FVector& Unreal, Pan::Contracts::Vec3d& Out) const;
	void UpdateBeamWidth();

	TUniquePtr<Pan::Depot::Depot> Core;
	Pan::Contracts::IEconomyAuthority* Economy = nullptr;

	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Base;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Beam;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> TopLight;
};
