// Pansélinos - lot E0-8 : densités patrimoniales pour le patch de sol du lot B.
// Mode flottant strict : la densité décide du nombre de cratères et de blocs
// semés, elle doit donc être identique sur chaque PC (semis déterministe, GDD §2.5).
#include "Heritage/PanHeritageGround.h"

#include "GroundPatch/PanCubeSphere.h"
#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

#include <algorithm>

PAN_FP_STRICT_BEGIN

namespace Pan::Heritage
{
	using namespace Pan::Contracts;
	namespace DetMath = PanGround::DetMath;

	namespace
	{
		constexpr double kMarginM = 5.0;           // marge fixe en plus des bornes
		constexpr double kCellSafetyFactor = 1.05; // les cellules voisines peuvent être un peu plus grandes

		double HorizontalDistanceM(const Vec3d& A, const Vec3d& B)
		{
			const LocalXY P = ToLocalXY(A, B);
			return DetMath::Sqrt(P.EastM * P.EastM + P.NorthM * P.NorthM);
		}

		Vec3d Scaled(const Vec3d& V, double S) { return Vec3d{ V.X * S, V.Y * S, V.Z * S }; }

		double Length(const Vec3d& V) { return DetMath::Sqrt(V.X * V.X + V.Y * V.Y + V.Z * V.Z); }
	}

	double CraterRimBoundFactor(const PanGround::PanGroundParams& P)
	{
		// Même borne que ReachFactorBound du lot B (PanGroundPatch.cpp), sans le
		// facteur 2 qui couvre le tablier d'éjectas : rempart irrégulier et ellipse.
		return (1.0 + P.craterRimIrregularity * 1.5 * 2.0 * 1.75)
			* (1.0 + std::max(P.craterEllipticity, P.craterObliqueEllipticity));
	}

	double FeatureCellHalfDiagonalM(const Vec3d& Where, const PanGround::PanGroundParams& P)
	{
		const double V[3] = { Where.X, Where.Y, Where.Z };
		const uint64_t Cell = PanGround::CubeSphere::CellIdAt(V, P.featureLevel);
		double S0 = 0.0, T0 = 0.0, S1 = 0.0, T1 = 0.0;
		PanGround::CubeSphere::CellBounds(Cell, S0, T0, S1, T1);
		const int Face = int((Cell >> 61) & 7);
		double C[3];
		PanGround::CubeSphere::CellCenterDir(Cell, C);
		const Vec3d Center{ C[0] * P.moonRadiusM, C[1] * P.moonRadiusM, C[2] * P.moonRadiusM };
		const double CornerS[4] = { S0, S1, S0, S1 };
		const double CornerT[4] = { T0, T0, T1, T1 };
		double Max = 0.0;
		for (int K = 0; K < 4; ++K)
		{
			double D[3];
			PanGround::CubeSphere::FaceToDir(Face, CornerS[K], CornerT[K], D);
			const Vec3d Corner{ D[0] * P.moonRadiusM, D[1] * P.moonRadiusM, D[2] * P.moonRadiusM };
			Max = std::max(Max, DistanceM(Center, Corner));
		}
		return Max * kCellSafetyFactor;
	}

	std::vector<SiteClearance> ComputeClearances(const HeritageCatalog& Catalog,
		const PanGround::PanGroundParams& P, double RampM)
	{
		std::vector<SiteClearance> Out;
		const double MaxCraterR = 0.5 * P.craterMaxDiameterM;
		const double MaxRockR = 0.5 * P.rockMaxDiameterM;
		const double RimReach = CraterRimBoundFactor(P) * MaxCraterR;
		// Un cratère frais assez grand sème des blocs jusqu'à ejectaMaxRangeRadii rayons :
		// ces blocs dépendent de la densité de cratères, pas de celle des blocs.
		const double EjectaReach = P.ejectaMaxRangeRadii * MaxCraterR + MaxRockR;
		for (const SiteInfo& S : Catalog.Sites())
		{
			SiteClearance C;
			C.Site = S.Base.Site;
			C.CenterLatDeg = S.CenterLatDeg;
			C.CenterLonDeg = S.CenterLonDeg;
			for (HeritageObjectId Id : S.Objects)
			{
				const ObjectInfo* O = Catalog.FindObject(Id);
				if (!O) continue;
				C.ObjectsExtentM = std::max(C.ObjectsExtentM, HorizontalDistanceM(S.Base.Center, O->Base.Where) + O->FootprintRadiusM);
			}
			const double HalfDiag = FeatureCellHalfDiagonalM(S.Base.Center, P);
			C.CraterZeroM = C.ObjectsExtentM + std::max(RimReach, EjectaReach) + HalfDiag + kMarginM;
			C.RockZeroM = C.ObjectsExtentM + MaxRockR + HalfDiag + kMarginM;
			C.RampM = RampM > 0.0 ? RampM : 0.0;
			Out.push_back(C);
		}
		return Out;
	}

