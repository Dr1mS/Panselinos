// Pansélinos - QG évolutif (lot E0-18)
// « On ne bâtit que sur du propre » (plan du hub) : mesure de la part propre
// d'une empreinte au sol, sur l'hôte.
//
// L'hôte de zone tient la propreté (GDD §4.1) ; il a donc les tuiles du masque
// fin d'E0-1 autour du QG et des dépôts. La mesure ne sert qu'à une décision de
// l'hôte (poser un module, accepter une balise), dont le résultat est ensuite
// répliqué : elle n'a pas besoin d'être identique sur chaque PC.
#pragma once

#include "Contracts/PanContracts.h"

#include <vector>

namespace Pan::Hq
{
	using namespace Pan::Contracts;

	/** Part propre d'un disque au sol, en millièmes (0 = sale, 1000 = tout propre). */
	class IFootprintProbe
	{
	public:
		virtual ~IFootprintProbe() = default;
		virtual Permil CleanPermil(const Vec3d& Center, double RadiusM) const = 0;
	};

	/** Mesure sur le masque fin d'E0-1 (contrat IMaskTiles). Le disque est
	 *  échantillonné sur une grille régulière du plan tangent ; un point sans
	 *  tuile chargée compte comme sale, pour ne jamais bâtir sur du non mesuré. */
	class MaskFootprintProbe final : public IFootprintProbe
	{
	public:
		/** CleanTexel : valeur de texel à partir de laquelle un point est propre
		 *  (Proposition : 192, trois quarts de la couche enlevée). StepM : pas de
		 *  la grille (Proposition : 0,2 m, soit ~2 000 points pour 5 m de rayon). */
		explicit MaskFootprintProbe(const IMaskTiles& InTiles, uint8_t InCleanTexel = 192, double InStepM = 0.2);

		Permil CleanPermil(const Vec3d& Center, double RadiusM) const override;

	private:
		const IMaskTiles& Tiles;
		uint8_t CleanTexel;
		double StepM;
	};
}
