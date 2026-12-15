// Pansélinos - Carte et globe (lot E0-19)
// Couverture de la carte : où l'équipe a nettoyé, gardé partout et pour toute
// la partie, à une résolution de carte (≈ 1 m).
//
// C++17 pur, aucune dépendance Unreal. Lit le masque fin du lot E0-1
// (Contracts::IMaskTiles, Cleanliness::CleanlinessAuthority) sans le modifier.
//
// Pourquoi une couverture à part (Proposition, le GDD ne la décrit pas) :
// le masque fin (4 cm) n'existe qu'autour des joueurs (160 m) et finit par se
// fondre dans sa cellule de ~1,5 km² (GDD §2.4) ; la cellule, elle, ne bouge
// pas de toute l'ère 0 (constat E0-0). Ni l'un ni l'autre ne peut dessiner les
// bandes nettoyées sur une carte de 3 km. La couverture garde donc, pour chaque
// tuile du masque touchée (cellule de niveau 17, ~21 m), une vignette de
// 32 × 32 pixels de 0,96 m : 1 Kio par tuile, ~100 tuiles en fin d'ère 0.
//
// Qui fait quoi :
// - l'hôte (qui charge les tuiles sous tous les passages) relit les tuiles qui
//   ont changé (UpdateFromMask), puis envoie les pixels changés aux joueurs
//   (TakeDelta, toutes les 1 à 2 s, message MapCoverage de la coop E0-10) ;
// - un joueur qui arrive reçoit tout (ExportAll) ;
// - chaque machine dessine sa carte avec sa propre couverture (PanMapView.h).
//
// Partage en coop (Proposition, voir tools/coop/CARTE.md) :
// - un pixel ne fait que monter (le sol ne se resalit pas en ère 0) : toute
//   fusion se fait au maximum, pixel par pixel. Recevoir deux fois la même
//   chose, dans n'importe quel ordre, ou d'un hôte et de la Vérité à la fois,
//   donne la même carte ;
// - un pixel vaut l'un de 16 niveaux (0 à 15, rangé ×17 dans 0..255) : la
//   carte est un résumé grossier, et un pixel ne change plus à chaque passage ;
// - ce qui part : les seuls pixels changés depuis le dernier envoi, en plages
//   (écart, longueur, niveau), jamais les texels du masque ;
// - plusieurs « sorties » (outlets) : chacune garde ses propres pixels à
//   envoyer. Un hôte de zone en a deux (ses joueurs, la Vérité), la Vérité une
//   par hôte ; ce qui arrive d'une sortie ne lui est pas renvoyé ;
// - deux couches par vignette : la carte de l'équipe (ce que l'hôte fait foi,
//   montante, partagée) et l'aperçu local d'un joueur (ce que montre son propre
//   masque en ce moment, MaskRead::Preview). L'aperçu n'est jamais partagé ni
//   gardé : il est remplacé à chaque relecture (une tuile réparée par l'hôte
//   efface ce que le joueur croyait propre) et oublié quand la tuile sort du
//   rayon. La carte affichée (TileThumb::Px) est le maximum des deux.
#pragma once

#include "Contracts/PanContracts.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace Pan::Cleanliness { class CleanlinessAuthority; }

namespace Pan::Map
{
	using Pan::Contracts::AreaCm2;
	using Pan::Contracts::CellId;
	using Pan::Contracts::IMaskTiles;
	using Pan::Contracts::MaskTileFrame;
	using Pan::Contracts::MaskTileId;
	using Pan::Contracts::Vec3d;

	/** Version du lot (format des deltas et des sauvegardes compris).
	 *  2 : niveaux de 0 à 15, pixels changés seulement, fusion au maximum. */
	constexpr uint32_t kMapVersion = 2;

	// ------------------------------------------------------------------------
	// Constantes (Proposition E0-19).
	// ------------------------------------------------------------------------

