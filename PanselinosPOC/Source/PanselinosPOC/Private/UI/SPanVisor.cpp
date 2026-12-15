// Pansélinos - Visière (lot E0-7, hub : lot E0-20). NON COMPILÉ DANS LE CLOUD : voir tools/ui/INTEGRATION.md.
#include "SPanVisor.h"

#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SSpacer.h"
#include "Widgets/Notifications/SProgressBar.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// Tailles de police (Proposition) à l'échelle 1 de Slate (1080p). L'échelle DPI
	// de l'interface (courbe du projet, par défaut proportionnelle au petit côté
	// de la fenêtre) les agrandit d'un tiers en 1440p.
	constexpr int32 kVisorSmall = 12;
	constexpr int32 kVisorBody = 14;
	constexpr int32 kVisorTitle = 18;
	constexpr int32 kVisorBig = 26;
	// Hauteur réservée à la boussole du hub (E0-20), en haut au centre ; même valeur que APanVisorHUD::DrawCompass.
	constexpr float kCompassBandHeight = 76.f;

	FSlateFontInfo VisorFont(int32 Size, bool bBold)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}
}

void SPanVisor::Construct(const FArguments& InArgs)
{
	Display = InArgs._Display;
	OnSelectNode = InArgs._OnSelectNode;
	OnBuy = InArgs._OnBuy;
	OnEquip = InArgs._OnEquip;
	OnMark = InArgs._OnMark;

	ChildSlot
	[
		SNew(SOverlay)
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Top).Padding(FMargin(28.f, 24.f))
		[
			BuildObjective()
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Top).Padding(FMargin(28.f, 24.f))
		[
			BuildTeam()
		]
		// Sous la boussole (E0-20) : le HUD la dessine en haut au centre, sur kCompassBandHeight.
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Top).Padding(TAttribute<FMargin>::CreateLambda([D = Display]()
		{
			return FMargin(0.f, (D.IsValid() && D->bCompass) ? 24.f + kCompassBandHeight : 24.f);
		}))
		[
			BuildBanners()
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Center).Padding(FMargin(28.f, 0.f))
		[
			BuildToastsAndCodex()
		]
		+ SOverlay::Slot().HAlign(HAlign_Left).VAlign(VAlign_Bottom).Padding(FMargin(28.f, 24.f))
		[
			BuildTool()
		]
		+ SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(28.f, 24.f))
		[
			SNew(SVerticalBox)
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 8.f)
			[
				BuildDelivery()
			]
			+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
			[
				BuildWallet()
			]
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(FMargin(0.f, 0.f, 0.f, 32.f))
		[
			BuildBottomCenter()
		]
		+ SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Center)
		[
			BuildMatrix()
		]
	];
	Refresh();
}

void SPanVisor::Refresh()
{
	if (!Display.IsValid())
	{
		return;
	}
	if (Display->Signature != BuiltSignature || Display->Rows.Num() != BuiltRows)
	{
		RebuildMatrixLists();
	}
}

// ----------------------------------------------------------------------------
// Attributs : le widget relit l'affichage à chaque peinture, sans copie.
// ----------------------------------------------------------------------------

TAttribute<FText> SPanVisor::TextOf(FTextField Field) const
{
	TSharedPtr<const FPanVisorDisplay> D = Display;
	return TAttribute<FText>::CreateLambda([D, Field]() { return D.IsValid() ? (*D).*Field : FText::GetEmpty(); });
}

TAttribute<EVisibility> SPanVisor::ShownIf(FBoolField Field) const
{
	TSharedPtr<const FPanVisorDisplay> D = Display;
	return TAttribute<EVisibility>::CreateLambda([D, Field]()
	{
		return (D.IsValid() && (*D).*Field) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	});
}

TAttribute<EVisibility> SPanVisor::ShownIfText(FTextField Field) const
{
	TSharedPtr<const FPanVisorDisplay> D = Display;
	return TAttribute<EVisibility>::CreateLambda([D, Field]()
	{
		return (D.IsValid() && !((*D).*Field).IsEmpty()) ? EVisibility::HitTestInvisible : EVisibility::Collapsed;
	});
}

TAttribute<FSlateColor> SPanVisor::ColorOf(FColorField Field) const
{
	TSharedPtr<const FPanVisorDisplay> D = Display;
	return TAttribute<FSlateColor>::CreateLambda([D, Field]()
	{
		return FSlateColor(D.IsValid() ? (*D).*Field : PanVisorPalette::Text);
	});
}

