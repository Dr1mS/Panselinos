// Pansélinos - Carte et globe (lot E0-19) : globe holographique du QG.
//
// NON COMPILÉ DANS LE CLOUD (tools/map/INTEGRATION.md). E0-18 le pose dans le
// hall du QG (Proposition : sur la table centrale, 1,2 m de diamètre).
//
// Au repos, la Lune tourne lentement au-dessus de la table, zones propres en
// blanc (texture équirectangulaire de UPanMapSubsystem). Un joueur à portée
// appuie sur E : l'affichage du globe s'ouvre chez lui (UPanMapComponent en mode
// globe : glisser pour tourner, molette pour zoomer jusqu'à la carte locale,
// F pour revenir sur le QG). Sous 300 km de large, la sphère s'efface et la
// carte à plat prend le relais (HqGlobe::ShowAs3DGlobe).
// Chaque joueur voit le globe tourner à sa façon : rien n'est répliqué (Proposition).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "InputCoreTypes.h"

#include "PanHqGlobeActor.generated.h"

class UStaticMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

UCLASS()
class PANSELINOSPOC_API APanHqGlobeActor : public AActor
{
	GENERATED_BODY()

public:
	APanHqGlobeActor();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Le joueur (position Unreal) est-il assez près pour consulter le globe ? */
	bool IsInReach(const FVector& PlayerLocation) const;
	/** Vue du joueur local qui consulte (centre, globe 3D ou carte à plat). */
	void SetView(double CenterLatDeg, double CenterLonDeg, bool bShow3D);

	/** Matériau de l'hologramme : paramètre texture « Coverage » (R = propreté), scalaire « Opacity ».
	 *  Sans lui : matériau de base du moteur, sans les zones propres (Proposition, à faire par E0-21). */
	UPROPERTY(EditAnywhere, Category = "Globe") TObjectPtr<UMaterialInterface> HologramMaterial;
	UPROPERTY(EditAnywhere, Category = "Globe") float DiameterM = 1.2f;
	/** Portée de consultation (m, Proposition). */
	UPROPERTY(EditAnywhere, Category = "Globe") float InteractRadiusM = 3.0f;
	/** S'éloigner au-delà referme la consultation (m, Proposition). */
	UPROPERTY(EditAnywhere, Category = "Globe") float CloseRadiusM = 6.0f;
	/** Rotation au repos (degrés par seconde, Proposition : un tour en 2 min). */
	UPROPERTY(EditAnywhere, Category = "Globe") float IdleSpinDegPerS = 3.0f;
	UPROPERTY(EditAnywhere, Category = "Globe") bool bPollKeys = true;
	UPROPERTY(EditAnywhere, Category = "Globe") FKey InteractKey = EKeys::E;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> Sphere;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;

	double SpinDeg = 0.0;
	bool bViewedLocally = false;
	double ViewLatDeg = 0.0;
	double ViewLonDeg = 0.0;
	bool bShow3D = true;
};
