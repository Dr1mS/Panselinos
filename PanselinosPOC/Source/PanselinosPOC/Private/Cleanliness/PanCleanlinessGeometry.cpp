// Pansélinos - Propreté (lot E0-1)
// Géométrie des tuiles du masque, en mode flottant strict (voir PanFloatModel.h
// du lot B) : seul endroit du lot où l'on calcule en double. Tout ce qui en sort
// est arrondi en entiers (unités de 1/256 de texel), de la même façon sur
// chaque PC.
#include "PanCleanlinessDetail.h"

#include "GroundPatch/PanCubeSphere.h"
#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

#include <algorithm>
#include <cstring>

PAN_FP_STRICT_BEGIN

namespace Pan::Cleanliness::Detail
{
	namespace
	{
		double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
		Vec3d Sub(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
		Vec3d Add(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
		Vec3d Scale(const Vec3d& A, double S) { return Vec3d{ A.X * S, A.Y * S, A.Z * S }; }
		Vec3d Cross(const Vec3d& A, const Vec3d& B)
		{
			return Vec3d{ A.Y * B.Z - A.Z * B.Y, A.Z * B.X - A.X * B.Z, A.X * B.Y - A.Y * B.X };
		}
		Vec3d Normalized(const Vec3d& V)
		{
			const double Len = PanGround::DetMath::Sqrt(Dot(V, V));
			if (!(Len > 0.0)) return Vec3d{ 0.0, 0.0, 0.0 };
			return Vec3d{ V.X / Len, V.Y / Len, V.Z / Len };
		}
		Vec3d FromArray(const double D[3]) { return Vec3d{ D[0], D[1], D[2] }; }

		bool IsFiniteDouble(double V)
		{
			uint64_t Bits = 0;
			std::memcpy(&Bits, &V, sizeof(Bits));
			return ((Bits >> 52) & 0x7FFu) != 0x7FFu;
		}

		/** Plancher d'un double vers un entier, borné (déterministe : conversion exacte). */
		bool FloorToUnits(double V, int64_t& Out)
		{
			if (!IsFiniteDouble(V) || V > 1.0e15 || V < -1.0e15) return false;
			int64_t I = static_cast<int64_t>(V);
			if (static_cast<double>(I) > V) --I;
			Out = I;
			return true;
		}

		/** Point lune-fixe d'un coin (s, t) d'une face, sur la sphère de référence. */
		Vec3d FacePoint(int Face, double S, double T)
		{
			double D[3];
			PanGround::CubeSphere::FaceToDir(Face, S, T, D);
			return Scale(FromArray(D), Pan::Contracts::kMoonRadiusM);
		}
	}

	Vec3d OnReferenceSphere(const Vec3d& P)
	{
		return Scale(Normalized(P), Pan::Contracts::kMoonRadiusM);
	}

	double Distance(const Vec3d& A, const Vec3d& B)
	{
		const Vec3d D = Sub(A, B);
		return PanGround::DetMath::Sqrt(Dot(D, D));
	}

	bool IsFiniteVec(const Vec3d& V)
	{
		return IsFiniteDouble(V.X) && IsFiniteDouble(V.Y) && IsFiniteDouble(V.Z);
	}

	bool BuildTileGeom(MaskTileId Tile, TileGeom& Out)
	{
		int Face = 0;
		int Level = 0;
		uint32_t I = 0;
		uint32_t J = 0;
		PanGround::CubeSphere::DecodeCellId(Tile, Face, Level, I, J);
		const uint32_t Count = uint32_t(1) << kTileLevel;
		if (Level != kTileLevel || Face < 0 || Face > 5 || I >= Count || J >= Count) return false;
		if (PanGround::CubeSphere::MakeCellId(Face, Level, I, J) != Tile) return false;

		double S0 = 0.0, T0 = 0.0, S1 = 0.0, T1 = 0.0;
		PanGround::CubeSphere::CellBounds(Tile, S0, T0, S1, T1);
		const double SM = 0.5 * (S0 + S1);
		const double TM = 0.5 * (T0 + T1);

		TileGeom G;
		const Vec3d Center = FacePoint(Face, SM, TM);
		const Vec3d Up = Normalized(Center);
		// Axe « est » de la tuile = sens des s croissants, ramené dans le plan
		// tangent (ce n'est pas l'est géographique près des pôles).
		const Vec3d Along = Sub(FacePoint(Face, S1, TM), FacePoint(Face, S0, TM));
		const Vec3d East = Normalized(Sub(Along, Scale(Up, Dot(Along, Up))));
		const Vec3d North = Cross(Up, East);

		G.CenterM = Center;
		G.PlaneDistM = Dot(Center, Up);
		G.Frame.Tile = Tile;
		G.Frame.Up = Up;
		G.Frame.East = East;
		G.Frame.North = North;
		G.Frame.Origin = Sub(Center, Add(Scale(East, kTileHalfM), Scale(North, kTileHalfM)));
		G.Frame.TexelSizeM = double(kTexelSizeMm) / 1000.0;
		G.Frame.TexelsPerSide = kTexelsPerSide;
		G.Cell = PanGround::CubeSphere::MakeCellId(Face, Pan::Contracts::kCleanlinessCellLevel,
			I >> (kTileLevel - Pan::Contracts::kCleanlinessCellLevel), J >> (kTileLevel - Pan::Contracts::kCleanlinessCellLevel));

		const double Corners[4][2] = { { S0, T0 }, { S1, T0 }, { S1, T1 }, { S0, T1 } };
		for (int K = 0; K < 4; ++K)
		{
			if (!ProjectToTile(G, FacePoint(Face, Corners[K][0], Corners[K][1]), G.Quad[K])) return false;
		}
		Out = G;
		return true;
	}

	bool ProjectToTile(const TileGeom& Geom, const Vec3d& P, IPoint& Out)
	{
		const double D = Dot(P, Geom.Frame.Up);
		if (!(D > 0.0)) return false;
		const double K = Geom.PlaneDistM / D;
		const Vec3d Q = Sub(Scale(P, K), Geom.Frame.Origin);
		const double UnitsPerM = double(kUnitsPerM);
		return FloorToUnits(Dot(Q, Geom.Frame.East) * UnitsPerM, Out.X)
			&& FloorToUnits(Dot(Q, Geom.Frame.North) * UnitsPerM, Out.Y);
	}

	bool StrokeDirection(const TileGeom& Geom, const Vec3d& From, const Vec3d& To, int64_t& OutUx, int64_t& OutUy)
	{
		const double DA = Dot(From, Geom.Frame.Up);
		const double DB = Dot(To, Geom.Frame.Up);
		if (!(DA > 0.0) || !(DB > 0.0)) return false;
		const Vec3d A = Scale(From, Geom.PlaneDistM / DA);
		const Vec3d B = Scale(To, Geom.PlaneDistM / DB);
		const Vec3d D = Sub(B, A);
		const double DX = Dot(D, Geom.Frame.East);
		const double DY = Dot(D, Geom.Frame.North);
		const double Len = PanGround::DetMath::Sqrt(DX * DX + DY * DY);
		if (!(Len > 1.0e-9)) return false;
		const double Scale16 = double(kDirScale);
		return FloorToUnits(DX / Len * Scale16 + 0.5, OutUx) && FloorToUnits(DY / Len * Scale16 + 0.5, OutUy);
	}

	bool MakeTileZone(const TileGeom& Geom, const ForbiddenZone& Zone, TileZone& Out)
	{
		if (!IsFiniteVec(Zone.Center) || !(Zone.RadiusM > 0.0) || Zone.RadiusM > 50000.0) return false;
		const Vec3d Dir = Normalized(Zone.Center);
		// Zone trop loin (ou de l'autre côté) : rien à faire dans cette tuile.
		const Vec3d OnSphere = Scale(Dir, Pan::Contracts::kMoonRadiusM);
		if (Distance(OnSphere, Geom.CenterM) > Zone.RadiusM + kTileHalfDiagM + 1.0) return false;

		TileZone Z;
		Z.Zone = Zone.Zone;
		Z.Shape = Zone.Shape;
		if (!ProjectToTile(Geom, OnSphere, Z.Center)) return false;
		int64_t RadiusUnits = 0;
		if (!FloorToUnits(Zone.RadiusM * double(kUnitsPerM), RadiusUnits)) return false;

		if (Zone.Shape == ZoneShape::Circle)
		{
			Z.Radius2 = uint64_t(RadiusUnits) * uint64_t(RadiusUnits);
			Z.MinY = Z.Center.Y - RadiusUnits;
			Z.MaxY = Z.Center.Y + RadiusUnits;
		}
		else if (Zone.Shape == ZoneShape::Polygon)
		{
			const int N = Zone.NumVertices > Pan::Contracts::kMaxZoneVertices ? Pan::Contracts::kMaxZoneVertices : int(Zone.NumVertices);
			if (N < 3) return false;
			// Sommets donnés dans le plan tangent au centre de la zone (LocalFrameAt),
			// à la distance du centre : ramenés dans le plan de la tuile par projection centrale.
			Vec3d ZE, ZN, ZU;
			Pan::Contracts::LocalFrameAt(Zone.Center, ZE, ZN, ZU);
			const double CenterLen = PanGround::DetMath::Sqrt(Dot(Zone.Center, Zone.Center));
			const Vec3d Base = Scale(ZU, CenterLen);
			Z.NumVertices = N;
			Z.MinY = kUnbounded;
			Z.MaxY = -kUnbounded;
			for (int V = 0; V < N; ++V)
			{
				const Vec3d Pt = Add(Base, Add(Scale(ZE, Zone.Vertices[V].EastM), Scale(ZN, Zone.Vertices[V].NorthM)));
				if (!ProjectToTile(Geom, Pt, Z.Vertices[V])) return false;
				Z.MinY = std::min(Z.MinY, Z.Vertices[V].Y);
				Z.MaxY = std::max(Z.MaxY, Z.Vertices[V].Y);
			}
		}
		else
		{
			return false;
		}

		// Recouvre-t-elle le carré de la tuile (boîte englobante) ?
		const int64_t MinX = Z.Center.X - RadiusUnits;
		const int64_t MaxX = Z.Center.X + RadiusUnits;
		const int64_t MinYBox = Z.Center.Y - RadiusUnits;
		const int64_t MaxYBox = Z.Center.Y + RadiusUnits;
		if (MaxX < 0 || MaxYBox < 0 || MinX >= kTileUnits || MinYBox >= kTileUnits) return false;
		Out = Z;
		return true;
	}

	bool WorldToTexelImpl(const MaskTileFrame& Frame, const Vec3d& Where, double& OutX, double& OutY)
	{
		const double D = Dot(Where, Frame.Up);
		if (!(D > 0.0) || !(Frame.TexelSizeM > 0.0)) return false;
		const double K = Dot(Frame.Origin, Frame.Up) / D;
		const Vec3d Q = Sub(Scale(Where, K), Frame.Origin);
		OutX = Dot(Q, Frame.East) / Frame.TexelSizeM;
		OutY = Dot(Q, Frame.North) / Frame.TexelSizeM;
		return true;
	}

	bool PointInLoadRange(const Vec3d& Where, const Vec3d& TileCenterM, double RadiusM)
	{
		return Distance(OnReferenceSphere(Where), TileCenterM) <= RadiusM;
	}

	void ResidencyScanPoints(const Vec3d& Focus, double RadiusM, double StepM, std::vector<Vec3d>& Out)
	{
		Out.clear();
		Vec3d E, N, U;
		Pan::Contracts::LocalFrameAt(Focus, E, N, U);
		const Vec3d Base = Scale(U, Pan::Contracts::kMoonRadiusM);
		const int Steps = int(RadiusM / StepM) + 1;
		const double R2 = (RadiusM + StepM) * (RadiusM + StepM);
		for (int GY = -Steps; GY <= Steps; ++GY)
		{
			for (int GX = -Steps; GX <= Steps; ++GX)
			{
				const double X = double(GX) * StepM;
				const double Y = double(GY) * StepM;
				if (X * X + Y * Y > R2) continue;
				Out.push_back(Add(Base, Add(Scale(E, X), Scale(N, Y))));
			}
		}
	}

	/** Coins de l'empreinte d'un passage, en 3D (pour charger leurs tuiles sur l'hôte). */
	void StrokeCorners(const Vec3d& From, const Vec3d& To, double HalfWidthM, Vec3d (&Out)[4])
	{
		const Vec3d Mid = Scale(Add(From, To), 0.5);
		const Vec3d Up = Normalized(Mid);
		Vec3d Side = Cross(Up, Sub(To, From));
		Side = Normalized(Side);
		const Vec3d Off = Scale(Side, HalfWidthM);
		Out[0] = Add(From, Off);
		Out[1] = Sub(From, Off);
		Out[2] = Add(To, Off);
		Out[3] = Sub(To, Off);
	}

	void NeighborTiles(MaskTileId Tile, MaskTileId (&Out)[8])
	{
		int Face = 0, Level = 0;
		uint32_t I = 0, J = 0;
		PanGround::CubeSphere::DecodeCellId(Tile, Face, Level, I, J);
		double S0 = 0.0, T0 = 0.0, S1 = 0.0, T1 = 0.0;
		PanGround::CubeSphere::CellBounds(Tile, S0, T0, S1, T1);
		const double W = S1 - S0;
		const double SM = 0.5 * (S0 + S1);
		const double TM = 0.5 * (T0 + T1);
		int N = 0;
		for (int DJ = -1; DJ <= 1; ++DJ)
		{
			for (int DI = -1; DI <= 1; ++DI)
			{
				if (DI == 0 && DJ == 0) continue;
				// Au-delà du bord de la face, la direction tombe sur la face voisine.
				double D[3];
				PanGround::CubeSphere::FaceToDir(Face, SM + double(DI) * W, TM + double(DJ) * W, D);
				Out[N++] = PanGround::CubeSphere::CellIdAt(D, kTileLevel);
			}
		}
	}

	/** Contrôles en double d'un passage (valeurs, longueur, vitesse). */
	int ClassifyStrokeGeometry(const Pan::Contracts::CleanStroke& Stroke, int32_t MaxHeadSpeedMmPerS, int32_t MaxWidthMm, double& OutLengthM)
	{
		// 0 = bon, 1 = mal formé, 2 = trop rapide.
		if (!IsFiniteVec(Stroke.From) || !IsFiniteVec(Stroke.To) || !IsFiniteVec(Stroke.Up)) return 1;
		const double R = Pan::Contracts::kMoonRadiusM;
		const double LenFrom = PanGround::DetMath::Sqrt(Dot(Stroke.From, Stroke.From));
		const double LenTo = PanGround::DetMath::Sqrt(Dot(Stroke.To, Stroke.To));
		if (LenFrom < R - 25000.0 || LenFrom > R + 25000.0 || LenTo < R - 25000.0 || LenTo > R + 25000.0) return 1;
		const double UpLen2 = Dot(Stroke.Up, Stroke.Up);
		if (UpLen2 < 0.25 || UpLen2 > 4.0) return 1;
		// La normale doit pointer vers le haut (pente < ~78°).
		const double Cos = Dot(Stroke.Up, Stroke.From) / (PanGround::DetMath::Sqrt(UpLen2) * LenFrom);
		if (!(Cos > 0.2)) return 1;
		const double Len = Distance(Stroke.From, Stroke.To);
		if (Len * 1000.0 > double(kMaxStrokeLengthMm)) return 1;
		OutLengthM = Len;
		// Débit, pas vitesse (6 décembre 2026 : la tête colle au curseur et
		// s'amincit quand le geste va plus vite que l'outil) :
		// largeur (mm) × longueur (mm) × 10⁶ > largeur max × vitesse (mm/s) × durée (ms) × tolérance (‰).
		// À pleine largeur, c'est l'ancienne règle de vitesse.
		const double Width = double(Stroke.WidthMm > 0 ? Stroke.WidthMm : 1);
		const double MaxWidth = double(MaxWidthMm > 0 ? MaxWidthMm : (Stroke.WidthMm > 0 ? Stroke.WidthMm : 1));
		const double Allowed = MaxWidth * double(MaxHeadSpeedMmPerS) * double(Stroke.DurationMs) * double(kSpeedTolerancePermil);
		if (Width * Len * 1000.0 * 1.0e6 > Allowed) return 2;
		return 0;
	}
}

PAN_FP_STRICT_END