TSharedRef<SWidget> SPanVisor::MakeLabel(const TAttribute<FText>& Text, int32 Size, bool bBold, const TAttribute<FSlateColor>& Color, float WrapAt) const
{
	return SNew(STextBlock)
		.Text(Text)
		.Font(VisorFont(Size, bBold))
		.ColorAndOpacity(Color)
		.WrapTextAt(WrapAt)
		.ShadowOffset(FVector2D(1.f, 1.f))
		.ShadowColorAndOpacity(FLinearColor(0.f, 0.f, 0.f, 0.8f));
}

TSharedRef<SWidget> SPanVisor::MakePanel(const TSharedRef<SWidget>& Content) const
{
	return SNew(SBorder)
		.BorderImage(&PanelBrush)
		.Padding(FMargin(14.f, 10.f))
		[
			Content
		];
}

// ----------------------------------------------------------------------------
// Panneaux permanents (aucun n'attrape la souris)
// ----------------------------------------------------------------------------

TSharedRef<SWidget> SPanVisor::BuildObjective()
{
	using namespace PanVisorPalette;
	TSharedPtr<const FPanVisorDisplay> D = Display;
	return SNew(SBox)
		.WidthOverride(420.f)
		.Visibility(ShownIf(&FPanVisorDisplay::bObjective))
		[
			MakePanel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					MakeLabel(TextOf(&FPanVisorDisplay::ObjectiveLabel), kVisorSmall, true, FSlateColor(Accent))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 4.f)
				[
					MakeLabel(TextOf(&FPanVisorDisplay::ObjectiveTitle), kVisorTitle, true, FSlateColor(Text), 390.f)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox)
					.HeightOverride(6.f)
					.Visibility(ShownIf(&FPanVisorDisplay::bObjectiveBar))
					[
						SNew(SProgressBar)
						.Percent_Lambda([D]() { return TOptional<float>(D.IsValid() ? D->ObjectivePercent : 0.f); })
						.FillColorAndOpacity(FSlateColor(Accent))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::ObjectiveProgress))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::ObjectiveProgress), kVisorBody, false, FSlateColor(Text))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::ObjectiveMarker))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::ObjectiveMarker), kVisorBody, false, ColorOf(&FPanVisorDisplay::ObjectiveMarkerColor), 390.f)
					]
				])
		];
}

TSharedRef<SWidget> SPanVisor::BuildTeam()
{
	using namespace PanVisorPalette;
	return SNew(SBox)
		.MinDesiredWidth(300.f)
		.Visibility(ShownIf(&FPanVisorDisplay::bTeam))
		[
			MakePanel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					MakeLabel(TextOf(&FPanVisorDisplay::TeamLabel), kVisorSmall, true, FSlateColor(Accent))
				]
				// Le débit de l'équipe d'abord, en grand (document de gameplay).
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					MakeLabel(TextOf(&FPanVisorDisplay::TeamRate), kVisorBig, true, FSlateColor(Text))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					MakeLabel(TextOf(&FPanVisorDisplay::OwnRate), kVisorBody, false, FSlateColor(Dim))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 4.f, 0.f, 0.f)
				[
					MakeLabel(TextOf(&FPanVisorDisplay::TeamTotal), kVisorBody, false, FSlateColor(Text))
				]
				// « soit 0,000 000 022 363 % de la Lune », tous les zéros (E0-20, décision d'Adrien).
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::MoonShare))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::MoonShare), kVisorSmall, false, FSlateColor(Dim))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::Cell))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::Cell), kVisorSmall, false, FSlateColor(Dim))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::Neighbor))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::Neighbor), kVisorSmall, false, FSlateColor(Dim))
					]
				])
		];
}

