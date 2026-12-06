// Pansélinos - Menu de test (lot E0-13, Proposition) : voir SPanDevMenu.h.
#include "SPanDevMenu.h"

#if !UE_BUILD_SHIPPING

#include "DevMenu/PanDevMenuModel.h"

#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace PanDevMenuStyle
{
	const FLinearColor Panel(0.03f, 0.035f, 0.045f, 0.92f);
	const FLinearColor Row(0.0f, 0.0f, 0.0f, 0.0f);
	const FLinearColor RowSelected(0.30f, 0.52f, 0.80f, 0.95f);
	const FLinearColor Text(0.92f, 0.93f, 0.95f, 1.f);
	const FLinearColor Dim(0.55f, 0.58f, 0.62f, 1.f);
	const FLinearColor Accent(1.0f, 0.78f, 0.35f, 1.f);
	const FLinearColor ErrorColor(1.0f, 0.45f, 0.40f, 1.f);
	const FLinearColor Host(0.55f, 0.80f, 1.0f, 1.f);

	FSlateFontInfo Font(int32 Size, bool bBold = false)
	{
		return FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size);
	}

	FText Utf8(const std::string& S)
	{
		return FText::FromString(FString(UTF8_TO_TCHAR(S.c_str())));
	}
}

void SPanDevMenu::Construct(const FArguments& InArgs)
{
	using namespace PanDevMenuStyle;
	Model = InArgs._Model;
	OnChanged = InArgs._OnChanged;
	OnClose = InArgs._OnClose;

	ChildSlot
	.HAlign(HAlign_Left)
	.VAlign(VAlign_Top)
	.Padding(FMargin(24.f, 24.f))
	[
		SNew(SBox)
		.WidthOverride(560.f)
		.MaxDesiredHeight(980.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(Panel)
			.Padding(FMargin(14.f, 12.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
				[
					SNew(STextBlock).Font(Font(14, true)).ColorAndOpacity(FSlateColor(Accent))
					.Text(FText::FromString(TEXT("Menu de test  ·  F7 / Échap pour fermer")))
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(Dim)).AutoWrapText(true)
					.Text(FText::FromString(TEXT("↑ ↓ choisir · ← → changer · Entrée appliquer. Build de développement seulement ; rien de ce menu n'est dans le GDD.")))
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SAssignNew(Scroll, SScrollBox)
					+ SScrollBox::Slot()
					[
						SAssignNew(Rows, SVerticalBox)
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
				[
					SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(Dim)).AutoWrapText(true)
					.Text_Lambda([WeakModel = TWeakPtr<Pan::DevMenu::MenuModel>(Model)]()
					{
						const TSharedPtr<Pan::DevMenu::MenuModel> M = WeakModel.Pin();
						const Pan::DevMenu::Entry* E = M.IsValid() ? M->Selected() : nullptr;
						return E ? Utf8(E->Hint) : FText::GetEmpty();
					})
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
				[
					SAssignNew(StatusBox, SVerticalBox)
				]
			]
		]
	];
	Refresh();
}

void SPanDevMenu::Refresh()
{
	using namespace PanDevMenuStyle;
	using namespace Pan::DevMenu;
	if (!Model.IsValid() || !Rows.IsValid())
	{
		return;
	}
	Rows->ClearChildren();
	SelectedRow.Reset();
	const std::vector<Section>& Sections = Model->Sections();
	for (int32 S = 0; S < int32(Sections.size()); ++S)
	{
		const Section& Sec = Sections[size_t(S)];
		Rows->AddSlot().AutoHeight().Padding(0.f, S == 0 ? 0.f : 10.f, 0.f, 3.f)
		[
			SNew(STextBlock).Font(Font(12, true)).ColorAndOpacity(FSlateColor(Accent)).Text(Utf8(Sec.Title))
		];
		for (int32 I = 0; I < int32(Sec.Entries.size()); ++I)
		{
			const Entry& E = Sec.Entries[size_t(I)];
			if (E.Type == EntryType::Info)
			{
				Rows->AddSlot().AutoHeight().Padding(10.f, 2.f)
				[
					SNew(STextBlock).Font(Font(10)).ColorAndOpacity(FSlateColor(Dim)).AutoWrapText(true).Text(Utf8(E.Label))
				];
				continue;
			}
			const bool bSelected = Model->SelectedSection() == S && Model->SelectedEntry() == I;
			const bool bValue = E.Type == EntryType::Toggle || E.Type == EntryType::Choice || E.Type == EntryType::Slider;
			const FLinearColor LabelColor = !E.bEnabled ? Dim : (bSelected ? FLinearColor::Black : Text);
			TSharedRef<SHorizontalBox> Line = SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Font(Font(11, bSelected)).ColorAndOpacity(FSlateColor(LabelColor)).Text(Utf8(E.Label))
				];
			if (E.bHostOnly)
			{
				Line->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(6.f, 0.f)
				[
					SNew(STextBlock).Font(Font(9)).ColorAndOpacity(FSlateColor(bSelected ? FLinearColor::Black : Host))
					.Text(FText::FromString(TEXT("hôte")))
				];
			}
			if (bValue)
			{
				auto Arrow = [this, S, I, bSelected](int32 Dir)
				{
					return SNew(SButton)
						.IsFocusable(false)
						.ButtonColorAndOpacity(FLinearColor::Transparent)
						.ContentPadding(FMargin(4.f, 0.f))
						.OnClicked_Lambda([this, S, I, Dir]()
						{
							if (Model.IsValid() && Model->ClickAdjust(S, I, Dir)) Changed(false);
							return FReply::Handled();
						})
						[
							SNew(STextBlock).Font(Font(12, true))
							.ColorAndOpacity(FSlateColor(bSelected ? FLinearColor::Black : PanDevMenuStyle::Accent))
							.Text(FText::FromString(Dir < 0 ? TEXT("‹") : TEXT("›")))
						];
				};
				Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[Arrow(-1)];
				Line->AddSlot().AutoWidth().VAlign(VAlign_Center)
				[
					SNew(SBox).MinDesiredWidth(150.f).MaxDesiredWidth(260.f).HAlign(HAlign_Center)
					[
						SNew(STextBlock).Font(Font(11)).ColorAndOpacity(FSlateColor(LabelColor)).Text(Utf8((E.bModified ? std::string("\xE2\x97\x8F ") : std::string()) + MenuModel::ValueText(E)))
					]
				];
				Line->AddSlot().AutoWidth().VAlign(VAlign_Center)[Arrow(+1)];
			}
			TSharedPtr<SWidget> RowWidget;
			Rows->AddSlot().AutoHeight().Padding(0.f, 1.f)
			[
				SAssignNew(RowWidget, SButton)
				.IsFocusable(false)
				.IsEnabled(E.bEnabled)
				.ContentPadding(FMargin(10.f, 3.f))
				.ButtonColorAndOpacity(bSelected ? RowSelected : Row)
				.OnClicked_Lambda([this, S, I]()
				{
					if (Model.IsValid() && Model->Click(S, I)) Changed(false);
					return FReply::Handled();
				})
				[
					Line
				]
			];
			if (bSelected)
			{
				SelectedRow = RowWidget;
			}
		}
	}

	StatusBox->ClearChildren();
	for (const StatusLine& L : Model->Status())
	{
		StatusBox->AddSlot().AutoHeight()
		[
			SNew(STextBlock).Font(Font(10)).AutoWrapText(true)
			.ColorAndOpacity(FSlateColor(L.bError ? ErrorColor : Text))
			.Text(Utf8(L.Text))
		];
	}
}

void SPanDevMenu::Changed(bool bScrollToSelection)
{
	// Reconstruit à la trame suivante : jamais pendant le clic d'un bouton qu'on détruirait.
	bNeedsRefresh = true;
	bScrollPending = bScrollPending || bScrollToSelection;
	OnChanged.ExecuteIfBound();
}

void SPanDevMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	if (bNeedsRefresh)
	{
		bNeedsRefresh = false;
		Refresh();
	}
	if (bScrollPending && SelectedRow.IsValid() && Scroll.IsValid())
	{
		bScrollPending = false;
		Scroll->ScrollDescendantIntoView(SelectedRow, true, EDescendantScrollDestination::IntoView);
	}
}

