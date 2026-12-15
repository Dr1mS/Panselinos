// Pansélinos - Carte et globe (lot E0-19) : carte de poche et globe du QG.
#include "Map/PanMapModel.h"

#include <algorithm>
#include <cmath>

namespace Pan::Map
{
	namespace
	{
		constexpr double kMoonDiameterM = 2.0 * Pan::Contracts::kMoonRadiusM;

		/** Rapproche Value de Target en espace logarithmique (zoom régulier). */
		double ApproachLog(double Value, double Target, double DtS, double HalfLifeS)
		{
			if (!(Value > 0.0) || HalfLifeS <= 0.0) return Target;
			const double K = std::pow(0.5, DtS / HalfLifeS);
			const double L = std::log(Target) + (std::log(Value) - std::log(Target)) * K;
			const double V = std::exp(L);
			return std::fabs(V / Target - 1.0) < 0.002 ? Target : V;
		}

		int ClampStep(int S, size_t N) { return std::max(0, std::min(int(N) - 1, S)); }
	}

	void BuildMapLines(const MapInputs& In, const MapTexts& Texts, std::vector<MapLine>& Out)
	{
		Out.clear();
		Out.push_back(MapLine{ Texts.TeamArea, FormatArea(In.TeamCleanedCm2) });
		Out.push_back(MapLine{ Texts.MoonShare, FormatMoonPercent(In.TeamCleanedCm2 + In.HeritageTreatedCm2) });
		if (In.SelfCleanedCm2 > 0) Out.push_back(MapLine{ Texts.SelfArea, FormatArea(In.SelfCleanedCm2) });
	}

	double GraticuleStepFor(double WidthM, double AboveM)
	{
		if (WidthM < AboveM) return 0.0;
		if (WidthM >= 1500000.0) return 15.0;
		if (WidthM >= 600000.0) return 5.0;
		return 1.0;
	}

	// ------------------------------------------------------------------------
	// Carte de poche.
	// ------------------------------------------------------------------------

	PocketMap::PocketMap(const PocketMapConfig& InConfig)
		: Cfg(InConfig)
	{
		if (Cfg.ZoomWidthsM.empty()) Cfg.ZoomWidthsM.push_back(3000.0);
		Step = ClampStep(Cfg.OpenStep, Cfg.ZoomWidthsM.size());
		WidthM = Cfg.ZoomWidthsM[size_t(Step)];
		Frame_.NumZoomSteps = int(Cfg.ZoomWidthsM.size());
	}

	void PocketMap::Apply(MapAction Action)
	{
		switch (Action)
		{
		case MapAction::Toggle:
			bOpen = !bOpen;
			if (bOpen)
			{
				Step = ClampStep(Cfg.OpenStep, Cfg.ZoomWidthsM.size());
				WidthM = Cfg.ZoomWidthsM[size_t(Step)];
				SinceImageS = 1e9;
				LastImageWidthM = -1.0;
			}
			break;
		case MapAction::Close:
			bOpen = false;
			break;
		case MapAction::ZoomIn:
			if (bOpen) Step = ClampStep(Step - 1, Cfg.ZoomWidthsM.size());
			break;
		case MapAction::ZoomOut:
			if (bOpen) Step = ClampStep(Step + 1, Cfg.ZoomWidthsM.size());
			break;
		case MapAction::Recenter:
			break;
		}
	}

	void PocketMap::Update(const MapInputs& In, double DtS)
	{
		if (DtS < 0.0) DtS = 0.0;
		const double Fade = Cfg.FadeS > 0.0 ? DtS / Cfg.FadeS : 1.0;
		Opacity = bOpen ? std::min(1.0, Opacity + Fade) : std::max(0.0, Opacity - Fade);
		Frame_.bOpen = bOpen;
		Frame_.Opacity = float(Opacity);
		Frame_.ZoomStep = Step;
		Frame_.NumZoomSteps = int(Cfg.ZoomWidthsM.size());
		if (Opacity <= 0.0)
		{
			Frame_.bImageDirty = false;
			return;  // fermée : rien à calculer
		}

		WidthM = ApproachLog(WidthM, Cfg.ZoomWidthsM[size_t(Step)], DtS, Cfg.ZoomHalfLifeS);
		MapViewParams V;
		V.Center = In.SelfPos;
		V.WidthM = WidthM;
		V.RotationRad = Cfg.bNorthUp ? 0.0 : In.SelfHeadingRad;
		V.WidthPx = Cfg.ImagePx;
		V.HeightPx = Cfg.ImagePx;
		Frame_.View = V;
		Frame_.bWholeMoon = WidthM >= kMoonDiameterM;
		Frame_.GraticuleStepDeg = GraticuleStepFor(WidthM, Cfg.GraticuleAboveM);
		Frame_.bGraticule = Frame_.GraticuleStepDeg > 0.0;
		Frame_.Title = Cfg.Texts.Title;
		Frame_.Hint = Cfg.Texts.HintPocket;

		const MapProjector Proj(V);
		Frame_.Scale = MakeScaleBar(Proj.MetersPerPixel(), float(Cfg.ImagePx) * 0.25f);
		BuildMapLines(In, Cfg.Texts, Frame_.Lines);

		std::vector<MapMarker> All;
		All.reserve(In.Markers.size() + 1);
		MapMarker Self;
		Self.Kind = MarkerKind::Self;
		Self.Where = In.SelfPos;
		Self.HeadingRad = In.SelfHeadingRad;
		All.push_back(Self);
		All.insert(All.end(), In.Markers.begin(), In.Markers.end());
		PlaceMarkers(Proj, All, &In.SelfPos, Frame_.Markers);

		// Image : à refaire si la vue a bougé d'un demi-pixel, si le zoom a changé,
		// ou (au plus CoverageRefreshHz fois par seconde) si la couverture a changé.
		SinceImageS += DtS;
		const double Mpp = Proj.MetersPerPixel();
		const double Moved = LastImageWidthM > 0.0 ? Pan::Contracts::DistanceM(LastImageCenter, In.SelfPos) : 1e30;
		const bool bViewChanged = LastImageWidthM <= 0.0 || std::fabs(WidthM / LastImageWidthM - 1.0) > 0.001 || Moved > 0.5 * Mpp;
		const bool bCoverageChanged = In.CoverageRevision != LastCoverageRevision
			&& SinceImageS >= (Cfg.CoverageRefreshHz > 0.0 ? 1.0 / Cfg.CoverageRefreshHz : 0.0);
		Frame_.bImageDirty = bViewChanged || bCoverageChanged;
		if (Frame_.bImageDirty)
		{
			SinceImageS = 0.0;
			LastCoverageRevision = In.CoverageRevision;
			LastImageWidthM = WidthM;
			LastImageCenter = In.SelfPos;
		}
	}

