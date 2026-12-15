// Pansélinos - Carte et globe (lot E0-19) : widget Slate.
// NON COMPILÉ DANS LE CLOUD (voir tools/map/INTEGRATION.md).
#include "SPanMap.h"

#include "Engine/Texture2D.h"
#include "Fonts/SlateFontInfo.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace Mp = Pan::Map;

namespace
{
	// Palette de la visière (E0-7) et de la maquette (tools/map/maquette.py).
	const FLinearColor kText(0.93f, 0.93f, 0.90f);
	const FLinearColor kDim(0.66f, 0.68f, 0.70f);
	const FLinearColor kAccent(0.47f, 0.76f, 1.0f);
	const FLinearColor kAmber(1.0f, 0.70f, 0.26f);
	const FLinearColor kHeritage(0.93f, 0.82f, 0.60f);
	const FLinearColor kPanel(0.01f, 0.012f, 0.018f, 0.72f);
	const FLinearColor kTeam[4] = { FLinearColor(0.93f, 0.93f, 0.90f), FLinearColor(0.45f, 0.85f, 0.95f),
		FLinearColor(0.60f, 0.92f, 0.55f), FLinearColor(0.95f, 0.55f, 0.80f) };

	FLinearColor Faded(FLinearColor C, float Opacity)
	{
		C.A *= Opacity;
		return C;
	}

	FText Utf8(const std::string& S)
	{
		return FText::FromString(FString(UTF8_TO_TCHAR(S.c_str())));
	}

	FLinearColor MarkerColor(const Mp::MapMarker& M)
	{
		switch (M.Kind)
		{
		case Mp::MarkerKind::Self: return kText;
		case Mp::MarkerKind::Teammate: return kTeam[M.ColorIndex % 4];
		case Mp::MarkerKind::Hq:
		case Mp::MarkerKind::Depot: return kAmber;
		case Mp::MarkerKind::Objective: return kAccent;
		case Mp::MarkerKind::Heritage: return kHeritage;
		default: return kAccent;
		}
	}

	/** Flèche de joueur (contour, Slate n'ayant pas de polygone plein simple). */
	void DrawArrow(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G, FVector2f At, float Angle, float Size, FLinearColor C)
	{
		const FVector2f Pts[4] = { { 0.f, -Size }, { Size * 0.62f, Size * 0.72f }, { 0.f, Size * 0.36f }, { -Size * 0.62f, Size * 0.72f } };
		const float Cs = FMath::Cos(Angle), Sn = FMath::Sin(Angle);
		TArray<FVector2f> Poly;
		for (const FVector2f& P : Pts) Poly.Add(At + FVector2f(P.X * Cs - P.Y * Sn, P.X * Sn + P.Y * Cs));
		const FVector2f First = Poly[0];  // copie : ajouter un élément du tableau à lui-même déclenche une assertion
		Poly.Add(First);
		FSlateDrawElement::MakeLines(Out, Layer, G.ToPaintGeometry(), Poly, ESlateDrawEffect::None, C, true, 2.5f);
	}
}

void SPanMap::Construct(const FArguments& InArgs)
{
	Display = InArgs._Display;
	SetVisibility(EVisibility::HitTestInvisible);
}

