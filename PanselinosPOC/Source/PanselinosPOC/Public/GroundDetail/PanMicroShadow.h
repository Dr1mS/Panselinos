// Pansélinos - Détails du sol proche (chantier 3 : micro-relief qui porte ombre)
// Carte d'horizon d'une texture de hauteur périodique (texture grain du
// régolithe) : pour chaque pixel et 8 directions, le sinus de l'élévation de
// l'horizon local. Le matériau compare l'élévation du Soleil à cet horizon :
// les petits creux (empreintes, micro-cratères, graviers) portent une vraie
// ombre en lumière rasante, sans lancer de rayon au rendu.
//
// C++17 pur, aucune dépendance Unreal. Voir tools/grounddetail/README.md et
// INTEGRATION.md. Shader jumeau : Shaders/GroundDetail/MicroShadow.ush.
//
// Conventions (texture) : X = colonnes (U croissant), Y = lignes (V croissant).
// Direction d (0..7) : angle d × 45° compté de +X vers +Y. Sortie : deux images
// RGBA 8 bits, directions 0-3 dans la première (R, G, B, A), 4-7 dans la
// seconde ; valeur = round(255 × sin(élévation)), élévation >= 0.
//
// Garanties : même hauteur => mêmes octets sur toute machine x64 (flottant
// strict, maths de PanGround::DetMath).
#pragma once

#include <cstdint>
#include <vector>

namespace Pan::GroundDetail
{
	constexpr int kHorizonDirections = 8;

	struct HorizonBakeParams
	{
		/** Taille d'un pixel de la texture, en mètres (grain : 0,5 m / 1024 px). */
		double PixelM = 0.5 / 1024.0;
		/** Portée de la recherche d'horizon, en pixels. Au-delà, l'ombre d'une
		 *  bosse est ignorée (GDD : détail de 2 mm à 12 cm ; 96 px = 4,7 cm). */
		int MaxDistancePx = 96;
		/** Texture périodique (vrai pour les textures du régolithe). */
		bool bWrap = true;
	};

	struct HorizonMap
	{
		int Width = 0;
		int Height = 0;
		std::vector<uint8_t> Rgba0;   // directions 0..3, Width × Height × 4
		std::vector<uint8_t> Rgba1;   // directions 4..7
		uint64_t Hash = 0;
	};

	/** Calcule la carte d'horizon. Heights : Width × Height hauteurs (m), ligne
	 *  par ligne. Faux si les dimensions ou le pas sont invalides. */
	bool BakeHorizon(const float* Heights, int Width, int Height, const HorizonBakeParams& Params, HorizonMap& Out);

	/** sin(élévation de l'horizon) stocké pour un pixel et une direction (0..1). */
	double HorizonSinAt(const HorizonMap& Map, int X, int Y, int Direction);

	/** Référence CPU du shader MicroShadow.ush : part éclairée (0..1) du pixel
	 *  (X, Y) pour un Soleil d'azimut SunAzimuthRad (même convention que les
	 *  directions) et d'élévation SunElevationRad. PenumbraSin = demi-largeur
	 *  de la pénombre en sinus d'élévation (le disque solaire fait 0,27° de rayon :
	 *  0,0047 ; le shader peut l'élargir contre le crénelage). */
	double HorizonLitFraction(const HorizonMap& Map, int X, int Y, double SunAzimuthRad, double SunElevationRad,
		double PenumbraSin);

	/** Vérité de terrain (tests) : vrai si un rayon vers le Soleil, lancé du
	 *  pixel (X, Y), touche le relief à moins de MaxDistancePx. Pas de 1/4 px. */
	bool RayShadowed(const float* Heights, int Width, int Height, const HorizonBakeParams& Params, int X, int Y,
		double SunAzimuthRad, double SunElevationRad);
}