	// ------------------------------------------------------------------------
	// Globe du QG.
	// ------------------------------------------------------------------------

	HqGlobe::HqGlobe(const Vec3d& HqPos, const HqGlobeConfig& InConfig)
		: Cfg(InConfig), Hq(HqPos)
	{
		if (Cfg.ZoomWidthsM.empty()) Cfg.ZoomWidthsM.push_back(3700000.0);
		WidthM = Cfg.ZoomWidthsM[0];
		double H;
		Pan::Contracts::ToLatLonHeight(Hq, LatDeg, LonDeg, H);
		Frame_.bOpen = true;
		Frame_.Opacity = 1.f;
		Frame_.NumZoomSteps = int(Cfg.ZoomWidthsM.size());
	}

	void HqGlobe::Apply(MapAction Action)
	{
		IdleS = 0.0;
		switch (Action)
		{
		case MapAction::ZoomIn:
			Step = ClampStep(Step + 1, Cfg.ZoomWidthsM.size());
			break;
		case MapAction::ZoomOut:
			Step = ClampStep(Step - 1, Cfg.ZoomWidthsM.size());
			break;
		case MapAction::Recenter:
		{
			double H;
			Pan::Contracts::ToLatLonHeight(Hq, LatDeg, LonDeg, H);
			break;
		}
		default:
			break;
		}
	}

	void HqGlobe::Drag(double DXPx, double DYPx)
	{
		IdleS = 0.0;
		const double Scale = std::min(1.0, WidthM / Cfg.ZoomWidthsM[0]) / std::max(1e-6, Cfg.DragPxPerDeg);
		const double CosLat = std::max(0.2, std::cos(LatDeg * 3.14159265358979323846 / 180.0));
		LonDeg -= DXPx * Scale / CosLat;
		LatDeg += DYPx * Scale;
		LatDeg = std::max(-89.0, std::min(89.0, LatDeg));
		LonDeg = std::fmod(LonDeg + 540.0, 360.0) - 180.0;
	}

	void HqGlobe::Update(const MapInputs& In, double DtS)
	{
		if (DtS < 0.0) DtS = 0.0;
		IdleS += DtS;
		if (IdleS >= Cfg.IdleAfterS && WidthM >= Cfg.Globe3DAboveM)
		{
			LonDeg = std::fmod(LonDeg + Cfg.IdleSpinDegPerS * DtS + 540.0, 360.0) - 180.0;
		}
		WidthM = ApproachLog(WidthM, Cfg.ZoomWidthsM[size_t(Step)], DtS, Cfg.ZoomHalfLifeS);

		MapViewParams V;
		V.Center = Pan::Contracts::FromLatLonHeight(LatDeg, LonDeg, 0.0);
		V.WidthM = WidthM;
		V.WidthPx = Cfg.ImagePx;
		V.HeightPx = Cfg.ImagePx;
		Frame_.View = V;
		Frame_.ZoomStep = Step;
		Frame_.bWholeMoon = WidthM >= kMoonDiameterM;
		Frame_.GraticuleStepDeg = GraticuleStepFor(WidthM, Cfg.GraticuleAboveM);
		Frame_.bGraticule = Frame_.GraticuleStepDeg > 0.0;
		Frame_.Title = Cfg.Texts.GlobeTitle;
		Frame_.Hint = Cfg.Texts.HintGlobe;

		const MapProjector Proj(V);
		Frame_.Scale = MakeScaleBar(Proj.MetersPerPixel(), float(Cfg.ImagePx) * 0.25f);
		BuildMapLines(In, Cfg.Texts, Frame_.Lines);
		// Le globe ne montre pas « vous » : tout le monde est au QG devant lui.
		PlaceMarkers(Proj, In.Markers, &Hq, Frame_.Markers);

		const bool bViewChanged = LastImageWidthM <= 0.0 || std::fabs(WidthM / LastImageWidthM - 1.0) > 0.001
			|| std::fabs(LatDeg - LastImageLat) > 1e-6 || std::fabs(LonDeg - LastImageLon) > 1e-6;
		Frame_.bImageDirty = bViewChanged || In.CoverageRevision != LastCoverageRevision;
		if (Frame_.bImageDirty)
		{
			LastCoverageRevision = In.CoverageRevision;
			LastImageWidthM = WidthM;
			LastImageLat = LatDeg;
			LastImageLon = LonDeg;
		}
	}
}
