// Pansélinos - Carte et globe (lot E0-19) : chiffres de la carte.
//
// Décisions d'Adrien (15 décembre 2026) : la carte montre les m² et le
// pourcentage de la Lune, « avec tous ses zéros » (10 000 m² font
// 0,000 000 026 %). Ce fichier fait ces calculs en entiers exacts, sans
// flottant : le même texte sur chaque PC, et jamais 100 % avant l'heure.
//
// Choix (Proposition) :
// - 12 décimales fixes, groupées par 3 : la largeur du nombre ne bouge pas de
//   toute la partie (compteur kilométrique) et le dernier chiffre (0,38 m²)
//   bouge pendant qu'on nettoie, dès la brosse à dents ;
// - arrondi vers le bas (troncature) : on n'affiche jamais une surface pas
//   encore faite ;
// - surface de la Lune = 4πR² avec R = 1 737 400 m (GDD §2.2 : 3,79 × 10¹³ m²) ;
// - espaces insécables (U+00A0) entre groupes et avant l'unité, comme la
//   visière (tools/ui/textes_fr.csv, clés _milliers et fmt.m2).
#pragma once

#include "Contracts/PanContractsCore.h"

#include <string>

namespace Pan::Map
{
	using Pan::Contracts::AreaCm2;

	/** Surface de la Lune en cm² : 4π × 1 737 400² m², arrondie au cm². */
	constexpr AreaCm2 kMoonAreaCm2 = 379323280993804633LL;
	static_assert(kMoonAreaCm2 > 379000000000000000LL && kMoonAreaCm2 < 380000000000000000LL, "3,79 × 10¹³ m²");

	/** Décimales du pourcentage de la Lune (Proposition : 12). */
	constexpr int kMoonPercentDecimals = 12;

	/** Espace insécable en UTF-8 (U+00A0). */
	constexpr const char* kNbsp = "\xC2\xA0";

	/** Chiffres du pourcentage : Out[0..2] = partie entière (000 à 100), puis
	 *  Decimals décimales. Troncature exacte de Area × 100 / kMoonAreaCm2.
	 *  Area est bornée à [0, kMoonAreaCm2]. Decimals dans [0, 18]. */
	void MoonPercentDigits(AreaCm2 Area, int Decimals, char* Out);

	/** « 0,000 000 026 363 % » : pourcentage de la Lune, toutes les décimales,
	 *  groupées par 3 avec des espaces insécables. */
	std::string FormatMoonPercent(AreaCm2 Area, int Decimals = kMoonPercentDecimals);

	/** « 12 345 m² » ; en dessous de 10 m², une décimale (« 3,4 m² ») pour que
	 *  le premier mètre carré se voie venir ; au-delà de 10 km², « 12 345 km² ».
	 *  Toujours tronqué. */
	std::string FormatArea(AreaCm2 Area);

	/** « 850 m », « 3,2 km », « 1 250 km » (distances et échelle). */
	std::string FormatDistance(double Meters);

	/** Entier avec séparateur de milliers insécable. */
	std::string GroupThousands(int64_t Value);
}
