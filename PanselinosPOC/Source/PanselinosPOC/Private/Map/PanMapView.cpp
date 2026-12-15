// Pansélinos - Carte et globe (lot E0-19) : vue, images et repères.
// Affichage seulement : rien ici ne part sur le réseau ni dans une empreinte.
#include "Map/PanMapView.h"

#include "GroundPatch/PanCubeSphere.h"
#include "Map/PanMapText.h"

#include <algorithm>
#include <cmath>

namespace Pan::Map
{
	namespace
	{
		constexpr double kPi = 3.14159265358979323846;
		constexpr double kR = Pan::Contracts::kMoonRadiusM;

		double Dot(const double A[3], const double B[3]) { return A[0] * B[0] + A[1] * B[1] + A[2] * B[2]; }

		void Normalize(double V[3])
		{
			const double L = std::sqrt(Dot(V, V));
			if (L > 0.0)
			{
				V[0] /= L; V[1] /= L; V[2] /= L;
			}
		}

		/** Dépose Mass sur les 4 pixels voisins de (X, Y) (centres des pixels en +0,5). */
		void Splat(std::vector<float>& Acc, uint32_t W, uint32_t H, double X, double Y, double Mass)
		{
			const double FX = X - 0.5;
			const double FY = Y - 0.5;
			const double X0 = std::floor(FX);
			const double Y0 = std::floor(FY);
			const double TX = FX - X0;
			const double TY = FY - Y0;
			const int64_t IX = int64_t(X0);
			const int64_t IY = int64_t(Y0);
			const double Wts[4] = { (1 - TX) * (1 - TY), TX * (1 - TY), (1 - TX) * TY, TX * TY };
			const int64_t DX[4] = { 0, 1, 0, 1 };
			const int64_t DY[4] = { 0, 0, 1, 1 };
			for (int K = 0; K < 4; ++K)
			{
				const int64_t PX = IX + DX[K];
				const int64_t PY = IY + DY[K];
				if (PX < 0 || PY < 0 || PX >= int64_t(W) || PY >= int64_t(H)) continue;
				Acc[size_t(PY) * W + size_t(PX)] += float(Mass * Wts[K]);
			}
		}

		uint8_t Clamp255(double V)
		{
			if (!(V > 0.0)) return 0;
			if (V >= 255.0) return 255;
			return uint8_t(V + 0.5);
		}
	}

	// ------------------------------------------------------------------------
	// Projection orthographique.
	// ------------------------------------------------------------------------

	MapProjector::MapProjector(const MapViewParams& InParams)
		: Params_(InParams)
	{
		if (Params_.WidthPx == 0) Params_.WidthPx = 1;
		if (Params_.HeightPx == 0) Params_.HeightPx = 1;
		if (!(Params_.WidthM > 0.0)) Params_.WidthM = 1.0;
		Mpp = Params_.WidthM / double(Params_.WidthPx);

		Vec3d E, N, U;
		Pan::Contracts::LocalFrameAt(Params_.Center, E, N, U);
		const double C = std::cos(Params_.RotationRad);
		const double S = std::sin(Params_.RotationRad);
		// Haut de l'écran = cap RotationRad ; droite = cap RotationRad + 90°.
		Up[0] = C * N.X + S * E.X; Up[1] = C * N.Y + S * E.Y; Up[2] = C * N.Z + S * E.Z;
		Right[0] = C * E.X - S * N.X; Right[1] = C * E.Y - S * N.Y; Right[2] = C * E.Z - S * N.Z;
		Out_[0] = U.X; Out_[1] = U.Y; Out_[2] = U.Z;
	}

