// Pansélinos - Ciel lunaire (lot C)
// Catalogue d'étoiles compilé dans le module : aucun fichier à empaqueter, aucun import éditeur.
// Les données sont dans PanStarCatalog.inl, généré par art/sky/make_star_catalog.py.
#pragma once

#include <cstdint>

namespace PanSky
{
	struct FStarRecord
	{
		/** Direction unitaire, repère équatorial J2000 (droitier, X vers le point vernal, Z pôle nord céleste). */
		float X, Y, Z;
		/** Magnitude visuelle V. */
		float Vmag;
		/** Couleur linéaire (0..255, composante max = 255), depuis B-V. */
		uint8_t R, G, B;
	};

	/** Renvoie le tableau d'étoiles et son nombre d'éléments. */
	const FStarRecord* GetStarCatalog(int32_t& OutCount);

	/** Vrai tant que le catalogue est la liste provisoire de 21 étoiles (BSC5 pas encore converti). */
	bool IsStarCatalogPlaceholder();

	/** Source du catalogue (texte court pour le journal). */
	const char* GetStarCatalogSource();
}