int32 SPanMap::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!Display.IsValid() || !Display->bVisible) return LayerId;
	const Mp::MapFrame& F = Display->Frame;
	const float Op = Display->bGlobe ? 1.f : FMath::Clamp(F.Opacity, 0.f, 1.f);
	if (Op <= 0.f) return LayerId;

	const FVector2f Size = FVector2f(AllottedGeometry.GetLocalSize());
	const float Side = Size.Y * 0.78f;
	const FVector2f MapPos(Size.X * 0.056f, (Size.Y - Side) * 0.5f);
	const float Scale = F.View.WidthPx > 0 ? Side / static_cast<float>(F.View.WidthPx) : 1.f;
	const FSlateBrush* White = FCoreStyle::Get().GetBrush("GenericWhiteBox");
	const FSlateFontInfo TitleFont = FCoreStyle::GetDefaultFontStyle("Bold", 26);
	const FSlateFontInfo BigFont = FCoreStyle::GetDefaultFontStyle("Bold", 22);
	const FSlateFontInfo SmallFont = FCoreStyle::GetDefaultFontStyle("Regular", 13);
	const FSlateFontInfo LabelFont = FCoreStyle::GetDefaultFontStyle("Bold", 12);
	int32 Layer = LayerId;

	// Fond du globe (carré sombre) ; la carte de poche est ronde, sans fond.
	if (Display->bGlobe)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(Side, Side), FSlateLayoutTransform(MapPos)),
			White, ESlateDrawEffect::None, Faded(FLinearColor(0.03f, 0.035f, 0.045f, 0.92f), Op));
	}
	++Layer;

	// Image (relief + zones propres).
	if (UTexture2D* Tex = Display->Texture.Get())
	{
		ImageBrush.SetResourceObject(Tex);
		ImageBrush.ImageSize = FVector2D(Side, Side);
		ImageBrush.DrawAs = ESlateBrushDrawType::Image;
		FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(Side, Side), FSlateLayoutTransform(MapPos)),
			&ImageBrush, ESlateDrawEffect::None, Faded(FLinearColor::White, Op));
	}
	++Layer;

	// Graticule, discret.
	for (const std::vector<float>& Line : Display->Graticule)
	{
		TArray<FVector2f> Pts;
		for (size_t I = 0; I + 1 < Line.size(); I += 2) Pts.Add(MapPos + FVector2f(Line[I], Line[I + 1]) * Scale);
		if (Pts.Num() >= 2)
			FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), Pts, ESlateDrawEffect::None,
				Faded(FLinearColor(1.f, 1.f, 1.f, 0.16f), Op), true, 1.f);
	}
	++Layer;

	// Repères.
	for (const Mp::PlacedMarker& P : F.Markers)
	{
		const FVector2f At = MapPos + FVector2f(P.X, P.Y) * Scale;
		const FLinearColor C = Faded(MarkerColor(P.Marker), Op);
		switch (P.Marker.Kind)
		{
		case Mp::MarkerKind::Self:
		case Mp::MarkerKind::Teammate:
			DrawArrow(OutDrawElements, Layer, AllottedGeometry, At, P.ScreenAngleRad, P.Marker.Kind == Mp::MarkerKind::Self ? 12.f : 10.f, C);
			break;
		case Mp::MarkerKind::Hq:
		case Mp::MarkerKind::Depot:
		{
			const float S = P.Marker.Kind == Mp::MarkerKind::Hq ? 14.f : 10.f;
			FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(S, S), FSlateLayoutTransform(At - FVector2f(S, S) * 0.5f)),
				White, ESlateDrawEffect::None, C);
			break;
		}
		default:
		{
			// Cercle (patrimoine), triangle (fusée), losange (capsule, objectif) : contours.
			TArray<FVector2f> Poly;
			const int32 N = P.Marker.Kind == Mp::MarkerKind::Heritage ? 16 : (P.Marker.Kind == Mp::MarkerKind::Rocket ? 3 : 4);
			for (int32 I = 0; I <= N; ++I)
			{
				const float A = -UE_HALF_PI + UE_TWO_PI * I / N;
				Poly.Add(At + FVector2f(FMath::Cos(A), FMath::Sin(A)) * 8.f);
			}
			FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), Poly, ESlateDrawEffect::None, C, true, 2.f);
			break;
		}
		}
		// Étiquette : nom, « + n » si des repères sont fondus dedans, distance au bord.
		FString Label = UTF8_TO_TCHAR(P.Marker.Label.c_str());
		if (P.GroupCount > 1) Label += FString::Printf(TEXT(" +%d"), P.GroupCount - 1);
		if (!Label.IsEmpty() && P.Marker.Kind != Mp::MarkerKind::Self)
		{
			FSlateDrawElement::MakeText(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(300.f, 20.f), FSlateLayoutTransform(At + FVector2f(12.f, -9.f))),
				Label, LabelFont, ESlateDrawEffect::None, C);
		}
	}
	++Layer;

	// Panneau de droite : titre et chiffres (m² puis % de la Lune avec tous ses zéros).
	const FVector2f PanelPos(MapPos.X + Side + Size.X * 0.05f, MapPos.Y);
	const FVector2f PanelSize(Size.X - PanelPos.X - Size.X * 0.04f, 60.f + 66.f * F.Lines.size());
	FSlateDrawElement::MakeBox(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(PanelSize, FSlateLayoutTransform(PanelPos)),
		White, ESlateDrawEffect::None, Faded(kPanel, Op));
	++Layer;
	FVector2f Cursor = PanelPos + FVector2f(22.f, 16.f);
	FSlateDrawElement::MakeText(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(PanelSize.X, 40.f), FSlateLayoutTransform(Cursor)),
		Utf8(F.Title), TitleFont, ESlateDrawEffect::None, Faded(kText, Op));
	Cursor.Y += 52.f;
	for (const Mp::MapLine& L : F.Lines)
	{
		FSlateDrawElement::MakeText(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(PanelSize.X, 20.f), FSlateLayoutTransform(Cursor)),
			Utf8(L.Label), SmallFont, ESlateDrawEffect::None, Faded(kDim, Op));
		Cursor.Y += 22.f;
		FSlateDrawElement::MakeText(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(PanelSize.X, 32.f), FSlateLayoutTransform(Cursor)),
			Utf8(L.Value), BigFont, ESlateDrawEffect::None, Faded(kText, Op));
		Cursor.Y += 44.f;
	}

	// Échelle, sous le panneau.
	if (F.Scale.LengthPx > 0.f)
	{
		const FVector2f A = FVector2f(PanelPos.X + 22.f, PanelPos.Y + PanelSize.Y + 40.f);
		const FVector2f B = A + FVector2f(F.Scale.LengthPx * Scale, 0.f);
		const TArray<FVector2f> Bar = { A - FVector2f(0.f, 6.f), A, B, B - FVector2f(0.f, 6.f) };
		FSlateDrawElement::MakeLines(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(), Bar, ESlateDrawEffect::None, Faded(kText, Op), true, 2.f);
		FSlateDrawElement::MakeText(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(200.f, 20.f), FSlateLayoutTransform(A - FVector2f(0.f, 28.f))),
			Utf8(F.Scale.Label), SmallFont, ESlateDrawEffect::None, Faded(kText, Op));
	}

	// Aide de touche, une seule (règle de la visière).
	if (!F.Hint.empty())
	{
		FSlateDrawElement::MakeText(OutDrawElements, Layer, AllottedGeometry.ToPaintGeometry(FVector2f(Size.X, 22.f), FSlateLayoutTransform(FVector2f(MapPos.X, MapPos.Y + Side + 18.f))),
			Utf8(F.Hint), SmallFont, ESlateDrawEffect::None, Faded(kDim, Op));
	}
	return Layer;
}