	double HeritageDensityAt(const std::vector<SiteClearance>& Clearances, double LatDeg, double LonDeg, bool bRocks)
	{
		double M = 1.0;
		if (Clearances.empty()) return M;
		const Vec3d Point = FromLatLonHeight(LatDeg, LonDeg, 0.0);
		for (const SiteClearance& C : Clearances)
		{
			const double Zero = bRocks ? C.RockZeroM : C.CraterZeroM;
			const Vec3d Center = FromLatLonHeight(C.CenterLatDeg, C.CenterLonDeg, 0.0);
			const double D = DistanceM(Point, Center);
			double Site = 1.0;
			if (D <= Zero) Site = 0.0;
			else if (C.RampM > 0.0 && D < Zero + C.RampM) Site = (D - Zero) / C.RampM;
			M = std::min(M, Site);
		}
		return M;
	}

	void ApplyHeritageDensity(const HeritageCatalog& Catalog, PanGround::PanGroundParams& InOut, double RampM)
	{
		const std::vector<SiteClearance> Clearances = ComputeClearances(Catalog, InOut, RampM);
		const PanGround::PanDensitySampler PrevCraters = InOut.craterDensityAt;
		const PanGround::PanDensitySampler PrevRocks = InOut.rockDensityAt;
		InOut.craterDensityAt = [Clearances, PrevCraters](double LatDeg, double LonDeg) -> double
		{
			const double Base = PrevCraters ? PrevCraters(LatDeg, LonDeg) : 1.0;
			return Base * HeritageDensityAt(Clearances, LatDeg, LonDeg, false);
		};
		InOut.rockDensityAt = [Clearances, PrevRocks](double LatDeg, double LonDeg) -> double
		{
			const double Base = PrevRocks ? PrevRocks(LatDeg, LonDeg) : 1.0;
			return Base * HeritageDensityAt(Clearances, LatDeg, LonDeg, true);
		};
	}

	std::vector<ExclusionDisc> MakeExclusionDiscs(const HeritageCatalog& Catalog, double MarginM)
	{
		std::vector<ExclusionDisc> Out;
		for (const ObjectInfo& O : Catalog.Objects())
		{
			const double Len = Length(O.Base.Where);
			if (!(Len > 0.0)) continue;
			ExclusionDisc D;
			D.Dir[0] = O.Base.Where.X / Len;
			D.Dir[1] = O.Base.Where.Y / Len;
			D.Dir[2] = O.Base.Where.Z / Len;
			D.RadiusM = O.FootprintRadiusM + (MarginM > 0.0 ? MarginM : 0.0);
			D.Object = O.Base.Object;
			Out.push_back(D);
		}
		return Out;
	}

	std::vector<GroundIntrusion> FindGroundIntrusions(const HeritageCatalog& Catalog,
		const PanGround::PanPatchResult& Patch, const PanGround::PanGroundParams& P)
	{
		std::vector<GroundIntrusion> Out;
		if (!Patch.valid) return Out;
		const PanGround::PanPatchFrame& F = Patch.frame;
		const Vec3d Origin{ F.origin[0], F.origin[1], F.origin[2] };
		const Vec3d East{ F.east[0], F.east[1], F.east[2] };
		const Vec3d North{ F.north[0], F.north[1], F.north[2] };
		const double OriginLen = Length(Origin);
		const double RimFactor = CraterRimBoundFactor(P);

		struct Local { HeritageObjectId Id; double X; double Y; double R; };
		std::vector<Local> Objects;
		for (const ObjectInfo& O : Catalog.Objects())
		{
			// Objet ramené sur la sphère de l'origine du patch, puis projeté sur son plan.
			const double Len = Length(O.Base.Where);
			if (!(Len > 0.0)) continue;
			const Vec3d OnSphere = Scaled(O.Base.Where, OriginLen / Len);
			const Vec3d D{ OnSphere.X - Origin.X, OnSphere.Y - Origin.Y, OnSphere.Z - Origin.Z };
			Objects.push_back(Local{ O.Base.Object,
				D.X * East.X + D.Y * East.Y + D.Z * East.Z,
				D.X * North.X + D.Y * North.Y + D.Z * North.Z,
				O.FootprintRadiusM });
		}

		for (const PanGround::Crater& C : Patch.craters)
		{
			const double Reach = RimFactor * double(C.radiusM);
			for (const Local& O : Objects)
			{
				const double DX = double(C.pos.x) - O.X, DY = double(C.pos.y) - O.Y;
				const double D = DetMath::Sqrt(DX * DX + DY * DY);
				if (D < Reach + O.R) Out.push_back(GroundIntrusion{ O.Id, false, C.id, D, Reach });
			}
		}
		for (const PanGround::Rock& R : Patch.rocks)
		{
			for (const Local& O : Objects)
			{
				const double DX = double(R.pos.x) - O.X, DY = double(R.pos.y) - O.Y;
				const double D = DetMath::Sqrt(DX * DX + DY * DY);
				if (D < double(R.radiusM) + O.R) Out.push_back(GroundIntrusion{ O.Id, true, R.seed, D, double(R.radiusM) });
			}
		}
		return Out;
	}
}

PAN_FP_STRICT_END
