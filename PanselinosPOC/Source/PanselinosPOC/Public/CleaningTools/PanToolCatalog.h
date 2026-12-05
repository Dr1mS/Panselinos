// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Catalogue des outils : spécification de base (Data/Balance/) × multiplicateurs
// de la Matrice (E0-4), et outils débloqués. Le même code sert sur la machine
// du joueur (PlayerTools) et sur l'hôte (ToolHost). Entiers seulement.
#pragma once

#include "CleaningTools/PanToolBalance.h"

namespace Pan::CleaningTools
{
	class ToolCatalog
	{
	public:
		explicit ToolCatalog(const ToolBalance& InBalance);

		/** Relit déblocages et multiplicateurs dans l'économie (E0-4). Sur la
		 *  machine d'un joueur, Economy est la vue locale que fournit E0-4/E0-10.
		 *  nullptr : seules les valeurs de départ comptent. Renvoie vrai si un
		 *  outil vient d'être débloqué. */
		bool Sync(const IEconomyAuthority* Economy);

		/** Réglage direct (tests, simulateur, colle qui reçoit les vues). */
		void SetModifiers(ToolId Tool, const ToolModifiers& Mods);
		void SetUnlocked(ToolId Tool, bool bUnlocked);

		bool IsUnlocked(ToolId Tool) const;
		ToolModifiers Modifiers(ToolId Tool) const;
		/** Spécification effective : base × multiplicateurs (ApplyModifiers des contrats). */
		ToolSpec Effective(ToolId Tool) const;
		/** Outil débloqué au plus fort débit effectif (à égalité, le plus récent dans la liste). */
		ToolId BestUnlocked() const;
		const ToolBalance& Balance() const { return BalanceData; }

		uint64_t Hash(uint64_t H) const;

	private:
		ToolBalance BalanceData;
		ToolModifiers Mods[kNumEra0Tools];
		bool Unlocked[kNumEra0Tools] = { false, false, false, false };
	};
}
