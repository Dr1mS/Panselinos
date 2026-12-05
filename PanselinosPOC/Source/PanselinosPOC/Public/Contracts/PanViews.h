// Pansélinos - Contrats de l'ère 0 (lot E0-0)
// Vues pour l'interface (Proposition, complète les sept contrats du découpage).
//
// L'interface (E0-7) ne lit que des vues et n'envoie que des commandes ; elle
// n'appelle jamais l'économie ou la propreté en direct. Les textes sont des
// clés de la table de chaînes, jamais des phrases (prêt pour l'anglais).
// Les vues du portefeuille et de la Matrice sont dans PanEconomy.h, celle des
// cellules dans PanCleaning.h.
#pragma once

#include "Contracts/PanContractsCore.h"
#include "Contracts/PanTools.h"

#include <string>

namespace Pan::Contracts
{
	/** Objectif courant (E0-6). */
	struct ObjectiveView
	{
		ObjectiveId Objective = 0;
		std::string TitleKey;
		int64_t Progress = 0;   // dans l'unité de l'objectif (cm², g, Crédits...)
		int64_t Target = 0;
		bool bHasMarker = false;
		Vec3d Marker;           // où aller, s'il y a lieu
	};

	/** Ligne de P.É.N.É.L.O.P.E. en cours (E0-6) : sous-titre (E0-7) et voix (E0-9). */
	struct PenelopeLineView
	{
		LineId Line = 0;
		std::string TextKey;
		GameTimeMs StartMs = 0;
		uint32_t DurationMs = 0;
		bool bHumorous = false;  // jamais vrai dans le rayon calme d'un site (GDD §6)
	};

	/** Outil et réserve du joueur local (E0-3). */
	struct PlayerToolView
	{
		ToolId Equipped = ToolId::None;
		MassG ReserveG = 0;
		MassG ReserveCapacityG = 0;
		AreaCm2 PlayerCleanedCm2 = 0;
	};

	/** Fournisseur des vues du récit (E0-6). */
	class INarrativeView
	{
	public:
		virtual ~INarrativeView() = default;
		virtual bool GetCurrentObjective(ObjectiveView& Out) const = 0;
		virtual bool GetActiveLine(PenelopeLineView& Out) const = 0;
	};
}