	bool MapProjector::Project(const Vec3d& P, double& OutX, double& OutY) const
	{
		double D[3] = { P.X, P.Y, P.Z };
		Normalize(D);
		const double X = Dot(D, Right) * kR;
		const double Y = Dot(D, Up) * kR;
		const double Z = Dot(D, Out_);
		OutX = double(Params_.WidthPx) * 0.5 + X / Mpp;
		OutY = double(Params_.HeightPx) * 0.5 - Y / Mpp;
		if (Z <= 0.0)
		{
			// Face cachée : on garde la direction depuis le centre, repoussée au bord du disque.
			const double L = std::sqrt(X * X + Y * Y);
			if (L > 0.0)
			{
				OutX = double(Params_.WidthPx) * 0.5 + X / L * kR / Mpp;
				OutY = double(Params_.HeightPx) * 0.5 - Y / L * kR / Mpp;
			}
			return false;
		}
		return true;
	}

	bool MapProjector::Unproject(double X, double Y, Vec3d& Out) const
	{
		const double LX = (X - double(Params_.WidthPx) * 0.5) * Mpp;
		const double LY = (double(Params_.HeightPx) * 0.5 - Y) * Mpp;
		const double R2 = LX * LX + LY * LY;
		if (R2 >= kR * kR) return false;
		const double LZ = std::sqrt(kR * kR - R2);
		Out.X = LX * Right[0] + LY * Up[0] + LZ * Out_[0];
		Out.Y = LX * Right[1] + LY * Up[1] + LZ * Out_[1];
		Out.Z = LX * Right[2] + LY * Up[2] + LZ * Out_[2];
		return true;
	}

	double MapProjector::ViewCosine(double X, double Y) const
	{
		const double LX = (X - double(Params_.WidthPx) * 0.5) * Mpp;
		const double LY = (double(Params_.HeightPx) * 0.5 - Y) * Mpp;
		const double R2 = (LX * LX + LY * LY) / (kR * kR);
		return R2 >= 1.0 ? 0.0 : std::sqrt(1.0 - R2);
	}

	// ------------------------------------------------------------------------
	// Couverture.
	// ------------------------------------------------------------------------

	uint8_t CoverageDisplayValue(double Fraction, const CoverageStyle& Style)
	{
		if (!(Fraction > 0.0)) return 0;
		if (Fraction > 1.0) Fraction = 1.0;
		const double V = Style.MinVisible + (1.0 - Style.MinVisible) * std::sqrt(Fraction);
		const uint8_t Out = Clamp255(V * 255.0);
		return Out == 0 ? 1 : Out;
	}

