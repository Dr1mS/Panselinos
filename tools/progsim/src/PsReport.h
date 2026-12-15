// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
// Rapport Markdown (docs/equilibrage/ere0.md) et courbe CSV de la partie de référence.
#pragma once

#include "PsSim.h"

#include <string>

namespace Pan::ProgSim
{
	/** Rapport complet. Ne contient rien qui dépende de la machine ni de l'heure :
	 *  le régénérer sans changer les données donne le même fichier. */
	std::string MakeReport(const Balance& Bal, const SimConfig& Cfg, const Study& St, const std::string& BalancePath, const std::string& ConfigPath, const std::string& LaunchPath);

	/** Courbe minute par minute de la partie de référence (4 appliqués, graine 1). */
	std::string MakeReferenceCsv(const Study& St);

	/** Déroulé d'une partie, pour la console. */
	std::string DescribeRun(const Balance& Bal, const RunResult& R);
}
