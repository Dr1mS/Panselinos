// Pansélinos - GroundPatch
// Cube-sphère équi-angulaire et identifiants de cellule.
//
// PROPOSITION (à aligner sur la cube-sphère du GDD v0.9 dès qu'elle est lue) :
// - 6 faces : 0 = +X, 1 = -X, 2 = +Y, 3 = -Y, 4 = +Z, 5 = -Z, dans le repère
//   lune-fixe (X vers lat 0 / lon 0, Z vers le pôle Nord).
// - Coordonnées de face (s, t) dans [-1, 1], projection équi-angulaire
//   (s = 4/pi * atan(a), a = coordonnée gnomonique) : les cellules d'un même
//   niveau ont des tailles proches partout (écart max ~1,4).
// - Niveau L : 2^L x 2^L cellules par face. Taille au centre d'une face :
//   ~2 729 km / 2^L (L = 9 : ~5,3 km ; L = 11 : ~1,3 km ; L = 14 : ~167 m).
// - Identifiant 64 bits : face (3 bits) | niveau (5 bits) | i (24 bits) | j (24 bits).
//
// Si le GDD définit une autre cube-sphère, seul ce fichier et PanCubeSphere.cpp
// changent : le patch n'utilise que ces fonctions.
#pragma once

#include <cstdint>

namespace PanGround
{
namespace CubeSphere
{
	constexpr int kMaxLevel = 24;

	struct FaceCoord
	{
		int Face = 0;
		double S = 0.0; // [-1, 1]
		double T = 0.0; // [-1, 1]
	};

	/** Direction (non nécessairement normée) vers coordonnées de face. */
	FaceCoord DirToFace(const double V[3]);
	/** Coordonnées de face vers direction unitaire. */
	void FaceToDir(int Face, double S, double T, double OutDir[3]);

	uint64_t MakeCellId(int Face, int Level, uint32_t I, uint32_t J);
	void DecodeCellId(uint64_t Id, int& OutFace, int& OutLevel, uint32_t& OutI, uint32_t& OutJ);

	/** Cellule du niveau Level qui contient la direction V. */
	uint64_t CellIdAt(const double V[3], int Level);

	/** Bornes (s, t) d'une cellule. */
	void CellBounds(uint64_t Id, double& OutS0, double& OutT0, double& OutS1, double& OutT1);
	/** Direction unitaire du centre de la cellule. */
	void CellCenterDir(uint64_t Id, double OutDir[3]);
	/** Aire approchée de la cellule sur une sphère de rayon RadiusM (m²), calcul déterministe. */
	double CellAreaM2(uint64_t Id, double RadiusM);
}
}
