// Pansélinos - lot E0-8 : catalogue patrimonial (Base Tranquillité).
// Mode flottant strict (PanFloatModel.h du lot B) : les positions résolues sont
// identiques sur chaque PC, quel que soit le mode /fp du module.
#include "Heritage/PanHeritageCatalog.h"

#include "GroundPatch/PanDetMath.h"
#include "../GroundPatch/PanFloatModel.h"

#include <cstring>
#include <map>

PAN_FP_STRICT_BEGIN

#include "PanHeritageData.inl"

namespace Pan::Heritage
{
	using namespace Pan::Contracts;

	namespace
	{
		std::vector<std::string> SplitIds(const char* List)
		{
			std::vector<std::string> Out;
			if (!List) return Out;
			std::string Cur;
			for (const char* P = List; *P; ++P)
			{
				if (*P == ',')
				{
					if (!Cur.empty()) Out.push_back(Cur);
					Cur.clear();
				}
				else
				{
					Cur.push_back(*P);
				}
			}
			if (!Cur.empty()) Out.push_back(Cur);
			return Out;
		}

		Vec3d AddLocal(const Vec3d& Origin, double EastM, double NorthM)
		{
			Vec3d East, North, Up;
			LocalFrameAt(Origin, East, North, Up);
			return Vec3d{
				Origin.X + East.X * EastM + North.X * NorthM,
				Origin.Y + East.Y * EastM + North.Y * NorthM,
				Origin.Z + East.Z * EastM + North.Z * NorthM };
		}

		uint64_t HashDouble(uint64_t H, double V)
		{
			uint64_t Bits = 0;
			std::memcpy(&Bits, &V, sizeof(Bits));
			return HashU64(H, Bits);
		}

		uint64_t HashString(uint64_t H, const std::string& S)
		{
			H = HashBytes(S.data(), S.size(), H);
			return HashU64(H, S.size());
		}
	}

	HeritageCatalog HeritageCatalog::LoadBuiltIn()
	{
		return LoadRecords(
			Data::kSources, sizeof(Data::kSources) / sizeof(Data::kSources[0]),
			Data::kSites, sizeof(Data::kSites) / sizeof(Data::kSites[0]),
			Data::kZones, sizeof(Data::kZones) / sizeof(Data::kZones[0]),
			Data::kObjects, sizeof(Data::kObjects) / sizeof(Data::kObjects[0]),
			Data::kPrimitives, sizeof(Data::kPrimitives) / sizeof(Data::kPrimitives[0]));
	}

