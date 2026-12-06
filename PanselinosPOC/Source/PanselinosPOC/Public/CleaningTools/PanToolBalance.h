// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Ce que le lot lit dans Data/Balance/ere0.json (écrit par E0-5 seul).
//
// C++17 pur. Le lot ne lit que ce dont il a besoin : les 4 outils, la densité
// de poussière et le prix de la poussière brute. La Matrice est lue par E0-4.
// Aucune valeur d'équilibrage n'est en dur dans le code de jeu :
// FromGddReference() ne sert qu'aux tests et au simulateur (E0-5).
#pragma once

#include "Contracts/PanContracts.h"

#include <string>

namespace Pan::CleaningTools
{
	using namespace Pan::Contracts;

	/** Indice 0..3 d'un outil de l'ère 0 dans les tableaux du lot ; -1 si inconnu. */
	constexpr int ToolIndex(ToolId Tool)
	{
		const int I = static_cast<int>(Tool) - 1;
		return (I >= 0 && I < kNumEra0Tools) ? I : -1;
	}

	/** Données d'équilibrage lues par E0-3. */
	struct ToolBalance
	{
		ToolSpec BaseSpecs[kNumEra0Tools];     // dans l'ordre de kEra0Tools
		bool UnlockedAtStart[kNumEra0Tools] = { false, false, false, false };
		int64_t DustDensityGPerM2 = 0;         // poussière par m² nettoyé (E0-1 l'applique)
		Amount RawDustPricePerKg = 0;          // Crédits Albédo par kg de poussière brute
		/** Quarts de la couche de poussière retirés par passage (1 à 4, champ
		 *  facultatif « layer_quarters_per_pass », 4 s'il manque). Décision du
		 *  6 décembre 2026 : la brosse à dents demande plusieurs passages, qui
		 *  comptent en jeu ; à donner aussi à E0-1 (CleanlinessConfig). */
		int QuartersPerPass[kNumEra0Tools] = { 4, 4, 4, 4 };

		/** Allers ou retours de la tête sur un même rang pour finir la couche. */
		uint32_t PassesPerRow(ToolId Tool) const
		{
			const int I = ToolIndex(Tool);
			const int Q = I < 0 ? 4 : (QuartersPerPass[I] < 1 ? 1 : (QuartersPerPass[I] > 4 ? 4 : QuartersPerPass[I]));
			return static_cast<uint32_t>((4 + Q - 1) / Q);
		}

		const ToolSpec& Base(ToolId Tool) const { return BaseSpecs[ToolIndex(Tool) < 0 ? 0 : ToolIndex(Tool)]; }
		bool IsKnown(ToolId Tool) const { return ToolIndex(Tool) >= 0 && BaseSpecs[ToolIndex(Tool)].Tool == Tool; }
		bool StartsUnlocked(ToolId Tool) const { return ToolIndex(Tool) >= 0 && UnlockedAtStart[ToolIndex(Tool)]; }
	};

	/** Valeurs du GDD §3.4.1 (largeur, vitesse) et de l'exemple factice des
	 *  contrats (réserves, densité, prix). Pour les tests et le simulateur
	 *  seulement : en jeu, LoadToolBalanceJson. */
	ToolBalance FromGddReference();

	/** Lit le texte de Data/Balance/ere0.json. Vérifie : contracts_version,
	 *  les 4 outils (clés de ToolKey, entiers > 0), la densité de poussière et le
	 *  produit de ProductId::RawDust (id 1). Ignore la Matrice et les autres
	 *  champs (lus par E0-4). Renvoie false avec une erreur en français. */
	bool LoadToolBalanceJson(const std::string& JsonText, ToolBalance& Out, std::string& OutError);
}