	void RasterCoverage(const MapCoverage& Coverage, const MapProjector& View, std::vector<uint8_t>& Out, const CoverageStyle& Style)
	{
		const uint32_t W = View.Params().WidthPx;
		const uint32_t H = View.Params().HeightPx;
		std::vector<float> Acc(size_t(W) * H, 0.f);  // m² propres déposés par pixel
		const double Mpp = View.MetersPerPixel();
		const double PixelAreaM2 = double(kThumbPixelAreaCm2) / 1e4;
		const double TileSpanPx = 32.0 / Mpp;  // une tuile fait au plus ~31 m

		std::vector<const TileThumb*> Tiles;
		Coverage.AllTiles(Tiles);
		for (const TileThumb* T : Tiles)
		{
			double CX, CY;
			if (!View.Project(ThumbPixelCenter(T->Frame, 15.5, 15.5), CX, CY)) continue;
			if (CX < -TileSpanPx || CY < -TileSpanPx || CX > W + TileSpanPx || CY > H + TileSpanPx) continue;
			if (Mpp >= Style.TileAsPointAboveMpp)
			{
				const double AreaM2 = double(T->OwnedCleanCm2()) / 1e4;
				if (AreaM2 > 0.0) Splat(Acc, W, H, CX, CY, AreaM2);
				continue;
			}
			// À l'échelle d'une tuile, la projection est affine : 3 points suffisent.
			double X00, Y00, X10, Y10, X01, Y01;
			View.Project(ThumbPixelCenter(T->Frame, 0.0, 0.0), X00, Y00);
			View.Project(ThumbPixelCenter(T->Frame, 1.0, 0.0), X10, Y10);
			View.Project(ThumbPixelCenter(T->Frame, 0.0, 1.0), X01, Y01);
			const double DXx = X10 - X00, DXy = Y10 - Y00;
			const double DYx = X01 - X00, DYy = Y01 - Y00;
			for (int Y = 0; Y < kThumbSide; ++Y)
			{
				for (int X = 0; X < kThumbSide; ++X)
				{
					const uint8_t V = T->Px[Y * kThumbSide + X];
					if (V == 0 || !T->IsOwned(X, Y)) continue;
					Splat(Acc, W, H, X00 + X * DXx + Y * DYx, Y00 + X * DXy + Y * DYy, double(V) / 255.0 * PixelAreaM2);
				}
			}
		}
		for (const auto& Entry : Coverage.FoldedCells())
		{
			double D[3];
			PanGround::CubeSphere::CellCenterDir(Entry.first, D);
			double CX, CY;
			if (!View.Project(Vec3d{ D[0], D[1], D[2] }, CX, CY)) continue;
			Splat(Acc, W, H, CX, CY, double(Entry.second) / 1e4);
		}

		Out.assign(size_t(W) * H, 0);
		for (uint32_t Y = 0; Y < H; ++Y)
		{
			for (uint32_t X = 0; X < W; ++X)
			{
				const float A = Acc[size_t(Y) * W + X];
				if (A <= 0.f) continue;
				// Vers le bord du disque, un pixel couvre plus de sol (1 / cosinus).
				const double Cos = std::max(0.05, View.ViewCosine(X + 0.5, Y + 0.5));
				Out[size_t(Y) * W + X] = CoverageDisplayValue(double(A) * Cos / (Mpp * Mpp), Style);
			}
		}
	}

	void RasterCoverageEquirect(const MapCoverage& Coverage, uint32_t W, uint32_t H, std::vector<uint8_t>& Out, const CoverageStyle& Style)
	{
		if (W == 0 || H == 0) { Out.clear(); return; }
		std::vector<float> Acc(size_t(W) * H, 0.f);
		auto Deposit = [&](const Vec3d& P, double AreaM2)
		{
			double Lat, Lon, Hgt;
			Pan::Contracts::ToLatLonHeight(P, Lat, Lon, Hgt);
			const double X = (Lon + 180.0) / 360.0 * W;
			const double Y = (90.0 - Lat) / 180.0 * H;
			Splat(Acc, W, H, X, Y, AreaM2);
		};
		std::vector<const TileThumb*> Tiles;
		Coverage.AllTiles(Tiles);
		for (const TileThumb* T : Tiles)
		{
			const double AreaM2 = double(T->OwnedCleanCm2()) / 1e4;
			if (AreaM2 > 0.0) Deposit(ThumbPixelCenter(T->Frame, 15.5, 15.5), AreaM2);
		}
		for (const auto& Entry : Coverage.FoldedCells())
		{
			double D[3];
			PanGround::CubeSphere::CellCenterDir(Entry.first, D);
			Deposit(Vec3d{ D[0] * kR, D[1] * kR, D[2] * kR }, double(Entry.second) / 1e4);
		}
		Out.assign(size_t(W) * H, 0);
		const double DLon = 2.0 * kPi * kR / W;
		const double DLat = kPi * kR / H;
		for (uint32_t Y = 0; Y < H; ++Y)
		{
			const double Lat = (90.0 - (Y + 0.5) * 180.0 / H) * kPi / 180.0;
			const double PixelM2 = std::max(1.0, DLon * DLat * std::cos(Lat));
			for (uint32_t X = 0; X < W; ++X)
			{
				const float A = Acc[size_t(Y) * W + X];
				if (A > 0.f) Out[size_t(Y) * W + X] = CoverageDisplayValue(double(A) / PixelM2, Style);
			}
		}
	}