TSharedRef<SWidget> SPanVisor::BuildTool()
{
	using namespace PanVisorPalette;
	TSharedPtr<const FPanVisorDisplay> D = Display;
	return SNew(SBox)
		.WidthOverride(360.f)
		.Visibility(ShownIf(&FPanVisorDisplay::bTool))
		[
			MakePanel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					MakeLabel(TextOf(&FPanVisorDisplay::ToolName), kVisorTitle, true, FSlateColor(Text))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 2.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0.f, 0.f, 8.f, 0.f)
					[
						MakeLabel(TextOf(&FPanVisorDisplay::ReserveLabel), kVisorSmall, true, FSlateColor(Dim))
					]
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(SBox).HeightOverride(10.f)
						[
							SNew(SProgressBar)
							.Percent_Lambda([D]() { return TOptional<float>(D.IsValid() ? D->ReservePercent : 0.f); })
							.FillColorAndOpacity(ColorOf(&FPanVisorDisplay::ReserveColor))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8.f, 0.f, 0.f, 0.f)
					[
						MakeLabel(TextOf(&FPanVisorDisplay::Reserve), kVisorBody, true, ColorOf(&FPanVisorDisplay::ReserveColor))
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::ToolHint))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::ToolHint), kVisorBody, false, ColorOf(&FPanVisorDisplay::ReserveColor), 330.f)
					]
				])
		];
}

TSharedRef<SWidget> SPanVisor::BuildWallet()
{
	using namespace PanVisorPalette;
	return SNew(SBox)
		.MinDesiredWidth(300.f)
		.Visibility(ShownIf(&FPanVisorDisplay::bWallet))
		[
			MakePanel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					MakeLabel(TextOf(&FPanVisorDisplay::Credits), kVisorBig, true, FSlateColor(Accent))
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::Others))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::Others), kVisorBody, false, FSlateColor(Dim))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::NextPurchase))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::NextPurchase), kVisorBody, false, ColorOf(&FPanVisorDisplay::NextColor), 440.f)
					]
				])
		];
}

TSharedRef<SWidget> SPanVisor::BuildDelivery()
{
	using namespace PanVisorPalette;
	TSharedPtr<const FPanVisorDisplay> D = Display;
	return SNew(SBox)
		.MinDesiredWidth(300.f)
		.Visibility(ShownIf(&FPanVisorDisplay::bDelivery))
		[
			MakePanel(
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::DeliveryLabel))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::DeliveryLabel), kVisorSmall, true, FSlateColor(Amber))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::DeliveryFlight))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::DeliveryFlight), kVisorBody, true, FSlateColor(Text), 440.f)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::DeliveryEta))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::DeliveryEta), kVisorBody, false, FSlateColor(Dim))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::DeliveryMore))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::DeliveryMore), kVisorSmall, false, FSlateColor(Dim))
					]
				]
				// Pas de tir (près d'un point de vente) : fusée en service et sa charge.
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::DeliveryPad))
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right)
						[
							MakeLabel(TextOf(&FPanVisorDisplay::DeliveryPad), kVisorBody, false, FSlateColor(Amber))
						]
						+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 3.f, 0.f, 0.f)
						[
							SNew(SBox).HeightOverride(8.f).Visibility(ShownIf(&FPanVisorDisplay::bDeliveryPadGauge))
							[
								SNew(SProgressBar)
								.Percent_Lambda([D]() { return TOptional<float>(D.IsValid() ? D->DeliveryPadPercent : 0.f); })
								.FillColorAndOpacity(FSlateColor(Amber))
							]
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 4.f, 0.f, 0.f)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::DeliverySilo))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::DeliverySilo), kVisorBody, false, ColorOf(&FPanVisorDisplay::DeliverySiloColor), 440.f)
					]
				])
		];
}

TSharedRef<SWidget> SPanVisor::BuildBanners()
{
	using namespace PanVisorPalette;
	return SNew(SVerticalBox)
		.Visibility(EVisibility::HitTestInvisible)
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SBorder)
			.BorderImage(&StrongBrush)
			.Padding(FMargin(18.f, 8.f))
			.Visibility(ShownIf(&FPanVisorDisplay::bHeritage))
			[
				MakeLabel(TextOf(&FPanVisorDisplay::HeritageText), kVisorTitle, false, FSlateColor(Heritage), 720.f)
			]
		]
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 8.f, 0.f, 0.f)
		[
			SNew(SBorder)
			.BorderImage(&StrongBrush)
			.Padding(FMargin(22.f, 12.f))
			.Visibility(ShownIf(&FPanVisorDisplay::bEnd))
			[
				MakeLabel(TextOf(&FPanVisorDisplay::EndText), kVisorBig, true, FSlateColor(Good), 820.f)
			]
		];
}