	constexpr int kThumbSide = 32;                         // pixels par côté de vignette
	constexpr int kThumbPixels = kThumbSide * kThumbSide;  // 1 024
	constexpr int kThumbOwnedBytes = kThumbPixels / 8;     // 128 : un bit par pixel
	/** Niveaux de propreté d'un pixel de carte (Proposition) : 0 = sale, 15 = propre.
	 *  Rangé dans Px comme Niveau × kLevelStep (0, 17, 34... 255). */
	constexpr int kCoverageLevels = 15;
	constexpr int kLevelStep = 255 / kCoverageLevels;      // 17
	/** Ce que donne une relecture du masque (Proposition) :
	 *  - Team : le masque fait foi (hôte, solo, hôte de zone) ; les pixels
	 *    montent, sont partagés (sorties, ExportAll) et comptent dans l'empreinte ;
	 *  - Preview : le masque d'un joueur, copie qui peut être en avance sur l'hôte
	 *    (passage rejoué sur une tuile que l'hôte n'avait pas encore, avant la
	 *    réparation par TileCheck) : affiché seulement, remplacé à chaque relecture,
	 *    oublié hors du rayon. Une couverture ne relit qu'en un seul mode. */
	enum class MaskRead : uint8_t
	{
		Team = 0,
		Preview = 1,
	};

	/** Sortie par défaut (créée avec la couverture) : les joueurs de cette machine. */
	constexpr size_t kPlayersOutlet = 0;
	/** « Aucune sortie » : Import qui relaie vers toutes les sorties. */
	constexpr size_t kNoOutlet = size_t(-1);
	/** Texels comptés sur la carte : au moins 3 sous-échantillons propres sur 8.
	 *  Une tuile chargée dans une cellule déjà un peu nettoyée est « matérialisée »
	 *  par E0-1 avec des sous-échantillons propres tirés au hasard (un sur 256 en
	 *  fin d'ère 0) : sans ce seuil, la carte peindrait toute la tuile en gris
	 *  clair. Un trait de brosse (2 cm sur des texels de 4 cm) couvre ~4
	 *  sous-échantillons et reste compté (Proposition). */
	constexpr uint8_t kMinTexelCoverage = 80;
	/** Et au moins l'équivalent de 4 texels propres (64 cm²) dans le pixel de
	 *  vignette : les rares texels tirés à 3 sous-échantillons ou plus par la
	 *  matérialisation (~2 par tuile) ne font pas de points sur la carte. Un
	 *  trait de brosse qui traverse le pixel en couvre ~12. */
	constexpr uint32_t kMinBlockSum = 4 * 255;

	/** Aire d'un pixel de vignette pour une tuile de 768 texels de 4 cm : 0,96 m × 0,96 m. */
	constexpr AreaCm2 kThumbPixelAreaCm2 = 9216;

	/** Vignette d'une tuile du masque. Pixel (x, y) : moyenne des texels
	 *  [x·B, x·B + B[ × [y·B, y·B + B[ (B = TexelsPerSide / 32), dans le même
	 *  repère que la tuile (MaskTileFrame), ramenée au plus proche des 16
	 *  niveaux mais jamais à 0 : un pixel traversé par le moindre passage reste
	 *  visible (seuils kMinTexelCoverage et kMinBlockSum ci-dessus). Un pixel ne
	 *  redescend jamais (maximum de tout ce qui a été lu ou reçu). */
	struct TileThumb
	{
		MaskTileId Tile = 0;
		MaskTileFrame Frame;                   // repère de la tuile (recalculé, jamais transmis)
		uint8_t Px[kThumbPixels] = {};         // affiché : 0 = sale, 255 = propre (équipe, ou maximum équipe/aperçu)
		uint8_t Owned[kThumbOwnedBytes] = {};  // bit à 1 : le centre du pixel est dans la cellule de la tuile
		uint32_t Stamp = 0;                    // ordre de la dernière modification (repli des plus anciennes)