	// ------------------------------------------------------------------------
	// Relief.
	// ------------------------------------------------------------------------

	void RasterRelief(const MapProjector& View, const IReliefSampler* Relief, const Vec3d& SunDir, std::vector<uint8_t>& Out)
	{
		const uint32_t W = View.Params().WidthPx;
		const uint32_t H = View.Params().HeightPx;
		Out.assign(size_t(W) * H, 0);
		const double SunLen = std::sqrt(SunDir.X * SunDir.X + SunDir.Y * SunDir.Y + SunDir.Z * SunDir.Z);
		constexpr double kAlbedo = 0.42;  // gris moyen de la carte (l'image est recolorée par la colle)

		// Relief : points 3D aux coins des pixels (une rangée de plus), hauteur comprise.
		std::vector<Vec3d> Corners;
		std::vector<uint8_t> CornerOk;
		if (Relief)
		{
			Corners.assign(size_t(W + 1) * (H + 1), Vec3d{});
			CornerOk.assign(size_t(W + 1) * (H + 1), 0);
			for (uint32_t Y = 0; Y <= H; ++Y)
			{
				for (uint32_t X = 0; X <= W; ++X)
				{
					Vec3d P;
					if (!View.Unproject(double(X), double(Y), P)) continue;
					double Lat, Lon, Unused;
					Pan::Contracts::ToLatLonHeight(P, Lat, Lon, Unused);
					double Hgt = 0.0;
					if (!Relief->HeightM(Lat, Lon, Hgt)) continue;
					const double S = (kR + Hgt) / kR;
					Corners[size_t(Y) * (W + 1) + X] = Vec3d{ P.X * S, P.Y * S, P.Z * S };
					CornerOk[size_t(Y) * (W + 1) + X] = 1;
				}
			}
		}

		for (uint32_t Y = 0; Y < H; ++Y)
		{
			for (uint32_t X = 0; X < W; ++X)
			{
				Vec3d P;
				if (!View.Unproject(X + 0.5, Y + 0.5, P)) continue;
				double Nrm[3] = { P.X, P.Y, P.Z };
				Normalize(Nrm);
				bool bRelief = false;
				if (Relief)
				{
					const size_t I00 = size_t(Y) * (W + 1) + X, I10 = I00 + 1, I01 = I00 + (W + 1), I11 = I01 + 1;
					if (CornerOk[I00] && CornerOk[I10] && CornerOk[I01] && CornerOk[I11])
					{
						const Vec3d& A = Corners[I00]; const Vec3d& B = Corners[I10];
						const Vec3d& C = Corners[I01]; const Vec3d& D = Corners[I11];
						// Vers la droite et vers le haut de l'écran : leur produit vectoriel sort du sol.
						const double RX[3] = { (B.X - A.X) + (D.X - C.X), (B.Y - A.Y) + (D.Y - C.Y), (B.Z - A.Z) + (D.Z - C.Z) };
						const double UY[3] = { (A.X - C.X) + (B.X - D.X), (A.Y - C.Y) + (B.Y - D.Y), (A.Z - C.Z) + (B.Z - D.Z) };
						double Cr[3] = { RX[1] * UY[2] - RX[2] * UY[1], RX[2] * UY[0] - RX[0] * UY[2], RX[0] * UY[1] - RX[1] * UY[0] };
						Normalize(Cr);
						if (Dot(Cr, Nrm) < 0.0) { Cr[0] = -Cr[0]; Cr[1] = -Cr[1]; Cr[2] = -Cr[2]; }
						Nrm[0] = Cr[0]; Nrm[1] = Cr[1]; Nrm[2] = Cr[2];
						bRelief = true;
					}
				}
				double Light;
				if (SunLen > 0.0)
				{
					const double S[3] = { SunDir.X / SunLen, SunDir.Y / SunLen, SunDir.Z / SunLen };
					Light = 0.08 + 0.92 * std::max(0.0, Dot(Nrm, S));
				}
				else
				{
					// Sans Soleil : disque éclairé de face, et lumière conventionnelle des
					// cartes (venue du nord-ouest, à 45°) pour lire le relief.
					Light = 0.55 + 0.45 * View.ViewCosine(X + 0.5, Y + 0.5);
					if (bRelief)
					{
						Vec3d E, N, U;
						Pan::Contracts::LocalFrameAt(P, E, N, U);
						double L[3] = { 0.5 * (N.X - E.X) + 0.7071 * U.X, 0.5 * (N.Y - E.Y) + 0.7071 * U.Y, 0.5 * (N.Z - E.Z) + 0.7071 * U.Z };
						Normalize(L);
						Light *= 0.3 + 0.7 * std::max(0.0, Dot(Nrm, L)) / 0.7071;
					}
				}
				Out[size_t(Y) * W + X] = std::max<uint8_t>(1, Clamp255(255.0 * std::min(1.0, kAlbedo * (0.3 + Light))));
			}
		}
	}

