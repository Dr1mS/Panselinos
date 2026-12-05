// Pansélinos - Visière (lot E0-7)
// Widget Slate de la visière, construit en C++ (aucun .uasset).
//
// NON COMPILÉ DANS LE CLOUD : vérifié à l'intégration par le fil POC (voir
// tools/ui/INTEGRATION.md). Le widget ne décide rien : il affiche
// FPanVisorDisplay, que APanVisorHUD remplit 10 fois par seconde à partir de la
// trame du cœur (Pan::Visor::VisorModel), et renvoie les clics au HUD.
//
// Disposition (Proposition, voir tools/ui/README.md) :
//   haut gauche  : objectif courant, progression, repère (que faire maintenant)
//   haut droite  : débit de l'équipe en m²/s d'abord, le sien, total, cellule
//   haut centre  : bandeau patrimonial, bandeau de fin d'ère
//   droite       : messages courts (3 au plus), fiche de codex
//   bas gauche   : outil, réserve et sa consigne
//   bas droite   : Crédits Albédo, autres monnaies, prochain achat
//   bas centre   : sous-titre de P.É.N.É.L.O.P.E., puis une seule aide de touche
//   centre       : écran de la Matrice (touche de la visière)
#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

class SScrollBox;
class SVerticalBox;

/** Une ligne de l'écran de la Matrice, prête à afficher. */
struct FPanVisorRowDisplay
{
	uint32 Node = 0;
	FText Name;
	FText Effect;
	FText Cost;
	FText Status;
	FLinearColor StatusColor = FLinearColor::White;
	bool bHighlighted = false;
	bool bSelected = false;
	bool bPurchased = false;
	bool bLocked = false;
	bool bAffordable = false;
};

struct FPanVisorToolDisplay
{
	uint8 Tool = 0;
	FText Name;
	FText Detail;   // « 0,05 m²/s · Équiper », rendu par le HUD (fmt.point)
	bool bUnlocked = false;
	bool bEquipped = false;
};

/** Tout ce que la visière affiche, déjà rendu en texte. */
struct FPanVisorDisplay
{
	bool bObjective = false;
	FText ObjectiveLabel;
	FText ObjectiveTitle;
	FText ObjectiveProgress;
	FText ObjectiveMarker;
	bool bObjectiveBar = false;
	float ObjectivePercent = 0.f;
	FLinearColor ObjectiveMarkerColor = FLinearColor::White;

	bool bTeam = false;
	FText TeamLabel;
	FText TeamRate;
	FText OwnRate;
	FText TeamTotal;
	FText Cell;
	FText Neighbor;

	bool bTool = false;
	FText ToolName;
	FText ReserveLabel;
	FText Reserve;
	FText ToolHint;
	float ReservePercent = 0.f;
	FLinearColor ReserveColor = FLinearColor::White;

	bool bWallet = false;
	FText Credits;
	FText Others;
	FText NextPurchase;
	FLinearColor NextColor = FLinearColor::White;

	bool bHeritage = false;
	FText HeritageText;
	bool bEnd = false;
	FText EndText;

	bool bLine = false;
	FText Speaker;
	FText LineText;

	static constexpr int32 MaxToasts = 3;
	int32 NumToasts = 0;
	FText Toasts[MaxToasts];
	FLinearColor ToastColors[MaxToasts];

	bool bCodex = false;
	FText CodexLabel;
	FText CodexTitle;
	FText CodexBody;

	FText KeyHint;

	bool bMatrix = false;
	FText MatrixTitle;
	FText MatrixBalance;
	FText MatrixLegend;
	FText ToolsLabel;
	FText BuyLabel;
	FText SelectedStatus;
	FText CloseHint;
	bool bCanBuy = false;
	TArray<FPanVisorRowDisplay> Rows;
	TArray<FPanVisorToolDisplay> Tools;
	uint64 Signature = 0;
};

DECLARE_DELEGATE_OneParam(FOnPanVisorSelectNode, uint32);
DECLARE_DELEGATE(FOnPanVisorBuy);
DECLARE_DELEGATE_OneParam(FOnPanVisorEquip, uint8);

/** Palette de la visière (Proposition) : sobre, lisible sur le sol gris et le ciel noir. */
namespace PanVisorPalette
{
	const FLinearColor Text(0.93f, 0.93f, 0.90f, 1.f);
	const FLinearColor Dim(0.66f, 0.68f, 0.70f, 1.f);
	const FLinearColor Accent(0.47f, 0.76f, 1.0f, 1.f);     // bleu Albédo
	const FLinearColor Good(0.52f, 0.90f, 0.58f, 1.f);
	const FLinearColor Warning(1.0f, 0.70f, 0.26f, 1.f);
	const FLinearColor Heritage(0.93f, 0.82f, 0.60f, 1.f);  // sable, sobre
	const FLinearColor Panel(0.01f, 0.012f, 0.018f, 0.58f);
	const FLinearColor PanelStrong(0.01f, 0.012f, 0.018f, 0.86f);
}

class SPanVisor : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPanVisor) {}
		SLATE_ARGUMENT(TSharedPtr<const FPanVisorDisplay>, Display)
		SLATE_EVENT(FOnPanVisorSelectNode, OnSelectNode)
		SLATE_EVENT(FOnPanVisorBuy, OnBuy)
		SLATE_EVENT(FOnPanVisorEquip, OnEquip)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Après chaque mise à jour de l'affichage : reconstruit les listes de la Matrice si elles ont changé. */
	void Refresh();

private:
	using FTextField = FText FPanVisorDisplay::*;
	using FBoolField = bool FPanVisorDisplay::*;
	using FColorField = FLinearColor FPanVisorDisplay::*;

	TAttribute<FText> TextOf(FTextField Field) const;
	TAttribute<EVisibility> ShownIf(FBoolField Field) const;
	TAttribute<EVisibility> ShownIfText(FTextField Field) const;
	TAttribute<FSlateColor> ColorOf(FColorField Field) const;

	TSharedRef<SWidget> MakeLabel(const TAttribute<FText>& Text, int32 Size, bool bBold, const TAttribute<FSlateColor>& Color, float WrapAt = 0.f) const;
	TSharedRef<SWidget> MakePanel(const TSharedRef<SWidget>& Content) const;

	TSharedRef<SWidget> BuildObjective();
	TSharedRef<SWidget> BuildTeam();
	TSharedRef<SWidget> BuildTool();
	TSharedRef<SWidget> BuildWallet();
	TSharedRef<SWidget> BuildBanners();
	TSharedRef<SWidget> BuildToastsAndCodex();
	TSharedRef<SWidget> BuildBottomCenter();
	TSharedRef<SWidget> BuildMatrix();
	void RebuildMatrixLists();

	TSharedPtr<const FPanVisorDisplay> Display;
	FOnPanVisorSelectNode OnSelectNode;
	FOnPanVisorBuy OnBuy;
	FOnPanVisorEquip OnEquip;

	TSharedPtr<SVerticalBox> RowsBox;
	TSharedPtr<SVerticalBox> ToolsBox;
	TSharedPtr<SScrollBox> RowsScroll;
	uint64 BuiltSignature = 0;
	int32 BuiltRows = -1;

	FSlateColorBrush PanelBrush = FSlateColorBrush(PanVisorPalette::Panel);
	FSlateColorBrush StrongBrush = FSlateColorBrush(PanVisorPalette::PanelStrong);
	FSlateColorBrush WhiteBrush = FSlateColorBrush(FLinearColor::White);
};