TSharedRef<SWidget> SPanVisor::BuildToastsAndCodex()
{
	using namespace PanVisorPalette;
	TSharedPtr<const FPanVisorDisplay> D = Display;
	TSharedRef<SVerticalBox> Box = SNew(SVerticalBox).Visibility(EVisibility::HitTestInvisible);
	for (int32 I = 0; I < FPanVisorDisplay::MaxToasts; ++I)
	{
		Box->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(SBorder)
			.BorderImage(&PanelBrush)
			.Padding(FMargin(12.f, 6.f))
			.Visibility_Lambda([D, I]() { return (D.IsValid() && I < D->NumToasts) ? EVisibility::HitTestInvisible : EVisibility::Collapsed; })
			[
				SNew(STextBlock)
				.Font(VisorFont(kVisorBody, false))
				.WrapTextAt(360.f)
				.Text_Lambda([D, I]() { return (D.IsValid() && I < D->NumToasts) ? D->Toasts[I] : FText::GetEmpty(); })
				.ColorAndOpacity_Lambda([D, I]() { return FSlateColor((D.IsValid() && I < D->NumToasts) ? D->ToastColors[I] : Text); })
			]
		];
	}
	Box->AddSlot().AutoHeight().HAlign(HAlign_Right).Padding(0.f, 10.f, 0.f, 0.f)
	[
		SNew(SBox)
		.WidthOverride(380.f)
		.Visibility(ShownIf(&FPanVisorDisplay::bCodex))
		[
			SNew(SBorder)
			.BorderImage(&StrongBrush)
			.Padding(FMargin(14.f, 10.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					MakeLabel(TextOf(&FPanVisorDisplay::CodexLabel), kVisorSmall, true, FSlateColor(Heritage))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 6.f)
				[
					MakeLabel(TextOf(&FPanVisorDisplay::CodexTitle), kVisorTitle, true, FSlateColor(Text), 350.f)
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					MakeLabel(TextOf(&FPanVisorDisplay::CodexBody), kVisorBody, false, FSlateColor(Dim), 350.f)
				]
			]
		]
	];
	return Box;
}

TSharedRef<SWidget> SPanVisor::BuildBottomCenter()
{
	using namespace PanVisorPalette;
	return SNew(SVerticalBox)
		.Visibility(EVisibility::HitTestInvisible)
		// Sous-titre de P.É.N.É.L.O.P.E. : nom en accent, texte clair, fond sombre.
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center)
		[
			SNew(SBox)
			.MaxDesiredWidth(900.f)
			.Visibility(ShownIf(&FPanVisorDisplay::bLine))
			[
				SNew(SBorder)
				.BorderImage(&StrongBrush)
				.Padding(FMargin(16.f, 8.f))
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeLabel(TextOf(&FPanVisorDisplay::Speaker), kVisorSmall, true, FSlateColor(Accent))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						MakeLabel(TextOf(&FPanVisorDisplay::LineText), kVisorTitle, false, FSlateColor(Text), 868.f)
					]
				]
			]
		]
		// Une seule aide de touche à la fois (leçon MoonScape : peu de touches, on sait quoi faire).
		+ SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0.f, 10.f, 0.f, 0.f)
		[
			SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::KeyHint))
			[
				MakeLabel(TextOf(&FPanVisorDisplay::KeyHint), kVisorBody, true, FSlateColor(Text))
			]
		];
}

// ----------------------------------------------------------------------------
// Écran de la Matrice : le seul panneau qui prend la souris
// ----------------------------------------------------------------------------