	// ------------------------------------------------------------------------
	// Repères.
	// ------------------------------------------------------------------------

	int MarkerPriority(MarkerKind Kind)
	{
		switch (Kind)
		{
		case MarkerKind::Self: return 0;
		case MarkerKind::Hq: return 1;
		case MarkerKind::Depot: return 2;
		case MarkerKind::Teammate: return 3;
		case MarkerKind::Objective: return 4;
		case MarkerKind::Heritage: return 5;
		case MarkerKind::Rocket: return 6;
		case MarkerKind::Capsule: return 7;
		case MarkerKind::Station: return 8;
		}
		return 9;
	}

	bool KeepsEdgePointer(MarkerKind Kind)
	{
		switch (Kind)
		{
		case MarkerKind::Self:
		case MarkerKind::Teammate:
		case MarkerKind::Hq:
		case MarkerKind::Depot:
		case MarkerKind::Objective:
			return true;
		default:
			return false;
		}
	}

	void PlaceMarkers(const MapProjector& View, const std::vector<MapMarker>& Markers, const Vec3d* Self,
		std::vector<PlacedMarker>& Out, const MarkerStyle& Style)
	{
		Out.clear();
		const double W = double(View.Params().WidthPx);
		const double H = double(View.Params().HeightPx);
		const double CX = W * 0.5;
		const double CY = H * 0.5;
		std::vector<PlacedMarker> Candidates;
		for (const MapMarker& M : Markers)
		{
			PlacedMarker PM;
			PM.Marker = M;
			double X, Y;
			const bool bFront = View.Project(M.Where, X, Y);
			const bool bInside = bFront && X >= Style.EdgeMarginPx && Y >= Style.EdgeMarginPx
				&& X <= W - Style.EdgeMarginPx && Y <= H - Style.EdgeMarginPx;
			if (!bInside)
			{
				if (!KeepsEdgePointer(M.Kind)) continue;
				double DX = X - CX, DY = Y - CY;
				const double L = std::sqrt(DX * DX + DY * DY);
				if (L <= 0.0) { DX = 0.0; DY = -1.0; } else { DX /= L; DY /= L; }
				// Rayon jusqu'au rectangle intérieur (retrait EdgeMarginPx).
				const double HW = CX - Style.EdgeMarginPx;
				const double HH = CY - Style.EdgeMarginPx;
				const double TX = std::fabs(DX) > 1e-9 ? HW / std::fabs(DX) : 1e30;
				const double TY = std::fabs(DY) > 1e-9 ? HH / std::fabs(DY) : 1e30;
				const double T = std::min(TX, TY);
				X = CX + DX * T;
				Y = CY + DY * T;
				PM.bOnEdge = true;
				PM.ScreenAngleRad = float(std::atan2(DX, -DY));
			}
			else if (M.Kind == MarkerKind::Self || M.Kind == MarkerKind::Teammate)
			{
				PM.ScreenAngleRad = float(View.ScreenAngle(M.HeadingRad));
			}
			PM.X = float(X);
			PM.Y = float(Y);
			if (Self) PM.DistanceM = Pan::Contracts::DistanceM(*Self, M.Where);
			Candidates.push_back(PM);
		}
		// Priorité (MarkerPriority), puis l'ordre d'arrivée.
		std::stable_sort(Candidates.begin(), Candidates.end(), [](const PlacedMarker& A, const PlacedMarker& B)
		{
			return MarkerPriority(A.Marker.Kind) < MarkerPriority(B.Marker.Kind);
		});
		const float Merge2 = Style.MergePx * Style.MergePx;
		for (const PlacedMarker& C : Candidates)
		{
			bool bMerged = false;
			if (!C.bOnEdge)
			{
				for (PlacedMarker& K : Out)
				{
					if (K.bOnEdge) continue;
					const float DX = K.X - C.X, DY = K.Y - C.Y;
					if (DX * DX + DY * DY < Merge2)
					{
						++K.GroupCount;
						bMerged = true;
						break;
					}
				}
			}
			if (!bMerged) Out.push_back(C);
		}
	}

