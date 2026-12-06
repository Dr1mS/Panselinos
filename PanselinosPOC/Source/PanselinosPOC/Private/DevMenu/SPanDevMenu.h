// Pansélinos - Menu de test (lot E0-13, Proposition) : widget Slate, construit en C++ (aucun .uasset).
//
// NON COMPILÉ DANS LE CLOUD : vérifié à l'intégration par le fil POC (tools/devmenu/INTEGRATION.md).
// Le widget ne décide rien : il affiche Pan::DevMenu::MenuModel et lui passe les touches et les
// clics. APanDevMenuRelay lit ensuite les actions du modèle et les exécute.
//
// Disposition (Proposition) : un panneau à gauche de l'écran, sections en titres, une ligne par
// réglage (libellé à gauche, « ‹ valeur › » à droite), l'aide de la ligne choisie, puis les
// derniers messages de l'hôte. Le panneau garde le focus clavier tant qu'il est ouvert.
#pragma once

#include "CoreMinimal.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "Widgets/SCompoundWidget.h"

namespace Pan::DevMenu { class MenuModel; }
class SScrollBox;
class SVerticalBox;

class SPanDevMenu : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SPanDevMenu) {}
		SLATE_ARGUMENT(TSharedPtr<Pan::DevMenu::MenuModel>, Model)
		/** Le modèle a des actions en attente (touche ou clic). */
		SLATE_EVENT(FSimpleDelegate, OnChanged)
		/** F7 ou Échap. */
		SLATE_EVENT(FSimpleDelegate, OnClose)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Reconstruit les lignes depuis le modèle (après un changement de valeurs ou de messages). */
	void Refresh();

	virtual bool SupportsKeyboardFocus() const override { return true; }
	virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;
	virtual void Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) override;

private:
	TSharedPtr<Pan::DevMenu::MenuModel> Model;
	FSimpleDelegate OnChanged;
	FSimpleDelegate OnClose;
	TSharedPtr<SScrollBox> Scroll;
	TSharedPtr<SVerticalBox> Rows;
	TSharedPtr<SVerticalBox> StatusBox;
	TSharedPtr<SWidget> SelectedRow;
	bool bNeedsRefresh = false;
	bool bScrollPending = false;

	void Changed(bool bScrollToSelection);
};