TSharedRef<SWidget> SPanVisor::BuildMatrix()
{
	using namespace PanVisorPalette;
	TSharedPtr<const FPanVisorDisplay> D = Display;
	return SNew(SBox)
		.WidthOverride(860.f)
		.MaxDesiredHeight(900.f)
		.Visibility_Lambda([D]() { return (D.IsValid() && D->bMatrix) ? EVisibility::Visible : EVisibility::Collapsed; })
		[
			SNew(SBorder)
			.BorderImage(&StrongBrush)
			.Padding(FMargin(22.f, 18.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f)
					[
						MakeLabel(TextOf(&FPanVisorDisplay::MatrixTitle), kVisorTitle, true, FSlateColor(Accent))
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						MakeLabel(TextOf(&FPanVisorDisplay::MatrixBalance), kVisorBody, true, FSlateColor(Text))
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 2.f, 0.f, 10.f)
				[
					MakeLabel(TextOf(&FPanVisorDisplay::MatrixLegend), kVisorSmall, false, FSlateColor(Dim), 816.f)
				]
				// Hub (E0-20) : où l'on achète (« Achat au mur d'équipement du QG · 230 m »).
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 10.f)
				[
					SNew(SBox).Visibility(ShownIfText(&FPanVisorDisplay::WallHint))
					[
						MakeLabel(TextOf(&FPanVisorDisplay::WallHint), kVisorBody, true, FSlateColor(Amber), 816.f)
					]
				]
				// Choix de l'outil : aucun outil n'a sa touche, on choisit ici (E0-3).
				+ SVerticalBox::Slot().AutoHeight()
				[
					MakeLabel(TextOf(&FPanVisorDisplay::ToolsLabel), kVisorSmall, true, FSlateColor(Dim))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 4.f, 0.f, 12.f)
				[
					SAssignNew(ToolsBox, SVerticalBox)
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SAssignNew(RowsScroll, SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(RowsBox, SVerticalBox)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 12.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						MakeLabel(TextOf(&FPanVisorDisplay::SelectedStatus), kVisorBody, false, FSlateColor(Text), 560.f)
					]
					// Hub (E0-20) : marquer l'objectif d'achat (consulter partout, acheter au mur).
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(SButton)
						.IsFocusable(false)
						.ContentPadding(FMargin(16.f, 8.f))
						.Visibility_Lambda([D]() { return (D.IsValid() && !D->MarkLabel.IsEmpty()) ? EVisibility::Visible : EVisibility::Collapsed; })
						.IsEnabled_Lambda([D]() { return D.IsValid() && D->bCanMark; })
						.OnClicked_Lambda([this]()
						{
							OnMark.ExecuteIfBound();
							return FReply::Handled();
						})
						[
							MakeLabel(TextOf(&FPanVisorDisplay::MarkLabel), kVisorBody, true, FSlateColor(FLinearColor::Black))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f)
					[
						SNew(SButton)
						.IsFocusable(false)
						.ContentPadding(FMargin(22.f, 8.f))
						.Visibility_Lambda([D]() { return (D.IsValid() && D->bConsultOnly) ? EVisibility::Collapsed : EVisibility::Visible; })
						.IsEnabled_Lambda([D]() { return D.IsValid() && D->bCanBuy; })
						.OnClicked_Lambda([this]()
						{
							OnBuy.ExecuteIfBound();
							return FReply::Handled();
						})
						[
							MakeLabel(TextOf(&FPanVisorDisplay::BuyLabel), kVisorTitle, true, FSlateColor(FLinearColor::Black))
						]
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						MakeLabel(TextOf(&FPanVisorDisplay::CloseHint), kVisorSmall, false, FSlateColor(Dim))
					]
				]
			]
		];
}

