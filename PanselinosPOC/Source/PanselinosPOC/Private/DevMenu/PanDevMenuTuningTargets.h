// Pansélinos - Menu de test (lot E0-13, Proposition) : lecture et écriture des cibles des réglages.
//
// NON COMPILÉ DANS LE CLOUD. Les cibles sont trouvées par leur nom (variable de console,
// UPROPERTY par réflexion, paramètre de MPC_Lune), pour que le menu compile sans les lots
// qui les déclarent : une cible absente rend la ligne « en attente », rien de plus.
#pragma once

#include "CoreMinimal.h"

namespace Pan::DevMenu { struct TuningDef; }
class UWorld;

struct FPanTuningTargets
{
	/** Valeur actuelle de la cible ; faux si elle n'existe pas (encore) dans ce monde. */
	static bool Read(UWorld* World, const Pan::DevMenu::TuningDef& Def, double& Out);
	/** Valeur du jeu avant le menu. Variables de console : la première lue de tout le processus
	 *  (elles survivent au changement de carte, et le menu a pu y écrire). */
	static bool ReadDefault(UWorld* World, const Pan::DevMenu::TuningDef& Def, double& Out);
	/** Écrit si la valeur diffère ; faux si la cible manque. */
	static bool Write(UWorld* World, const Pan::DevMenu::TuningDef& Def, double Value);
};
