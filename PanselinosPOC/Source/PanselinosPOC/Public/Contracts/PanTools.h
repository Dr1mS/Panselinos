// Pansélinos - Contrats de l'ère 0 (lot E0-0)
// Contrat 4 : spécification des outils et modificateurs de la Matrice.
//
// Le schéma est ici ; les valeurs viennent de Data/Balance/ (écrit par E0-5 seul,
// voir docs/contrats/schemas/balance_ere0.schema.json) ; les multiplicateurs
// viennent des achats de la Matrice (E0-4). Aucune valeur d'équilibrage en dur
// dans le code de jeu : kGddEra0Tools ne sert qu'aux tests et au simulateur,
// pour vérifier qu'on retrouve les débits du GDD.
#pragma once

#include "Contracts/PanContractsCore.h"

namespace Pan::Contracts
{
	/** Outils de l'ère 0 (GDD §3.4.1). Valeurs stables : elles partent dans les
	 *  sauvegardes et sur le réseau. */
	enum class ToolId : uint16_t
	{
		None = 0,
		Toothbrush = 1,      // brosse à dents (fournie au départ)
		HandBroom = 2,       // balayette
		PushBroom = 3,       // balai-brosse industriel
		BackpackVacuum = 4,  // aspirateur dorsal
	};

	constexpr int kNumEra0Tools = 4;
	inline constexpr ToolId kEra0Tools[kNumEra0Tools] = { ToolId::Toothbrush, ToolId::HandBroom, ToolId::PushBroom, ToolId::BackpackVacuum };

	/** Clé de l'outil dans Data/ et dans la table de chaînes. nullptr si inconnu. */
	constexpr const char* ToolKey(ToolId Tool)
	{
		switch (Tool)
		{
		case ToolId::Toothbrush: return "brosse_a_dents";
		case ToolId::HandBroom: return "balayette";
		case ToolId::PushBroom: return "balai_brosse";
		case ToolId::BackpackVacuum: return "aspirateur_dorsal";
		default: return nullptr;
		}
	}

	/** Caractéristiques effectives d'un outil. Débit = largeur × vitesse de tête. */
	struct ToolSpec
	{
		ToolId Tool = ToolId::None;
		LengthMm WidthMm = 0;
		SpeedMmPerS HeadSpeedMmPerS = 0;  // plafond de vitesse de la tête d'outil
		MassG ReserveCapacityG = 0;       // capacité de la réserve de poussière

		/** Débit nominal en mm²/s (0,002 m²/s = 2 000 mm²/s). */
		constexpr int64_t ThroughputMm2PerS() const { return int64_t(WidthMm) * int64_t(HeadSpeedMmPerS); }
	};

	/** Caractéristique d'outil que la Matrice peut multiplier. */
	enum class ToolStat : uint8_t
	{
		Width = 0,
		HeadSpeed = 1,
		ReserveCapacity = 2,
		/** Allure du joueur quand l'outil ne nettoie pas (aller au dépôt, revenir au front) :
		 *  des bonds plus longs, outil rangé. Ne touche pas au débit de nettoyage.
		 *  Proposition E0-17 (15 déc.), donnée « transit_speed ». */
		TransitSpeed = 3,
	};

	/** Multiplicateurs cumulés d'un outil, issus des achats de la Matrice (E0-4). */
	struct ToolModifiers
	{
		Permil Width = kPermilOne;
		Permil HeadSpeed = kPermilOne;
		Permil ReserveCapacity = kPermilOne;
		Permil TransitSpeed = kPermilOne;

		constexpr Permil Get(ToolStat Stat) const
		{
			return Stat == ToolStat::Width ? Width : Stat == ToolStat::HeadSpeed ? HeadSpeed
				: Stat == ToolStat::ReserveCapacity ? ReserveCapacity : TransitSpeed;
		}
		/** Multiplie la caractéristique (achats successifs : produit des facteurs). */
		constexpr void Compose(ToolStat Stat, Permil Factor)
		{
			if (Stat == ToolStat::Width) Width = ComposePermil(Width, Factor);
			else if (Stat == ToolStat::HeadSpeed) HeadSpeed = ComposePermil(HeadSpeed, Factor);
			else if (Stat == ToolStat::ReserveCapacity) ReserveCapacity = ComposePermil(ReserveCapacity, Factor);
			else TransitSpeed = ComposePermil(TransitSpeed, Factor);
		}
	};

	/** Spécification de base (Data/Balance/) × multiplicateurs (Matrice). Entiers seulement :
	 *  même résultat partout. */
	constexpr ToolSpec ApplyModifiers(const ToolSpec& Base, const ToolModifiers& Mods)
	{
		ToolSpec Out = Base;
		Out.WidthMm = static_cast<LengthMm>(MulPermil(Base.WidthMm, Mods.Width));
		Out.HeadSpeedMmPerS = static_cast<SpeedMmPerS>(MulPermil(Base.HeadSpeedMmPerS, Mods.HeadSpeed));
		Out.ReserveCapacityG = MulPermil(Base.ReserveCapacityG, Mods.ReserveCapacity);
		return Out;
	}

	/** Référence du GDD §3.4.1 (largeur × vitesse), pour les tests seulement. */
	struct GddToolReference
	{
		ToolId Tool;
		LengthMm WidthMm;
		SpeedMmPerS HeadSpeedMmPerS;
		int64_t ThroughputMm2PerS; // débit du tableau du GDD
	};

	inline constexpr GddToolReference kGddEra0Tools[kNumEra0Tools] = {
		{ ToolId::Toothbrush, 20, 100, 2000 },          // 2 cm × 10 cm/s = 0,002 m²/s
		{ ToolId::HandBroom, 250, 200, 50000 },         // 25 cm × 20 cm/s = 0,05 m²/s
		{ ToolId::PushBroom, 600, 500, 300000 },        // 60 cm × 0,5 m/s = 0,3 m²/s
		{ ToolId::BackpackVacuum, 1000, 800, 800000 },  // 1 m × 0,8 m/s = 0,8 m²/s
	};

	/** Machines débloquées par la Matrice. La débloquer (l'acheter) termine la
	 *  slice de l'ère 0 pour l'autolaveuse seulement. Les fusées (ajout v1.1,
	 *  lot E0-16, Proposition) remplacent la fusée du pas de tir par une plus
	 *  grosse ; la première, le Colis, n'a pas de nœud (disponible au départ). */
	enum class MachineId : uint16_t
	{
		None = 0,
		RideOnScrubber = 1, // autolaveuse à conducteur (GDD §3.4.1, ère 1)
		RocketShuttle = 2,  // fusée Navette-cargo (hub de l'ère 0, Proposition)
		RocketCargo = 3,    // fusée Cargo
		RocketHeavy = 4,    // fusée Gros-porteur
	};

	/** Clé d'une machine dans Data/Balance/ (effet « unlock_machine »). */
	constexpr const char* MachineKey(MachineId Machine)
	{
		switch (Machine)
		{
		case MachineId::RideOnScrubber: return "autolaveuse";
		case MachineId::RocketShuttle: return "fusee_navette_cargo";
		case MachineId::RocketCargo: return "fusee_cargo";
		case MachineId::RocketHeavy: return "fusee_gros_porteur";
		default: return nullptr;
		}
	}

	constexpr MachineId kAllMachines[] = { MachineId::RideOnScrubber, MachineId::RocketShuttle, MachineId::RocketCargo, MachineId::RocketHeavy };
}