	// ------------------------------------------------------------------------
	// Échelle et graticule.
	// ------------------------------------------------------------------------

	ScaleBar MakeScaleBar(double MetersPerPixel, float MaxPx)
	{
		ScaleBar S;
		if (!(MetersPerPixel > 0.0) || !(MaxPx > 0.f)) return S;
		const double MaxM = MetersPerPixel * double(MaxPx);
		double Pow = std::pow(10.0, std::floor(std::log10(MaxM)));
		double Best = Pow;
		for (double F : { 1.0, 2.0, 5.0 })
		{
			if (F * Pow <= MaxM) Best = F * Pow;
		}
		S.LengthM = Best;
		S.LengthPx = float(Best / MetersPerPixel);
		S.Label = FormatDistance(Best);
		return S;
	}

	void BuildGraticule(const MapProjector& View, double StepDeg, std::vector<std::vector<float>>& OutPolylinesXY)
	{
		OutPolylinesXY.clear();
		if (!(StepDeg > 0.0)) return;
		const double Sample = std::min(2.0, StepDeg / 4.0);
		const double W = double(View.Params().WidthPx);
		const double H = double(View.Params().HeightPx);
		auto Trace = [&](auto&& PointAt, double From, double To)
		{
			std::vector<float> Line;
			for (double T = From; T <= To + 1e-9; T += Sample)
			{
				double X, Y;
				// Points visibles, à une demi-image près des bords (les segments qui sortent restent tracés).
				if (View.Project(PointAt(T), X, Y) && X > -W * 0.5 && Y > -H * 0.5 && X < W * 1.5 && Y < H * 1.5)
				{
					Line.push_back(float(X));
					Line.push_back(float(Y));
				}
				else if (Line.size() >= 4)
				{
					OutPolylinesXY.push_back(Line);
					Line.clear();
				}
				else
				{
					Line.clear();
				}
			}
			if (Line.size() >= 4) OutPolylinesXY.push_back(Line);
		};
		for (double Lon = -180.0; Lon < 180.0 - 1e-9; Lon += StepDeg)
		{
			Trace([Lon](double Lat) { return Pan::Contracts::FromLatLonHeight(Lat, Lon, 0.0); }, -90.0 + StepDeg, 90.0 - StepDeg);
		}
		for (double Lat = -90.0 + StepDeg; Lat < 90.0 - 1e-9; Lat += StepDeg)
		{
			Trace([Lat](double Lon) { return Pan::Contracts::FromLatLonHeight(Lat, Lon, 0.0); }, -180.0, 180.0);
		}
	}
}
