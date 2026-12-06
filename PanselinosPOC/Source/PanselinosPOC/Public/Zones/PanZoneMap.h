// Pansélinos - Coop à 8 joueurs sur 2 hôtes (Proposition, voir tools/zones/README.md)
// Carte des zones : quel hôte de zone possède quelle cellule de propreté.
//
// GDD §4.1 : chaque hôte de zone simule un ensemble de cellules de la
// cube-sphère ; la Vérité tient l'autorité de découpage. GDD §4.3 : autorité
// unique par bail numéroté.
//
// Choix du lot (Proposition) :
// - une zone est un ensemble de cellules de propreté (niveau 11, ~1,3 km) ;
//   chaque tuile du masque (niveau 17) est dans une seule de ces cellules,
//   donc a un seul propriétaire, celui qui en compte les m² ;
// - la règle est en entiers (face, indices de cellule) : tous les PC trouvent
//   le même propriétaire quel que soit leur mode flottant ;
// - pour la slice : une coupe sur une face (colonne ou ligne de cellules), le
//   reste à un hôte par défaut ; la Vérité peut réattribuer une cellule, ce
//   qui incrémente son bail.
//
// C++17 pur, aucune dépendance Unreal.
#pragma once

#include "Contracts/PanContracts.h"

#include <cstdint>
#include <map>
#include <vector>

namespace Pan::Zones
{
	using Pan::Contracts::CellId;
	using Pan::Contracts::MaskTileId;
	using Pan::Contracts::Vec3d;

	/** Hôte de zone. 0 = aucun. Choisi par la Vérité (1, 2, ...). */
	using HostId = uint32_t;
	constexpr HostId kNoHost = 0;

	/** Coupe d'une face de la cube-sphère en deux (indices de niveau 11). */
	struct FaceSplit
	{
		bool bEnabled = false;
		int Face = 0;
		bool bAlongI = true;       // vrai : on compare l'indice i ; faux : l'indice j
		uint32_t Threshold = 0;    // indice < Threshold : HostLow ; sinon HostHigh
		HostId HostLow = kNoHost;
		HostId HostHigh = kNoHost;
	};

	class ZoneMap
	{
	public:
		/** Propriétaire des cellules que rien d'autre ne nomme. */
		void SetDefaultHost(HostId Host) { DefaultHost = Host; ++Version; }
		void SetSplit(const FaceSplit& Split) { Rule = Split; ++Version; }
		/** Réattribue une cellule de propreté (bail suivant). */
		void Assign(CellId Cell, HostId Host);

		HostId OwnerOfCell(CellId Cell) const;
		uint32_t LeaseOf(CellId Cell) const;
		HostId OwnerOfTile(MaskTileId Tile) const;
		HostId OwnerAt(const Vec3d& Where) const;

		/** Change à chaque modification (caches des hôtes). */
		uint64_t GetVersion() const { return Version; }

		void Save(std::vector<uint8_t>& Out) const;
		bool Load(const std::vector<uint8_t>& Data);
		uint64_t Hash() const;

		/** Coupe passant par le point Where : sa cellule de niveau 11 est la
		 *  première du côté HostHigh. Pratique pour la slice et les tests. */
		static FaceSplit SplitThrough(const Vec3d& Where, bool bAlongI, HostId HostLow, HostId HostHigh);

	private:
		struct Lease
		{
			HostId Host = kNoHost;
			uint32_t Epoch = 0;
		};
		HostId DefaultHost = 1;
		FaceSplit Rule;
		std::map<CellId, Lease> Overrides;
		uint64_t Version = 1;
	};
}
