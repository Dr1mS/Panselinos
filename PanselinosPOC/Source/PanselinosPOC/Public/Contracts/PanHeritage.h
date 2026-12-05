// Pansélinos - Contrats de l'ère 0 (lot E0-0)
// Contrat 7 : sites patrimoniaux et zones interdites au nettoyage.
//
// GDD §2.3 : les sites historiques se préservent ; traces et objets sont non
// nettoyables, on balise, on scanne, on nettoie autour ; un site balisé compte
// comme surface traitée. GDD §6 : aucun gag dans un rayon de 50 m d'un site.
//
// Fourni par E0-8 (positions tirées des cartes NASA / LROC), lu par E0-1 (aucun
// cm² nettoyé dans une zone), E0-6 (pas d'humour près d'un site), E0-10.
#pragma once

#include "Contracts/PanContractsCore.h"

#include <string>
#include <vector>

namespace Pan::Contracts
{
	enum class ZoneShape : uint8_t
	{
		Circle = 1,
		Polygon = 2,
	};

	constexpr int kMaxZoneVertices = 32;

	/** Zone où les outils se coupent. Les sommets d'un polygone sont donnés dans
	 *  le plan tangent au centre (axes de LocalFrameAt(Center)), en mètres, dans
	 *  l'ordre du contour. Valable pour des zones de quelques km au plus. */
	struct ForbiddenZone
	{
		ZoneId Zone = 0;
		SiteId Site = 0;
		ZoneShape Shape = ZoneShape::Circle;
		Vec3d Center;          // point lune-fixe ; seule sa direction compte
		double RadiusM = 0.0;  // cercle : rayon ; polygone : rayon englobant, obligatoire (aucun point au-delà n'est dedans)
		uint8_t NumVertices = 0;
		LocalXY Vertices[kMaxZoneVertices];
	};

	/** Site patrimonial (ex. Base Tranquillité). */
	struct HeritageSite
	{
		SiteId Site = 0;
		std::string Key;           // clé dans Data/Heritage/ et la table de chaînes
		Vec3d Center;
		double QuietRadiusM = 50.0;  // GDD §6 : aucun gag dans ce rayon
	};

	/** Objet scannable d'un site (étage de descente, sismomètre, etc.). */
	struct HeritageObject
	{
		HeritageObjectId Object = 0;
		SiteId Site = 0;
		std::string Key;
		Vec3d Where;
		bool bEstimatedPosition = false;  // GDD §2.3 : « position estimée » quand la source manque
	};

	/** Lecture des données patrimoniales, tenue par E0-8. */
	class IHeritageQuery
	{
	public:
		virtual ~IHeritageQuery() = default;
		virtual void GetSites(std::vector<HeritageSite>& Out) const = 0;
		virtual void GetObjects(std::vector<HeritageObject>& Out) const = 0;
		virtual void GetForbiddenZones(std::vector<ForbiddenZone>& Out) const = 0;
		/** Site dont le rayon calme (QuietRadiusM) contient Where, 0 sinon. */
		virtual SiteId QuietSiteAt(const Vec3d& Where) const = 0;
	};

	// ------------------------------------------------------------------------
	// Géométrie partagée, implémentée dans Private/Contracts/PanContractsGeometry.cpp
	// en mode flottant strict : même résultat sur chaque PC, quel que soit le
	// mode /fp du fichier appelant. Ne pas réécrire ces calculs en ligne.
	// ------------------------------------------------------------------------

	/** Repère local : Up = direction du point, East = Z × Up normé (axe Y lune-fixe
	 *  aux pôles), North = Up × East. */
	void LocalFrameAt(const Vec3d& Where, Vec3d& OutEast, Vec3d& OutNorth, Vec3d& OutUp);

	/** Coordonnées de Point dans le plan tangent en Origin (projection orthogonale). */
	LocalXY ToLocalXY(const Vec3d& Origin, const Vec3d& Point);

	/** Distance en ligne droite (m). */
	double DistanceM(const Vec3d& A, const Vec3d& B);

	/** Vrai si Point (projeté sur le plan tangent au centre) est dans la zone.
	 *  Bord compris pour un cercle ; règle pair-impair pour un polygone. */
	bool ZoneContains(const ForbiddenZone& Zone, const Vec3d& Point);

	/** Point lune-fixe depuis latitude, longitude (degrés) et hauteur au-dessus
	 *  de la sphère de référence kMoonRadiusM (m), avec les maths du lot B. */
	Vec3d FromLatLonHeight(double LatDeg, double LonDeg, double HeightM);

	/** Inverse de FromLatLonHeight. */
	void ToLatLonHeight(const Vec3d& Where, double& OutLatDeg, double& OutLonDeg, double& OutHeightM);

	/** Cellule de la cube-sphère (PanGround::CubeSphere::CellIdAt) qui contient Where. */
	CellId CellIdAt(const Vec3d& Where, int Level = kCleanlinessCellLevel);
}
