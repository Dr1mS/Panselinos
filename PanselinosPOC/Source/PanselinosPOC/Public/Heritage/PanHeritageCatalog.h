// Pansélinos - lot E0-8 : Base Tranquillité (site d'Apollo 11).
// Catalogue des sites, objets et zones patrimoniales, en C++17 pur.
//
// GDD §2.3 : les sites historiques se préservent ; traces et objets sont non
// nettoyables ; on balise, on scanne (codex), on nettoie autour ; un site balisé
// compte comme surface traitée ; les positions viennent des cartes NASA / LROC,
// et un objet sans source précise est signalé « position estimée ».
//
// Les données viennent de PanselinosPOC/Data/Heritage/apollo11.json, compilées
// dans Private/Heritage/PanHeritageData.inl par tools/heritage/make_heritage_data.py.
// Les positions lune-fixes sont calculées au chargement avec la géométrie
// stricte des contrats (même résultat sur chaque PC).
#pragma once

#include "Contracts/PanContracts.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::Heritage
{
	using Pan::Contracts::AreaCm2;
	using Pan::Contracts::ForbiddenZone;
	using Pan::Contracts::HeritageObject;
	using Pan::Contracts::HeritageObjectId;
	using Pan::Contracts::HeritageSite;
	using Pan::Contracts::SiteId;
	using Pan::Contracts::Vec3d;
	using Pan::Contracts::ZoneId;

	/** Version du format de Data/Heritage/ lu par ce code. */
	constexpr int kHeritageDataFormat = 1;

	/** Au-delà de cette incertitude (m), un objet est forcément « position estimée ». */
	constexpr double kEstimatedAboveM = 3.0;

	// ------------------------------------------------------------------------
	// Enregistrements bruts (tels que générés dans PanHeritageData.inl).
	// ------------------------------------------------------------------------

	enum class PositionForm : uint8_t
	{
		LatLon = 1,  // latitude, longitude (degrés), hauteur au-dessus de la sphère de référence (m)
		Offset = 2,  // mètres vers l'est et le nord dans le plan tangent de l'objet « From »
	};

	/** Forme simple pour remplacer un modèle 3D en attendant son import (PC). */
	enum class PlaceholderShape : uint8_t
	{
		Box = 1,
		Cylinder = 2,  // SizeM : diamètres X, Y et hauteur Z
		Sphere = 3,    // SizeM : diamètres (ellipsoïde)
	};

	namespace Data
	{
		struct SourceRecord
		{
			const char* Id;
			const char* Citation;
			const char* Url;
		};

		struct SiteRecord
		{
			const char* Key;
			const char* NameKey;
			const char* CodexKey;
			const char* CenterObject;
			double QuietRadiusM;
			double ScanRangeM;
			long long TreatedAreaCm2;
		};

		struct ZoneRecord
		{
			const char* Key;
			const char* Site;
			const char* Sources;  // identifiants séparés par des virgules
			double RadiusM;       // v1 : cercles seulement
		};

		struct PrimitiveRecord
		{
			PlaceholderShape Shape;
			double SizeM[3];      // largeur (est), profondeur (nord), hauteur
			double OffsetM[3];    // est, nord, haut, depuis le point de pose de l'objet
			double YawDeg;        // rotation autour de la verticale, depuis l'est vers le nord
			bool bLying;          // couché : l'axe Z de la forme est posé à l'horizontale, vers YawDeg
		};

		struct ObjectRecord
		{
			const char* Key;
			const char* Site;
			PositionForm Form;
			double LatDeg;
			double LonDeg;
			double HeightM;
			const char* From;     // Offset : objet de référence
			double EastM;
			double NorthM;
			double UncertaintyM;
			bool bEstimated;
			double FootprintRadiusM;
			bool bScannable;
			const char* Model;    // clé du manifeste art/heritage/ ou nullptr
			const char* Sources;  // identifiants séparés par des virgules
			int FirstPrimitive;
			int NumPrimitives;
		};
	}

	// ------------------------------------------------------------------------
	// Catalogue résolu.
	// ------------------------------------------------------------------------

	struct Primitive
	{
		PlaceholderShape Shape = PlaceholderShape::Box;
		double SizeM[3] = { 1.0, 1.0, 1.0 };
		double OffsetM[3] = { 0.0, 0.0, 0.0 };
		double YawDeg = 0.0;
		bool bLying = false;
	};

	struct ObjectInfo
	{
		HeritageObject Base;              // contrat 7 : id, site, clé, position, « position estimée »
		double LatDeg = 0.0;
		double LonDeg = 0.0;
		double HeightM = 0.0;             // au-dessus de la sphère de référence (le sol réel se trouve par tracé)
		double UncertaintyM = 0.0;
		double FootprintRadiusM = 0.0;    // emprise au sol (aucun cratère ni bloc procédural dedans)
		bool bScannable = true;
		std::string NameKey;              // table de chaînes
		std::string CodexKey;
		std::string ModelKey;             // vide : formes de remplacement seulement
		std::vector<std::string> Sources;
		std::vector<Primitive> Placeholder;
	};

	struct SiteInfo
	{
		HeritageSite Base;                // contrat 7 : id, clé, centre, rayon calme
		std::string NameKey;
		std::string CodexKey;
		HeritageObjectId CenterObject = 0;
		double CenterLatDeg = 0.0;
		double CenterLonDeg = 0.0;
		double ScanRangeM = 0.0;          // distance de scan maximale (contrôlée par l'hôte)
		AreaCm2 TreatedAreaCm2 = 0;       // surface comptée comme traitée (GDD §2.3)
		std::vector<HeritageObjectId> Objects;
		std::vector<ZoneId> Zones;
	};

	struct SourceInfo
	{
		std::string Id;
		std::string Citation;
		std::string Url;
	};

	/** Catalogue patrimonial. Implémente IHeritageQuery (contrat 7), lu par E0-1
	 *  (zones interdites), E0-6 (position du site, rayon calme), E0-10 et la colle. */
	class HeritageCatalog final : public Pan::Contracts::IHeritageQuery
	{
	public:
		/** Charge les données compilées. En cas d'erreur, le catalogue est vide,
		 *  IsValid() est faux et Error() dit pourquoi. */
		static HeritageCatalog LoadBuiltIn();

		/** Charge des enregistrements quelconques (tests). */
		static HeritageCatalog LoadRecords(
			const Data::SourceRecord* Sources, size_t NumSources,
			const Data::SiteRecord* Sites, size_t NumSites,
			const Data::ZoneRecord* Zones, size_t NumZones,
			const Data::ObjectRecord* Objects, size_t NumObjects,
			const Data::PrimitiveRecord* Primitives, size_t NumPrimitives);

		bool IsValid() const { return Error.empty(); }
		const std::string& GetError() const { return Error; }

		// IHeritageQuery
		void GetSites(std::vector<HeritageSite>& Out) const override;
		void GetObjects(std::vector<HeritageObject>& Out) const override;
		void GetForbiddenZones(std::vector<ForbiddenZone>& Out) const override;
		SiteId QuietSiteAt(const Vec3d& Where) const override;

		const std::vector<SiteInfo>& Sites() const { return SiteList; }
		const std::vector<ObjectInfo>& Objects() const { return ObjectList; }
		const std::vector<ForbiddenZone>& Zones() const { return ZoneList; }
		const std::vector<SourceInfo>& Sources() const { return SourceList; }

		const SiteInfo* FindSite(SiteId Site) const;
		const ObjectInfo* FindObject(HeritageObjectId Object) const;
		const ObjectInfo* FindObject(const char* Key) const;
		const SourceInfo* FindSource(const std::string& Id) const;

		/** Vrai si Where est dans une zone interdite au nettoyage (hauteur ignorée). */
		bool IsForbidden(const Vec3d& Where) const;
		/** Zone interdite qui contient Where, 0 sinon. */
		ZoneId ForbiddenZoneAt(const Vec3d& Where) const;

		/** Empreinte du catalogue résolu (bits des positions comprises), pour
		 *  vérifier que chaque PC calcule les mêmes positions. */
		uint64_t ContentHash() const;

	private:
		std::string Error;
		std::vector<SiteInfo> SiteList;
		std::vector<ObjectInfo> ObjectList;
		std::vector<ForbiddenZone> ZoneList;
		std::vector<SourceInfo> SourceList;
	};
}