	HeritageCatalog HeritageCatalog::LoadRecords(
		const Data::SourceRecord* Sources, size_t NumSources,
		const Data::SiteRecord* Sites, size_t NumSites,
		const Data::ZoneRecord* Zones, size_t NumZones,
		const Data::ObjectRecord* Objects, size_t NumObjects,
		const Data::PrimitiveRecord* Primitives, size_t NumPrimitives)
	{
		HeritageCatalog C;
		auto Fail = [](const std::string& Why) -> HeritageCatalog
		{
			HeritageCatalog Empty;
			Empty.Error = Why;
			return Empty;
		};

		std::map<uint32_t, std::string> Ids; // règle 5 : deux clés de même identifiant = échec
		auto Claim = [&Ids](const char* Key, std::string& OutWhy) -> uint32_t
		{
			if (!Key || !*Key)
			{
				OutWhy = "clé vide";
				return 0;
			}
			const uint32_t Id = KeyToId(Key);
			auto It = Ids.find(Id);
			if (It != Ids.end())
			{
				OutWhy = std::string("collision de KeyToId entre « ") + Key + " » et « " + It->second + " »";
				return 0;
			}
			Ids.emplace(Id, Key);
			return Id;
		};
		std::string Why;

		for (size_t I = 0; I < NumSources; ++I)
		{
			C.SourceList.push_back(SourceInfo{ Sources[I].Id, Sources[I].Citation, Sources[I].Url });
		}

		for (size_t I = 0; I < NumSites; ++I)
		{
			SiteInfo S;
			S.Base.Site = Claim(Sites[I].Key, Why);
			if (!S.Base.Site) return Fail("site : " + Why);
			S.Base.Key = Sites[I].Key;
			S.Base.QuietRadiusM = Sites[I].QuietRadiusM;
			S.NameKey = Sites[I].NameKey;
			S.CodexKey = Sites[I].CodexKey;
			S.CenterObject = KeyToId(Sites[I].CenterObject);
			S.ScanRangeM = Sites[I].ScanRangeM;
			S.TreatedAreaCm2 = static_cast<AreaCm2>(Sites[I].TreatedAreaCm2);
			if (!(S.Base.QuietRadiusM > 0.0) || !(S.ScanRangeM > 0.0) || S.TreatedAreaCm2 < 0)
				return Fail(std::string("site ") + Sites[I].Key + " : rayons ou aire invalides");
			C.SiteList.push_back(S);
		}

		// Objets, dans l'ordre du fichier : un décalage ne désigne qu'un objet déjà résolu.
		for (size_t I = 0; I < NumObjects; ++I)
		{
			const Data::ObjectRecord& R = Objects[I];
			ObjectInfo O;
			O.Base.Object = Claim(R.Key, Why);
			if (!O.Base.Object) return Fail("objet : " + Why);
			O.Base.Key = R.Key;
			O.Base.Site = KeyToId(R.Site);
			if (!C.FindSite(O.Base.Site)) return Fail(std::string("objet ") + R.Key + " : site inconnu");
			if (R.Form == PositionForm::LatLon)
			{
				O.Base.Where = FromLatLonHeight(R.LatDeg, R.LonDeg, R.HeightM);
			}
			else if (R.Form == PositionForm::Offset)
			{
				const ObjectInfo* From = C.FindObject(R.From);
				if (!From) return Fail(std::string("objet ") + R.Key + " : référence inconnue ou définie après");
				// Décalage dans le plan tangent, puis ramené à la hauteur de la référence.
				const Vec3d P = AddLocal(From->Base.Where, R.EastM, R.NorthM);
				double Lat = 0.0, Lon = 0.0, H = 0.0;
				ToLatLonHeight(P, Lat, Lon, H);
				O.Base.Where = FromLatLonHeight(Lat, Lon, From->HeightM);
			}
			else
			{
				return Fail(std::string("objet ") + R.Key + " : forme de position inconnue");
			}
			ToLatLonHeight(O.Base.Where, O.LatDeg, O.LonDeg, O.HeightM);
			O.UncertaintyM = R.UncertaintyM;
			O.Base.bEstimatedPosition = R.bEstimated;
			if (R.UncertaintyM > kEstimatedAboveM && !R.bEstimated)
				return Fail(std::string("objet ") + R.Key + " : incertitude > 3 m sans « position estimée »");
			O.FootprintRadiusM = R.FootprintRadiusM;
			if (!(O.FootprintRadiusM > 0.0)) return Fail(std::string("objet ") + R.Key + " : emprise nulle");
			O.bScannable = R.bScannable;
			O.NameKey = std::string("patrimoine.") + R.Key + ".nom";
			O.CodexKey = std::string("codex.") + R.Key;
			O.ModelKey = R.Model ? R.Model : "";
			O.Sources = SplitIds(R.Sources);
			if (O.Sources.empty()) return Fail(std::string("objet ") + R.Key + " : aucune source");
			for (const std::string& Id : O.Sources)
			{
				if (!C.FindSource(Id)) return Fail(std::string("objet ") + R.Key + " : source inconnue " + Id);
			}
			if (R.NumPrimitives < 0 || R.FirstPrimitive < 0 || size_t(R.FirstPrimitive) + size_t(R.NumPrimitives) > NumPrimitives)
				return Fail(std::string("objet ") + R.Key + " : formes de remplacement hors table");
			for (int K = 0; K < R.NumPrimitives; ++K)
			{
				const Data::PrimitiveRecord& PR = Primitives[size_t(R.FirstPrimitive + K)];
				Primitive Prim;
				Prim.Shape = PR.Shape;
				for (int A = 0; A < 3; ++A)
				{
					Prim.SizeM[A] = PR.SizeM[A];
					Prim.OffsetM[A] = PR.OffsetM[A];
				}
				Prim.YawDeg = PR.YawDeg;
				Prim.bLying = PR.bLying;
				O.Placeholder.push_back(Prim);
			}
			C.ObjectList.push_back(O);
			for (SiteInfo& S : C.SiteList)
			{
				if (S.Base.Site == O.Base.Site) S.Objects.push_back(O.Base.Object);
			}
		}

		// Centres des sites : la position de leur objet central.
		for (SiteInfo& S : C.SiteList)
		{
			const ObjectInfo* Center = C.FindObject(S.CenterObject);
			if (!Center || Center->Base.Site != S.Base.Site)
				return Fail("site " + S.Base.Key + " : objet central inconnu ou hors du site");
			S.Base.Center = Center->Base.Where;
			S.CenterLatDeg = Center->LatDeg;
			S.CenterLonDeg = Center->LonDeg;
		}

		// Zones : cercles centrés sur le centre de leur site (v1).
		for (size_t I = 0; I < NumZones; ++I)
		{
			ForbiddenZone Z;
			Z.Zone = Claim(Zones[I].Key, Why);
			if (!Z.Zone) return Fail("zone : " + Why);
			Z.Site = KeyToId(Zones[I].Site);
			const SiteInfo* S = nullptr;
			for (const SiteInfo& Candidate : C.SiteList)
			{
				if (Candidate.Base.Site == Z.Site) S = &Candidate;
			}
			if (!S) return Fail(std::string("zone ") + Zones[I].Key + " : site inconnu");
			if (!(Zones[I].RadiusM > 0.0)) return Fail(std::string("zone ") + Zones[I].Key + " : rayon nul");
			Z.Shape = ZoneShape::Circle;
			Z.Center = S->Base.Center;
			Z.RadiusM = Zones[I].RadiusM;
			for (const std::string& Id : SplitIds(Zones[I].Sources))
			{
				if (!C.FindSource(Id)) return Fail(std::string("zone ") + Zones[I].Key + " : source inconnue " + Id);
			}
			C.ZoneList.push_back(Z);
			for (SiteInfo& Site : C.SiteList)
			{
				if (Site.Base.Site == Z.Site) Site.Zones.push_back(Z.Zone);
			}
		}
		return C;
	}