void SPanVisor::RebuildMatrixLists()
{
	using namespace PanVisorPalette;
	if (!Display.IsValid() || !RowsBox.IsValid() || !ToolsBox.IsValid())
	{
		return;
	}
	BuiltSignature = Display->Signature;
	BuiltRows = Display->Rows.Num();
	TSharedPtr<const FPanVisorDisplay> D = Display;

	ToolsBox->ClearChildren();
	TSharedRef<SHorizontalBox> ToolLine = SNew(SHorizontalBox);
	for (int32 I = 0; I < Display->Tools.Num(); ++I)
	{
		const uint8 Tool = Display->Tools[I].Tool;
		auto ToolAt = [D, I]() -> const FPanVisorToolDisplay* { return (D.IsValid() && D->Tools.IsValidIndex(I)) ? &D->Tools[I] : nullptr; };
		ToolLine->AddSlot().FillWidth(1.f).Padding(0.f, 0.f, 8.f, 0.f)
		[
			SNew(SButton)
			.IsFocusable(false)
			.ContentPadding(FMargin(10.f, 6.f))
			.IsEnabled_Lambda([ToolAt]() { const FPanVisorToolDisplay* T = ToolAt(); return T && T->bUnlocked && !T->bEquipped; })
			.OnClicked_Lambda([this, Tool]()
			{
				OnEquip.ExecuteIfBound(Tool);
				return FReply::Handled();
			})
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(VisorFont(kVisorSmall, true))
					.Text_Lambda([ToolAt]() { const FPanVisorToolDisplay* T = ToolAt(); return T ? T->Name : FText::GetEmpty(); })
					.ColorAndOpacity_Lambda([ToolAt]()
					{
						const FPanVisorToolDisplay* T = ToolAt();
						return FSlateColor(!T || !T->bUnlocked ? Dim : (T->bEquipped ? Accent : FLinearColor::Black));
					})
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(STextBlock).Font(VisorFont(kVisorSmall, false))
					.Text_Lambda([ToolAt]() { const FPanVisorToolDisplay* T = ToolAt(); return T ? T->Detail : FText::GetEmpty(); })
					.ColorAndOpacity(FSlateColor(Dim))
				]
			]
		];
	}
	ToolsBox->AddSlot().AutoHeight()[ToolLine];

	RowsBox->ClearChildren();
	TSharedPtr<SWidget> Highlighted;
	for (int32 I = 0; I < Display->Rows.Num(); ++I)
	{
		const uint32 Node = Display->Rows[I].Node;
		TSharedPtr<SWidget> RowWidget;
		auto RowAt = [D, I]() -> const FPanVisorRowDisplay* { return (D.IsValid() && D->Rows.IsValidIndex(I)) ? &D->Rows[I] : nullptr; };
		RowsBox->AddSlot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)
		[
			SAssignNew(RowWidget, SButton)
			.IsFocusable(false)
			.ContentPadding(FMargin(10.f, 5.f))
			.ButtonColorAndOpacity_Lambda([RowAt]()
			{
				const FPanVisorRowDisplay* R = RowAt();
				if (R && R->bSelected) return FLinearColor(0.30f, 0.52f, 0.80f, 0.95f);
				if (R && R->bHighlighted) return FLinearColor(0.20f, 0.34f, 0.52f, 0.90f);
				return FLinearColor(0.08f, 0.09f, 0.11f, 0.85f);
			})
			.OnClicked_Lambda([this, Node]()
			{
				OnSelectNode.ExecuteIfBound(Node);
				return FReply::Handled();
			})
			[
				// Deux lignes par nœud : nom et coût, puis effet et état (« Nécessite : ... »).
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(VisorFont(kVisorBody, true))
						.Text_Lambda([RowAt]() { const FPanVisorRowDisplay* R = RowAt(); return R ? R->Name : FText::GetEmpty(); })
						.ColorAndOpacity_Lambda([RowAt]()
						{
							const FPanVisorRowDisplay* R = RowAt();
							if (R && R->bMarked && !R->bPurchased) return FSlateColor(Amber);  // marqué (E0-20)
							return FSlateColor(!R || R->bLocked || R->bPurchased ? Dim : Text);
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(VisorFont(kVisorBody, true))
						.Text_Lambda([RowAt]() { const FPanVisorRowDisplay* R = RowAt(); return R ? R->Cost : FText::GetEmpty(); })
						.ColorAndOpacity_Lambda([RowAt]()
						{
							const FPanVisorRowDisplay* R = RowAt();
							return FSlateColor(R && R->bAffordable && !R->bPurchased ? Good : Dim);
						})
					]
				]
				+ SVerticalBox::Slot().AutoHeight()
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Font(VisorFont(kVisorSmall, false)).ColorAndOpacity(FSlateColor(Dim))
						.Text_Lambda([RowAt]() { const FPanVisorRowDisplay* R = RowAt(); return R ? R->Effect : FText::GetEmpty(); })
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12.f, 0.f, 0.f, 0.f)
					[
						SNew(STextBlock).Font(VisorFont(kVisorSmall, true))
						.Text_Lambda([RowAt]() { const FPanVisorRowDisplay* R = RowAt(); return R ? R->Status : FText::GetEmpty(); })
						.ColorAndOpacity_Lambda([RowAt]() { const FPanVisorRowDisplay* R = RowAt(); return FSlateColor(R ? R->StatusColor : Dim); })
					]
				]
			]
		];
		if (Display->Rows[I].bHighlighted) Highlighted = RowWidget;
	}
	// Le prochain achat conseillé toujours visible à l'ouverture, même en bas de liste.
	if (Highlighted.IsValid() && RowsScroll.IsValid())
	{
		RowsScroll->ScrollDescendantIntoView(Highlighted, false, EDescendantScrollDestination::Center);
	}
}
