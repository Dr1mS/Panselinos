// Pansélinos - Contrats de l'ère 0 (ajout du 15 décembre 2026, fil « Enrichir
// l'arbre d'améliorations de l'ère 0 »)
// Contrat 4 bis : améliorations du joueur achetées dans la Matrice.
//
// Décidé par Adrien le 15 décembre 2026 : beaucoup plus d'améliorations en
// ère 0 (bottes, saut, visière, combinaison). Écart au GDD §3.4.4 (la vitesse
// vient des transports), accepté avec des gains modestes :
// - les bottes accélèrent la marche et la course, jamais le nettoyage (en
//   nettoyant, l'allure reste plafonnée par la vitesse de tête de l'outil) ;
// - vitesse à pied ×1,45 au plus, saut à 4,4 m au plus (2,8 m au départ), pour
//   que le rover et le jetpack de l'ère 1 restent un vrai saut ;
// - la vitesse à pied ne vient que des bottes ;
// - améliorations partagées par toute l'équipe, comme le reste de la Matrice.
// Les fonctions (FeatureId) sont des déblocages sans chiffre : ce que le joueur
// voit ou porte en plus. Chacune a son lot de réalisation (voir docs/contrats/ere0.md).
#pragma once

#include "Contracts/PanContractsCore.h"

namespace Pan::Contracts
{
	/** Caractéristique du joueur que la Matrice peut multiplier. Valeurs stables. */
	enum class PlayerStat : uint8_t
	{
		MoveSpeed = 0,   // marche et course, outil rangé ou non (jamais l'allure de nettoyage)
		JumpHeight = 1,  // hauteur d'un bond (vitesse d'impulsion × racine du facteur)
		DepotReach = 2,  // portée de l'interaction avec le dépôt ou la trémie
	};

	constexpr int kNumPlayerStats = 3;

	/** Clé de la caractéristique dans Data/Balance/. nullptr si inconnue. */
	constexpr const char* PlayerStatKey(PlayerStat Stat)
	{
		switch (Stat)
		{
		case PlayerStat::MoveSpeed: return "move_speed";
		case PlayerStat::JumpHeight: return "jump_height";
		case PlayerStat::DepotReach: return "depot_reach";
		default: return nullptr;
		}
	}

	/** Plafonds décidés le 15 décembre 2026 (produit de tous les nœuds de la
	 *  Matrice) : ×1,45 à pied, 4,4 m de saut sur 2,8 m (×1,6 arrondi). */
	inline constexpr Permil kMaxPlayerMoveSpeed = 1450;
	inline constexpr Permil kMaxPlayerJumpHeight = 1600;
	inline constexpr Permil kMaxPlayerDepotReach = 4000;

	constexpr Permil MaxPlayerStat(PlayerStat Stat)
	{
		return Stat == PlayerStat::MoveSpeed ? kMaxPlayerMoveSpeed : Stat == PlayerStat::JumpHeight ? kMaxPlayerJumpHeight : kMaxPlayerDepotReach;
	}

	/** Multiplicateurs cumulés du joueur (toute l'équipe), issus des achats (E0-4). */
	struct PlayerModifiers
	{
		Permil MoveSpeed = kPermilOne;
		Permil JumpHeight = kPermilOne;
		Permil DepotReach = kPermilOne;

		constexpr Permil Get(PlayerStat Stat) const
		{
			return Stat == PlayerStat::MoveSpeed ? MoveSpeed : Stat == PlayerStat::JumpHeight ? JumpHeight : DepotReach;
		}
		/** Multiplie la caractéristique (achats successifs : produit), plafonnée. */
		constexpr void Compose(PlayerStat Stat, Permil Factor)
		{
			Permil& V = Stat == PlayerStat::MoveSpeed ? MoveSpeed : Stat == PlayerStat::JumpHeight ? JumpHeight : DepotReach;
			const Permil C = ComposePermil(V, Factor);
			V = C > MaxPlayerStat(Stat) ? MaxPlayerStat(Stat) : C;
		}
	};

	/** Fonction débloquée par la Matrice (aucun chiffre : on la voit ou on ne la
	 *  voit pas). Valeurs stables : elles partent dans les sauvegardes et sur le réseau. */
	enum class FeatureId : uint16_t
	{
		None = 0,
		StripGuide = 1,      // guide de bande : le bord de la passe précédente, tracé au sol (visière)
		MissedSpots = 2,     // détecteur d'oublis : taches sales à moins de 50 m (visière)
		TeamBeacons = 3,     // balises d'équipe : coéquipiers sur la boussole (visière)
		WreckDetector = 4,   // détecteur d'épaves : sites à scanner à moins de 2 km (visière)
		HeadLamp = 5,        // lampe frontale (combinaison)
		TeamColours = 6,     // couleurs d'équipe : chacun choisit la couleur de sa combinaison
		ShockAbsorbers = 7,  // amortisseurs : on retombe d'un bond sans perdre son élan
		Cartographer = 8,    // cartographe : propreté des zones à moins de 2 km sur la carte
	};

	constexpr int kNumFeatures = 8;
	inline constexpr FeatureId kAllFeatures[kNumFeatures] = {
		FeatureId::StripGuide, FeatureId::MissedSpots, FeatureId::TeamBeacons, FeatureId::WreckDetector,
		FeatureId::HeadLamp, FeatureId::TeamColours, FeatureId::ShockAbsorbers, FeatureId::Cartographer,
	};

	/** Clé de la fonction dans Data/Balance/ et la table de chaînes. nullptr si inconnue. */
	constexpr const char* FeatureKey(FeatureId Feature)
	{
		switch (Feature)
		{
		case FeatureId::StripGuide: return "guide_de_bande";
		case FeatureId::MissedSpots: return "detecteur_oublis";
		case FeatureId::TeamBeacons: return "balises_equipe";
		case FeatureId::WreckDetector: return "detecteur_epaves";
		case FeatureId::HeadLamp: return "lampe_frontale";
		case FeatureId::TeamColours: return "couleurs_equipe";
		case FeatureId::ShockAbsorbers: return "amortisseurs";
		case FeatureId::Cartographer: return "cartographe";
		default: return nullptr;
		}
	}

	/** Bit d'une fonction dans un masque de 32 bits (0 pour None). */
	constexpr uint32_t FeatureBit(FeatureId Feature)
	{
		return Feature == FeatureId::None ? 0u : (1u << (static_cast<uint32_t>(Feature) - 1u));
	}
}