	void HeritageCatalog::GetSites(std::vector<HeritageSite>& Out) const
	{
		Out.clear();
		for (const SiteInfo& S : SiteList) Out.push_back(S.Base);
	}

	void HeritageCatalog::GetObjects(std::vector<HeritageObject>& Out) const
	{
		Out.clear();
		for (const ObjectInfo& O : ObjectList) Out.push_back(O.Base);
	}

	void HeritageCatalog::GetForbiddenZones(std::vector<ForbiddenZone>& Out) const
	{
		Out = ZoneList;
	}

	SiteId HeritageCatalog::QuietSiteAt(const Vec3d& Where) const
	{
		// Distance mesurée au niveau du centre du site : la hauteur ne compte pas.
		for (const SiteInfo& S : SiteList)
		{
			ForbiddenZone Quiet;
			Quiet.Shape = ZoneShape::Circle;
			Quiet.Center = S.Base.Center;
			Quiet.RadiusM = S.Base.QuietRadiusM;
			if (ZoneContains(Quiet, Where)) return S.Base.Site;
		}
		return 0;
	}

	const SiteInfo* HeritageCatalog::FindSite(SiteId Site) const
	{
		for (const SiteInfo& S : SiteList)
		{
			if (S.Base.Site == Site) return &S;
		}
		return nullptr;
	}

	const ObjectInfo* HeritageCatalog::FindObject(HeritageObjectId Object) const
	{
		for (const ObjectInfo& O : ObjectList)
		{
			if (O.Base.Object == Object) return &O;
		}
		return nullptr;
	}

	const ObjectInfo* HeritageCatalog::FindObject(const char* Key) const
	{
		return Key ? FindObject(KeyToId(Key)) : nullptr;
	}

	const SourceInfo* HeritageCatalog::FindSource(const std::string& Id) const
	{
		for (const SourceInfo& S : SourceList)
		{
			if (S.Id == Id) return &S;
		}
		return nullptr;
	}

	bool HeritageCatalog::IsForbidden(const Vec3d& Where) const
	{
		return ForbiddenZoneAt(Where) != 0;
	}

	ZoneId HeritageCatalog::ForbiddenZoneAt(const Vec3d& Where) const
	{
		for (const ForbiddenZone& Z : ZoneList)
		{
			if (ZoneContains(Z, Where)) return Z.Zone;
		}
		return 0;
	}

	uint64_t HeritageCatalog::ContentHash() const
	{
		uint64_t H = kFnvOffset;
		H = HashU64(H, uint64_t(kHeritageDataFormat));
		for (const SiteInfo& S : SiteList)
		{
			H = HashU64(H, S.Base.Site);
			H = HashDouble(H, S.Base.Center.X);
			H = HashDouble(H, S.Base.Center.Y);
			H = HashDouble(H, S.Base.Center.Z);
			H = HashDouble(H, S.Base.QuietRadiusM);
			H = HashDouble(H, S.ScanRangeM);
			H = HashU64(H, uint64_t(S.TreatedAreaCm2));
		}
		for (const ObjectInfo& O : ObjectList)
		{
			H = HashU64(H, O.Base.Object);
			H = HashU64(H, O.Base.Site);
			H = HashDouble(H, O.Base.Where.X);
			H = HashDouble(H, O.Base.Where.Y);
			H = HashDouble(H, O.Base.Where.Z);
			H = HashU64(H, O.Base.bEstimatedPosition ? 1u : 0u);
			H = HashDouble(H, O.FootprintRadiusM);
			H = HashString(H, O.ModelKey);
		}
		for (const ForbiddenZone& Z : ZoneList)
		{
			H = HashU64(H, Z.Zone);
			H = HashU64(H, Z.Site);
			H = HashDouble(H, Z.RadiusM);
		}
		return H;
	}
}

PAN_FP_STRICT_END
