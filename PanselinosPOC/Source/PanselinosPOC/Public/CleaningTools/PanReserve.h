// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Réserve de poussière d'un joueur (GDD §3.2 : « la poussière remplit ma réserve »).
//
// Proposition : une seule réserve par joueur, dont la capacité est celle de
// l'outil en main (effective, après la Matrice). Changer pour un outil plus
// petit garde le contenu : la réserve peut alors être pleine d'emblée.
// L'hôte tient la réserve qui fait foi (ToolHost) ; la machine du joueur en
// garde un miroir (PlayerTools) mis à jour par les résultats de l'hôte.
// Entiers seulement.
#pragma once

#include "Contracts/PanContracts.h"

namespace Pan::CleaningTools
{
	using namespace Pan::Contracts;

	class Reserve
	{
	public:
		MassG AmountG() const { return Amount; }
		MassG CapacityG() const { return Capacity; }
		MassG FreeG() const { return Amount < Capacity ? Capacity - Amount : 0; }
		bool IsFull() const { return Capacity > 0 && Amount >= Capacity; }

		/** Change la capacité (outil équipé, achat de la Matrice). Réarme
		 *  l'événement « pleine » si de la place se libère. */
		void SetCapacity(MassG InCapacity)
		{
			Capacity = InCapacity > 0 ? InCapacity : 0;
			Rearm();
		}

		/** Ajoute de la poussière, plafonnée à la place libre. Renvoie la masse
		 *  acceptée. */
		MassG Add(MassG G)
		{
			if (G <= 0) return 0;
			const MassG Accepted = G < FreeG() ? G : FreeG();
			Amount += Accepted;
			return Accepted;
		}

		/** Vide la réserve (dépôt). Renvoie ce qu'elle contenait. */
		MassG TakeAll()
		{
			const MassG Out = Amount;
			Amount = 0;
			Rearm();
			return Out;
		}

		/** Recale le miroir local sur la valeur de l'hôte. */
		void SetAmount(MassG G)
		{
			Amount = G > 0 ? G : 0;
			Rearm();
		}

		/** Front montant « la réserve vient d'être pleine » : vrai une seule fois
		 *  par remplissage, jusqu'à ce que de la place se libère. */
		bool ConsumeBecameFull()
		{
			if (!IsFull() || bFullSignaled) return false;
			bFullSignaled = true;
			return true;
		}

		uint64_t Hash(uint64_t H) const
		{
			H = HashU64(H, uint64_t(Amount));
			H = HashU64(H, uint64_t(Capacity));
			return HashU64(H, bFullSignaled ? 1u : 0u);
		}

	private:
		void Rearm()
		{
			if (!IsFull()) bFullSignaled = false;
		}

		MassG Amount = 0;
		MassG Capacity = 0;
		bool bFullSignaled = false;
	};
}
