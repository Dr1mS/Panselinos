// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Schéma de commandes de l'ère 0, sous forme de données testables.
//
// Document de gameplay v0.2 (Proposition) : un seul schéma de commandes pour
// tous les outils et véhicules (action principale, action secondaire,
// interagir, visière), plus le déplacement et le saut ; l'ère 0 tient en
// 8 touches ; une amélioration de la Matrice n'ajoute aucune touche.
//
// Compte (Proposition du lot E0-3) : en clavier-souris, Z Q S D, Espace,
// clic gauche, E et Tab font 8 touches ; le mouvement de la souris n'est pas une
// touche. Le compte du document de gameplay (4 commandes + déplacement + saut)
// donne 9 touches avec l'action secondaire : elle n'est donc liée qu'à partir de
// l'ère 1 (FirstEra = 1). Le cœur sait déjà faire le mode précision
// (ToolHeadInput::bPrecision) : le lier plus tôt ne demande qu'une ligne de
// DefaultInput.ini. Question remontée au coordinateur.
//
// La demande d'intégration pour DefaultInput.ini est dans
// tools/cleaningtools/INTEGRATION.md.
#pragma once

#include <cstdint>

namespace Pan::CleaningTools
{
	enum class InputAction : uint8_t
	{
		Move = 0,       // déplacement (axe 2D)
		Look = 1,       // regard (axe 2D)
		Jump = 2,       // bond lunaire
		Primary = 3,    // verbe de l'objet en main : brosser, balayer, aspirer
		Secondary = 4,  // mode précision (rangs courts)
		Interact = 5,   // vider la réserve au dépôt, monter, ouvrir
		Visor = 6,      // carte, Matrice (choix de l'outil), objectif courant
	};

	struct InputBinding
	{
		InputAction Action;
		const char* Name;           // nom de l'action d'entrée Unreal proposée (IA_...)
		int FirstEra;               // ère à partir de laquelle l'action est liée
		uint8_t KeyboardMouseKeys;  // touches physiques en clavier-souris (mouvement de souris exclu)
		const char* KeyboardMouse;  // touches proposées (AZERTY ; QWERTY : W A S D)
		const char* Gamepad;        // commandes proposées à la manette
	};

	inline constexpr InputBinding kInputScheme[] = {
		{ InputAction::Move, "IA_Pan_Deplacer", 0, 4, "Z Q S D", "stick gauche" },
		{ InputAction::Look, "IA_Pan_Regarder", 0, 0, "souris", "stick droit" },
		{ InputAction::Jump, "IA_Pan_Sauter", 0, 1, "Espace", "A" },
		{ InputAction::Primary, "IA_Pan_ActionPrincipale", 0, 1, "clic gauche", "gâchette droite" },
		{ InputAction::Secondary, "IA_Pan_ActionSecondaire", 1, 1, "clic droit", "gâchette gauche" },
		{ InputAction::Interact, "IA_Pan_Interagir", 0, 1, "E", "X" },
		{ InputAction::Visor, "IA_Pan_Visiere", 0, 1, "Tab", "Y" },
	};

	constexpr int kNumInputActions = int(sizeof(kInputScheme) / sizeof(kInputScheme[0]));

	/** Nombre de touches physiques en clavier-souris liées à l'ère Era. Il ne
	 *  dépend pas de l'outil : aucun outil n'a de touche à lui. */
	constexpr int KeyboardMouseKeyCount(int Era)
	{
		int N = 0;
		for (int I = 0; I < kNumInputActions; ++I)
		{
			if (kInputScheme[I].FirstEra <= Era) N += kInputScheme[I].KeyboardMouseKeys;
		}
		return N;
	}

	/** Seuil du document de gameplay : 8 touches au plus en ère 0. */
	constexpr int kMaxEra0Keys = 8;
	static_assert(KeyboardMouseKeyCount(0) <= kMaxEra0Keys, "L'ère 0 doit tenir en 8 touches (document de gameplay)");
}
