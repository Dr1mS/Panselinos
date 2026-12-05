// Pansélinos - Contrats de l'ère 0 (lot E0-0)
// Géométrie partagée des contrats, en mode flottant strict (voir
// PanFloatModel.h du lot B) : même résultat sur chaque PC, que le fichier
// appelant soit compilé en /fp:fast ou non.
#include "Contracts/PanHeritage.h"

#include "GroundPatch/PanCubeSphere.h"
#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

PAN_FP_STRICT_BEGIN

namespace Pan::Contracts
{
	namespace
	{
		double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }

		Vec3d Sub(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }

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
	}

	void LocalFrameAt(const Vec3d& Where, Vec3d& OutEast, Vec3d& OutNorth, Vec3d& OutUp)
	{
		OutUp = Normalized(Where);
		Vec3d East = Cross(Vec3d{ 0.0, 0.0, 1.0 }, OutUp);
		// Aux pôles (à ~1 mm près de l'axe), Est n'est pas défini : on prend l'axe Y lune-fixe.
		if (Dot(East, East) < 1e-18)
		{
			East = Vec3d{ 0.0, 1.0, 0.0 };
		}
		OutEast = Normalized(East);
		OutNorth = Cross(OutUp, OutEast);
	}

	LocalXY ToLocalXY(const Vec3d& Origin, const Vec3d& Point)
	{
		Vec3d East, North, Up;
		LocalFrameAt(Origin, East, North, Up);
		const Vec3d D = Sub(Point, Origin);
		return LocalXY{ Dot(D, East), Dot(D, North) };
	}

	double DistanceM(const Vec3d& A, const Vec3d& B)
	{
		const Vec3d D = Sub(A, B);
		return PanGround::DetMath::Sqrt(Dot(D, D));
	}

	bool ZoneContains(const ForbiddenZone& Zone, const Vec3d& Point)
	{
		// Le point est ramené sur la sphère du centre de la zone, pour que la
		// hauteur du joueur ou de l'outil ne change pas le résultat.
		const double CenterLen = PanGround::DetMath::Sqrt(Dot(Zone.Center, Zone.Center));
		const Vec3d Dir = Normalized(Point);
		const Vec3d OnSphere{ Dir.X * CenterLen, Dir.Y * CenterLen, Dir.Z * CenterLen };
		if (Dot(Dir, Zone.Center) <= 0.0) return false; // autre hémisphère
		const LocalXY P = ToLocalXY(Zone.Center, OnSphere);
		const double R2 = P.EastM * P.EastM + P.NorthM * P.NorthM;
		if (R2 > Zone.RadiusM * Zone.RadiusM) return false;
		if (Zone.Shape == ZoneShape::Circle) return true;
		if (Zone.Shape != ZoneShape::Polygon || Zone.NumVertices < 3) return false;

		const int N = Zone.NumVertices > kMaxZoneVertices ? kMaxZoneVertices : int(Zone.NumVertices);
		bool bInside = false;
		for (int I = 0, J = N - 1; I < N; J = I++)
		{
			const LocalXY& A = Zone.Vertices[I];
			const LocalXY& B = Zone.Vertices[J];
			if ((A.NorthM > P.NorthM) != (B.NorthM > P.NorthM))
			{
				const double T = (P.NorthM - A.NorthM) / (B.NorthM - A.NorthM);
				const double XCross = A.EastM + T * (B.EastM - A.EastM);
				if (P.EastM < XCross) bInside = !bInside;
			}
		}
		return bInside;
	}

	Vec3d FromLatLonHeight(double LatDeg, double LonDeg, double HeightM)
	{
		double U[3];
		PanGround::DetMath::LatLonToUnit(LatDeg, LonDeg, U);
		const double R = kMoonRadiusM + HeightM;
		return Vec3d{ U[0] * R, U[1] * R, U[2] * R };
	}

	void ToLatLonHeight(const Vec3d& Where, double& OutLatDeg, double& OutLonDeg, double& OutHeightM)
	{
		const double V[3] = { Where.X, Where.Y, Where.Z };
		PanGround::DetMath::UnitToLatLon(V, OutLatDeg, OutLonDeg);
		OutHeightM = PanGround::DetMath::Sqrt(Dot(Where, Where)) - kMoonRadiusM;
	}

	CellId CellIdAt(const Vec3d& Where, int Level)
	{
		const double V[3] = { Where.X, Where.Y, Where.Z };
		return PanGround::CubeSphere::CellIdAt(V, Level);
	}
}

PAN_FP_STRICT_END