FReply SPanDevMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	if (!Model.IsValid())
	{
		return FReply::Unhandled();
	}
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::F7 || Key == EKeys::Escape)
	{
		OnClose.ExecuteIfBound();
		return FReply::Handled();
	}
	if (Key == EKeys::Up || Key == EKeys::Gamepad_DPad_Up) { Model->Move(-1); Changed(true); return FReply::Handled(); }
	if (Key == EKeys::Down || Key == EKeys::Gamepad_DPad_Down) { Model->Move(+1); Changed(true); return FReply::Handled(); }
	if (Key == EKeys::PageUp) { Model->Move(-8); Changed(true); return FReply::Handled(); }
	if (Key == EKeys::PageDown) { Model->Move(+8); Changed(true); return FReply::Handled(); }
	if (Key == EKeys::Left || Key == EKeys::Gamepad_DPad_Left) { Model->Adjust(-1); Changed(false); return FReply::Handled(); }
	if (Key == EKeys::Right || Key == EKeys::Gamepad_DPad_Right) { Model->Adjust(+1); Changed(false); return FReply::Handled(); }
	if (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom) { Model->Activate(); Changed(false); return FReply::Handled(); }
	// Les autres touches ne vont pas au jeu tant que le menu est ouvert (mode d'entrée « interface seule »).
	return FReply::Handled();
}

#else

void SPanDevMenu::Construct(const FArguments&) {}
void SPanDevMenu::Refresh() {}
void SPanDevMenu::Changed(bool) {}
void SPanDevMenu::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime) { SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime); }
FReply SPanDevMenu::OnKeyDown(const FGeometry&, const FKeyEvent&) { return FReply::Unhandled(); }

#endif
