// Pansélinos - Carte et globe (lot E0-19) : widget Slate.
// NON COMPILÉ DANS LE CLOUD (voir tools/map/INTEGRATION.md).
//
// Dessine une trame du cœur (Pan::Map::MapFrame) : l'image (texture de
// UPanMapComponent), le graticule, les repères, l'échelle, les chiffres et
// l'aide de touche. Mise en page de la maquette (tools/map/maquette.py) :
// carte à gauche, panneau de chiffres et légende à droite. Ne reçoit aucune
// entrée (la marche continue pendant que la carte est ouverte).
#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"
#include "Map/PanMapModel.h"

#include <vector>

class UTexture2D;

struct FPanMapDisplay
{
	bool bVisible = false;
	bool bGlobe = false;
	bool bRound = true;
	Pan::Map::MapFrame Frame;
	/** Graticule de la trame (pixels de l'image), calculé par le composant. */
	std::vector<std::vector<float>> Graticule;
	TWeakObjectPtr<UTexture2D> Texture;
};

class SPanMap : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SPanMap) {}
		SLATE_ARGUMENT(TSharedPtr<FPanMapDisplay>, Display)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(1920.0, 1080.0); }
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

private:
	TSharedPtr<FPanMapDisplay> Display;
	mutable FSlateBrush ImageBrush;
};