		bool IsOwned(int X, int Y) const
		{
			const int I = Y * kThumbSide + X;
			return (Owned[I >> 3] >> (I & 7)) & 1u;
		}
		/** Aire propre des pixels « possédés » (cm², à ± 1 pixel près). Somme des
		 *  tuiles = surface nettoyée à quelques % près ; le chiffre exact affiché
		 *  vient toujours de la propreté (E0-1), jamais de la carte. */
		AreaCm2 OwnedCleanCm2() const;
	};

	struct CoverageConfig
	{
		/** Au-delà, les vignettes les plus anciennes se replient dans leur
		 *  cellule de propreté (la carte les montre alors en aplat de cellule).
		 *  16 384 vignettes ≈ 22 Mo, de quoi tenir l'ère 1 (Proposition). */
		size_t MaxTiles = 16384;

		/** Tuiles relues en entier au plus par UpdateFromMask (une tuile entière
		 *  = 590 Kio à parcourir) ; les suivantes attendent l'appel d'après. Une
		 *  tuile se relit en entier quand elle arrive dans le rayon (chargement
		 *  par E0-1) : à la marche, ~3 par seconde ; 4 tuiles ≈ 5 ms par appel (Proposition). */
		size_t MaxFullReadsPerUpdate = 4;
	};

	struct CoverageStats
	{
		size_t Tiles = 0;          // vignettes en mémoire
		size_t FoldedCells = 0;    // cellules qui portent des vignettes repliées
		size_t Bytes = 0;          // mémoire approximative
		size_t RefreshedTiles = 0; // vignettes recalculées depuis le masque (cumul)
		size_t ReadTexels = 0;     // texels relus dans le masque (cumul)
	};

	class MapCoverage
	{
	public:
		explicit MapCoverage(const CoverageConfig& InConfig = CoverageConfig());
		~MapCoverage();
		MapCoverage(const MapCoverage&) = delete;
		MapCoverage& operator=(const MapCoverage&) = delete;

		// Hôte ------------------------------------------------------------------

		/** Relit les tuiles chargées dans RadiusM autour des points (positions des
		 *  joueurs) dont la révision a changé depuis la dernière lecture. Avec
		 *  RectSource (l'autorité de propreté elle-même), ne relit que le
		 *  rectangle changé (TileChangedSince) ; sinon, toute la tuile.
		 *  Renvoie le nombre de vignettes modifiées. À appeler 2 à 4 fois par
		 *  seconde (Proposition) : 160 m couvrent la zone chargée par E0-1.
		 *  Preview (joueur) : l'aperçu des tuiles qui ne sont plus dans le rayon est oublié. */
		size_t UpdateFromMask(const IMaskTiles& Mask, const std::vector<Vec3d>& Focus, double RadiusM = 160.0,
			const Pan::Cleanliness::CleanlinessAuthority* RectSource = nullptr, MaskRead Mode = MaskRead::Team);

		/** Tuiles laissées pour l'appel suivant par le dernier UpdateFromMask
		 *  (budget MaxFullReadsPerUpdate atteint). */
		size_t PendingReads() const;

		/** Relit une tuile (entière si FullRead) ; vrai si la vignette affichée a changé. */
		bool RefreshTile(const IMaskTiles& Mask, MaskTileId Tile, bool bFullRead = true,
			const Pan::Cleanliness::CleanlinessAuthority* RectSource = nullptr, MaskRead Mode = MaskRead::Team);

		/** Tuiles qui portent un aperçu local (joueur). */
		size_t PreviewTiles() const;
		/** Pixels que l'aperçu montre plus propres que la carte de l'équipe (contrôles :
		 *  0 une fois le masque du joueur réparé par l'hôte). */
		size_t PreviewAheadPixels() const;

