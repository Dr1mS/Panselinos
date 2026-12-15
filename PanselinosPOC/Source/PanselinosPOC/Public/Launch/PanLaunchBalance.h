// Pansélinos - Fusée et silo du hub de l'ère 0 (lot E0-16)
// Réglages du pas de tir et des fusées, lus dans Data/Launch/ere0.json.
//
// Plan du hub (https://claude.ai/artifact/Wq9ynB3QRbu3MuLasFQqTB), décidé par
// Adrien le 15 décembre 2026 : on vend en remplissant une fusée qui part vers
// la Terre quand elle est pleine (capacité améliorable), et l'équipe est payée
// quand la Terre reçoit la livraison. GDD §3.6 : les expéditions sont
// limitées par les lanceurs.
//
// Tous les chiffres sont des Propositions (plan du hub, section « La fusée
// vers la Terre ») ; E0-17 les recale au simulateur une fois la PR 22
// (ère 0 en 1 h) fusionnée. tools/launch/dimensionner.py les recalcule depuis
// Data/Balance/ere0.json avec la règle du plan : une fusée se remplit en
// environ 2 minutes de travail d'un joueur seul avec l'outil du moment.
//
// C++17 pur, sans exception, entiers seulement.
#pragma once

#include "Contracts/PanContracts.h"

#include <string>
#include <vector>

namespace Pan::Launch
{
	using namespace Pan::Contracts;

	/** Une fusée. Id = KeyToId(Key). La première (le Colis) n'a pas de
	 *  machine : elle est disponible au départ. Les suivantes sont débloquées
	 *  par un nœud de la Matrice (effet « unlock_machine »). */
	struct RocketDef
	{
		std::string Key;
		uint32_t Id = 0;
		MachineId Machine = MachineId::None;
		MassG PayloadG = 0;
	};

	struct LaunchBalance
	{
		ProductId Product = ProductId::RawDust;
		GameTimeMs PrepareMs = 9000;     // le pas de tir dresse la fusée suivante
		GameTimeMs FillMinMs = 3000;     // durée minimale d'un remplissage complet (la jauge monte à vue)
		GameTimeMs CountdownMs = 3000;   // pleine : compte à rebours avant le décollage
		GameTimeMs FlightMs = 90000;     // vol vers la Terre (le vrai trajet dure environ 3 jours)
		int32_t BacklogRockets = 2;      // silo engorgé à partir de N fusées pleines en attente (0 : jamais)
		std::vector<RocketDef> Rockets;  // de la plus petite à la plus grosse

		const RocketDef* Find(uint32_t RocketId) const;
		/** Cycle le plus court du pas de tir : préparation + remplissage + compte à rebours. */
		GameTimeMs MinCycleMs() const { return PrepareMs + FillMinMs + CountdownMs; }
		/** Débit maximal d'un pas de tir avec cette fusée, en g par heure. */
		int64_t MaxThroughputGPerHour(const RocketDef& Rocket) const;
		uint64_t Hash() const;
	};

	/** Règles : au moins une fusée ; la première sans machine, les autres avec
	 *  une machine de fusée distincte ; charges strictement croissantes ; durées
	 *  positives (remplissage et compte à rebours peuvent être nuls) ; clés
	 *  distinctes. Renvoie une chaîne vide si tout va bien. */
	std::string ValidateLaunchBalance(const LaunchBalance& Balance);

	/** Lit le texte de Data/Launch/ere0.json. Faux et OutError décrit la
	 *  première erreur (champ inconnu, valeur hors bornes, règle violée). */
	bool ParseLaunchBalance(const std::string& Text, LaunchBalance& Out, std::string& OutError);

	/** Vrai pour les machines qui sont des fusées. */
	constexpr bool IsRocketMachine(MachineId Machine)
	{
		return Machine == MachineId::RocketShuttle || Machine == MachineId::RocketCargo || Machine == MachineId::RocketHeavy;
	}
}
