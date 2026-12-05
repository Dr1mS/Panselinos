// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
// Chargement de PanselinosPOC/Data/Balance/ere0.json (schéma des contrats E0-0 :
// docs/contrats/schemas/balance_ere0.schema.json) vers les types des contrats.
#pragma once

#include "Contracts/PanContracts.h"

#include <string>
#include <vector>

namespace Pan::ProgSim
{
	namespace C = Pan::Contracts;

	struct ToolBalance
	{
		C::ToolSpec Base;            // largeur, vitesse de tête, réserve (avant Matrice)
		bool bUnlockedAtStart = false;
	};

	struct MatrixNodeBalance
	{
		std::string Key;
		C::MatrixNodeId Id = 0;
		C::CurrencyAmounts Cost;
		std::vector<std::string> Requires;
		std::vector<C::MatrixEffect> Effects;
	};

	struct Balance
	{
		int64_t DustDensityGPerM2 = 0;
		ToolBalance Tools[C::kNumEra0Tools];  // indice = ToolId - 1
		int64_t RawDustPriceCreditsPerKg = 0; // produit 1 (poussière brute), seul vendu en ère 0
		int64_t Cm2PerCertificationPoint = 0; // 0 : pas de certification
		int64_t DossiersPerScan = 0;
		std::vector<MatrixNodeBalance> Matrix;
		std::string SourceText;               // le fichier tel quel (pour le cœur de E0-4, qui le relit)

		const ToolBalance& Tool(C::ToolId Id) const { return Tools[static_cast<int>(Id) - 1]; }
		/** Indice du nœud de clé donnée, -1 si absent. */
		int FindNode(const std::string& Key) const;
		/** Indice du nœud qui débloque l'autolaveuse, -1 si absent. */
		int FinalNode() const;
	};

	/** Charge et contrôle le fichier (forme, clés d'outils, prérequis, collisions
	 *  de KeyToId). Le contrôle complet du schéma reste celui de
	 *  tools/contracts/check_balance.py. */
	bool LoadBalance(const std::string& Path, Balance& Out, std::string& Error);

	C::ToolId ToolFromKey(const std::string& Key);
}