		/** Pixels changés depuis le dernier appel pour cette sortie (format :
		 *  voir Import). Vide si rien n'a changé. Avec MaxBytes > 0, s'arrête
		 *  avant de dépasser MaxBytes (au moins une tuile part) : les tuiles
		 *  restantes attendent l'appel suivant (débit borné). */
		void TakeDelta(std::vector<uint8_t>& Out, size_t Outlet = kPlayersOutlet, size_t MaxBytes = 0);
		/** Tout l'état (arrivée d'un joueur, sauvegarde). */
		void ExportAll(std::vector<uint8_t>& Out) const;

		/** Nouvelle sortie (hôte de zone : la Vérité ; Vérité : un hôte). Elle
		 *  part vide : ce qui est déjà connu passe par ExportAll. */
		size_t AddOutlet();
		size_t NumOutlets() const;
		/** Tuiles qui ont des pixels à envoyer sur cette sortie. */
		size_t PendingDeltaTiles(size_t Outlet = kPlayersOutlet) const;

		// Joueur, hôte de zone, Vérité ---------------------------------------------

		/** Applique un delta ou un état complet : chaque pixel prend le maximum
		 *  de sa valeur et de la valeur reçue (un état complet ne retire rien).
		 *  Faux (état inchangé) si les octets sont invalides. Ce qui est reçu
		 *  n'est renvoyé sur aucune sortie (un joueur ne réexpédie rien). */
		bool Import(const std::vector<uint8_t>& Data);
		/** Comme Import, mais les pixels qui ont changé ici partent sur toutes
		 *  les sorties sauf FromOutlet (kNoOutlet : toutes). Hôte de zone qui
		 *  reçoit de la Vérité (FromOutlet = sa sortie « Vérité ») ; Vérité qui
		 *  reçoit d'un hôte (FromOutlet = la sortie de cet hôte). */
		bool ImportAndRelay(const std::vector<uint8_t>& Data, size_t FromOutlet);

		// Lecture ------------------------------------------------------------------

		const TileThumb* Find(MaskTileId Tile) const;
		/** Toutes les vignettes, dans l'ordre des identifiants. */
		void AllTiles(std::vector<const TileThumb*>& Out) const;
		/** Aires repliées par cellule de propreté (vignettes sorties du budget). */
		const std::map<CellId, AreaCm2>& FoldedCells() const { return Folded; }
		/** Augmente à chaque changement visible sur la carte. */
		uint32_t Revision() const { return Rev; }
		/** Aire propre estimée par la carte de l'équipe (cm², sans l'aperçu) : tests et contrôles seulement. */
		AreaCm2 EstimatedCleanCm2() const;
		CoverageStats Stats() const;
		/** Empreinte de la carte de l'équipe (sans l'aperçu local) et des cellules repliées. */
		uint64_t StateHash() const;

		/** Fixe une vignette entière (tests, outils), sans maximum : Px = 1 024
		 *  octets, ramenés aux 16 niveaux. Les pixels changés partent partout. */
		void SetTile(MaskTileId Tile, const uint8_t* Px);

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
		CoverageConfig Config;
		std::map<CellId, AreaCm2> Folded;
		uint32_t Rev = 0;
	};

	// ------------------------------------------------------------------------
	// Géométrie stricte (Private/Map/PanMapGeometry.cpp, flottant strict) :
	// mêmes résultats sur chaque PC.
	// ------------------------------------------------------------------------

	/** Repère d'une tuile de masque, chargée ou non (celui d'E0-1). */
	bool ThumbTileFrame(MaskTileId Tile, MaskTileFrame& Out);
	/** Bits « possédés » d'une vignette : centre du pixel dans la cellule de la tuile. */
	void ComputeOwnedBits(const MaskTileFrame& Frame, uint8_t Out[kThumbOwnedBytes]);
	/** Centre lune-fixe du pixel (X, Y) d'une vignette (dans le plan de la tuile). */
	Vec3d ThumbPixelCenter(const MaskTileFrame& Frame, double X, double Y);
}
