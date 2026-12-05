#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "PanDrivable.generated.h"

/** Commandes du joueur pour une frame, lues par APanPlayerController. */
struct FPanInput
{
	/** X = droite/gauche, Y = avant/arrière, chacun dans [-1, 1]. */
	FVector2D Move = FVector2D::ZeroVector;
	/** Déplacement de la souris pendant la frame (X vers la droite, Y vers le haut). */
	FVector2D Look = FVector2D::ZeroVector;
	bool bUp = false;
	bool bUpPressed = false;
	bool bDown = false;
	bool bBoost = false;
};

UINTERFACE(MinimalAPI)
class UPanDrivable : public UInterface
{
	GENERATED_BODY()
};

/** Ce que le joueur peut piloter : personnage à pied, rover, véhicule volant. */
class PANSELINOSPOC_API IPanDrivable
{
	GENERATED_BODY()

public:
	virtual void PanApplyInput(const FPanInput& Input, float DeltaTime) = 0;
	virtual FString PanModeName() const = 0;
	/** Direction du regard, projetée sur le plan horizontal local (pour garder le cap en changeant de mode). */
	virtual FVector PanHeading() const = 0;
	virtual void PanSetHeading(const FVector& Heading) = 0;
};
