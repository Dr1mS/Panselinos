// Pansélinos - Détails du sol proche (chantier 1 : les pierres)
// Maillages procéduraux de cailloux et de blocs fracturés, et choix du maillage
// d'un bloc du patch (PanGround::Rock) depuis sa graine.
//
// Pourquoi procédural : le GDD (§2.5.3) prévoit des assets photogrammétriques
// de l'auteur ; en attendant, ces maillages remplacent la sphère aplatie du POC.
// Un asset de l'auteur pourra prendre la place d'une variante sans rien changer
// d'autre (même nombre de variantes, même pivot, même diamètre unité).
//
// Convention de sortie : diamètre horizontal 1 m (x, y dans [-0,5, 0,5]
// environ), pivot au point le plus bas (z = 0), z vers le haut, triangles dans
// le sens trigonométrique vus de l'extérieur. Maillage fermé (chaque arête
// partagée par exactement deux triangles). Coordonnées en mètres.
#pragma once

#include <cstdint>
#include <vector>

namespace Pan::GroundDetail
{
	enum class RockStyle : uint8_t
	{
		Pebble = 0,     // caillou : facettes émoussées, aplati
		Fractured = 1,  // bloc : facettes franches, fracture en V, arêtes vives
	};

	struct RockMesh
	{
		std::vector<float> Positions;   // x, y, z par sommet
		std::vector<float> Normals;     // x, y, z par sommet (unitaires)
		std::vector<uint32_t> Indices;  // 3 par triangle
		float HeightM = 0.f;            // hauteur totale (diamètre horizontal = 1 m)
		uint64_t Hash = 0;
	};

	/** Construit la variante Variant d'un style. Subdivisions de l'icosphère de
	 *  départ : 2 (320 triangles) pour les cailloux, 4 (5 120) pour les blocs
	 *  (Nanite). Déterministe : mêmes entrées => mêmes octets. */
	RockMesh BuildRockMesh(RockStyle Style, int Variant, int Subdivisions, uint64_t LibrarySeed = 1969);

	/** Choix de la variante d'un bloc du patch depuis PanGround::Rock::seed. */
	int RockVariantForSeed(uint64_t RockSeed, int VariantCount);

	/** Pose d'un bloc du patch depuis sa graine (rotation, enfouissement). Le
	 *  maillage se met à l'échelle 2 × radiusM horizontalement. */
	struct RockPlacement
	{
		float YawRad = 0.f;
		float TiltXRad = 0.f;
		float TiltYRad = 0.f;
		float Burial = 0.f;      // part de la hauteur sous le sol
		float ScaleZ = 1.f;      // aplatissement supplémentaire
	};
	RockPlacement RockPlacementForSeed(uint64_t RockSeed);

	/** Vérifie qu'un maillage est fermé et bien orienté (tests). */
	bool IsClosedManifold(const RockMesh& Mesh);
}
