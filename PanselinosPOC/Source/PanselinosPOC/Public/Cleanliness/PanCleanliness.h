// Pansélinos - Propreté (lot E0-1)
// Autorité de propreté : chaque passage d'outil devient des cm² nettoyés exacts,
// mémorisés dans un masque fin autour des joueurs et dans le cumul de la
// cellule de propreté (GDD §2.4).
//
// C++17 pur, aucune dépendance Unreal. Implémente les contrats
// ICleanAuthority et IMaskTiles (Contracts/PanCleaning.h, lot E0-0) sans les
// modifier. Voir tools/cleanliness/README.md.
//
// Choix du lot (Proposition, le GDD ne les fixe pas) :
// - Une tuile du masque = une cellule de la cube-sphère de niveau 17
//   (~21 m de côté au centre d'une face), posée à plat sur le plan tangent à la
//   sphère de référence au centre de la cellule. Chaque tuile est donc dans une
//   seule cellule de propreté (niveau 11), et l'identifiant de tuile
//   (MaskTileId) est le CellId de niveau 17.
// - 4 cm par texel (GDD : 2 à 5 cm), 768 × 768 texels (30,72 m) : le carré
//   couvre la cellule la plus déformée (près des coins du cube) plus une marge
//   de recouvrement avec les voisines, pour que le rendu trouve dans n'importe
//   quelle tuile qui couvre un point la bonne valeur.
// - Chaque texel porte 8 sous-échantillons (un bit chacun, motif « tour »
//   8 × 8) : la brosse à dents de 2 cm laisse une trace continue. Un
//   sous-échantillon vaut 2 cm² ; l'aire nettoyée est comptée en entiers.
// - Le tracé d'un passage se fait en virgule fixe (1/256 de texel) avec des
//   entiers seulement : mêmes octets sur chaque PC, quel que soit le mode /fp.
//   Seule la projection des extrémités sur la tuile est en double, dans un
//   fichier compilé en mode flottant strict.
// - Une aire n'est comptée que dans la tuile « propriétaire » (celle dont la
//   cellule contient le point) ; les marges ne servent qu'au rendu.
#pragma once

#include "Contracts/PanContracts.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace Pan::Cleanliness
{
	using Pan::Contracts::AreaCm2;
	using Pan::Contracts::CellId;
	using Pan::Contracts::CellView;
	using Pan::Contracts::CleanResult;
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::ForbiddenZone;
	using Pan::Contracts::GameTimeMs;
	using Pan::Contracts::ICleanAuthority;
	using Pan::Contracts::IGameEventSink;
	using Pan::Contracts::IMaskTiles;
	using Pan::Contracts::LengthMm;
	using Pan::Contracts::MaskTileFrame;
	using Pan::Contracts::MaskTileId;
	using Pan::Contracts::MassG;
	using Pan::Contracts::Permil;
	using Pan::Contracts::PlayerId;
	using Pan::Contracts::StrokeLimits;
	using Pan::Contracts::Vec3d;

	/** Version du lot (formats d'export et de sauvegarde compris). */
	constexpr uint32_t kCleanlinessVersion = 1;

	// ------------------------------------------------------------------------
	// Constantes du masque (Proposition E0-1).
	// ------------------------------------------------------------------------

	constexpr int kTileLevel = 17;                 // niveau de cube-sphère d'une tuile
	constexpr int32_t kTexelSizeMm = 40;           // 4 cm par texel
	constexpr uint32_t kTexelsPerSide = 768;       // 30,72 m de côté
	constexpr int kSamplesPerTexel = 8;            // un bit par sous-échantillon
	constexpr int64_t kSubUnitsPerTexel = 256;     // virgule fixe : 1/256 de texel (0,156 mm)
	constexpr int64_t kUnitsPerM = kSubUnitsPerTexel * 1000 / kTexelSizeMm;  // 6 400
	constexpr AreaCm2 kSampleAreaCm2 = AreaCm2(kTexelSizeMm) * kTexelSizeMm / 100 / kSamplesPerTexel;  // 2 cm²
	constexpr size_t kTileBytes = size_t(kTexelsPerSide) * kTexelsPerSide;  // 589 824 octets
	constexpr int kQuartersPerLayer = 4;            // couche de poussière d'un sous-échantillon, en quarts
	constexpr int kMaxToolValue = 4;                // ToolId::BackpackVacuum

	/** Au-delà, un passage est mal formé (Malformed) : bornes du calcul entier. */
	constexpr LengthMm kMaxStrokeLengthMm = 4000;   // 4 m par passage
	constexpr LengthMm kMaxStrokeWidthMm = 10000;   // 10 m de large

	/** Tolérance sur la vitesse de tête (gigue des durées mesurées par le client). */
	constexpr Permil kSpeedTolerancePermil = 1250;

	static_assert(kUnitsPerM * kTexelSizeMm == kSubUnitsPerTexel * 1000, "texel = nombre entier d'unités");
	static_assert(kSampleAreaCm2 * kSamplesPerTexel * 100 == AreaCm2(kTexelSizeMm) * kTexelSizeMm, "aire d'un sous-échantillon entière");
	static_assert(kSubUnitsPerTexel % (2 * kSamplesPerTexel) == 0, "motif des sous-échantillons sur la grille");

	// ------------------------------------------------------------------------
	// Réglages, vues et deltas.
	// ------------------------------------------------------------------------

	struct CleanlinessConfig
	{
		/** Vrai sur l'hôte qui fait autorité (GDD §4.1) : il garde les tuiles
		 *  qui s'éloignent (en compressé), émet les événements d'hôte et charge
		 *  de lui-même les tuiles sous un passage. Faux sur un client, qui rejoue
		 *  les passages diffusés sur les tuiles qu'il a. */
		bool bAuthority = true;

		/** Densité de poussière (g/m²), dust.surface_density_g_per_m2 de
		 *  Data/Balance/ere0.json (E0-5) ; la colle la passe à la création.
		 *  Valeur par défaut = celle d'E0-5 au 5 décembre 2026 (100 g/m²). */
		MassG DustDensityGPerM2 = 100;

		/** Résidence (Proposition) : tuiles chargées dans ce rayon autour des
		 *  joueurs (le rendu doit montrer les traces jusqu'à 150 m), rendues au
		 *  repos au-delà du second rayon. */
		double LoadRadiusM = 160.0;
		double UnloadRadiusM = 200.0;

		/** Les tuiles dont le carré est à plus de ce rayon de tout joueur gardent
		 *  leurs texels compressés en mémoire (Proposition). */
		double HotRadiusM = 48.0;

		/** Plafond des tuiles au repos (compressées) gardées par l'hôte. Au-delà,
		 *  les plus anciennes se fondent dans leur cellule (GDD §2.4) : leur
		 *  aire reste dans le cumul, seule leur part de propre est gardée (une
		 *  douzaine d'octets) et la tuile revient mouchetée à cette part.
		 *  Une tuile jamais nettoyée se charge toujours sale. */
		size_t DormantBudgetBytes = size_t(32) * 1024 * 1024;

		/** Passages répétés (décision d'Adrien du 6 décembre 2026 : « aussi en
		 *  jeu ») : quarts de la couche de poussière qu'un passage de l'outil
		 *  retire, indexé par ToolId (1 à 4). 4 = la couche part d'un coup (comme
		 *  en version 1). Avec 1, il faut 4 passages au même endroit : chacun
		 *  rapporte un quart de la poussière et un quart de l'aire (CleanedCm2,
		 *  cellules ; décision d'Adrien du 6 décembre au soir : « faut pas que
		 *  1/4 ne rapporte 0 m² ») ; le bit du masque ne passe à propre qu'au
		 *  passage qui finit la couche. Brosse à dents = 1, les autres = 4 : la
		 *  colle le lit dans Data/Balance/ (layer_quarters_per_pass). */
		uint8_t QuartersPerPass[kMaxToolValue + 1] = { 4, 4, 4, 4, 4 };
	};

	/** Variation du cumul d'une cellule, pour la Vérité (GDD §4.1 : deltas
	 *  toutes les 1 à 5 s) et pour les clients (E0-10). */
	struct CellDelta
	{
		CellId Cell = Pan::Contracts::kNoCell;
		AreaCm2 DeltaCm2 = 0;     // depuis le dernier TakeCellDeltas
		AreaCm2 CleanedCm2 = 0;   // cumul exact après variation
	};

	struct MaskMemoryStats
	{
		size_t LoadedTiles = 0;   // tuiles chargées (repère connu)
		size_t RawTiles = 0;      // dont tuiles avec texels en mémoire (non uniformes)
		size_t RawBytes = 0;      // octets de texels
		size_t PackedTiles = 0;   // tuiles chargées dont les texels sont compressés en mémoire
		size_t PackedBytes = 0;
		size_t DormantTiles = 0;  // tuiles au repos (compressées)
		size_t DormantBytes = 0;
		size_t MeltedTiles = 0;   // tuiles fondues dans leur cellule (dessin perdu, part de propre gardée)
	};

	// ------------------------------------------------------------------------
	// Autorité de propreté et masque fin.
	// ------------------------------------------------------------------------

	/** Journal des derniers changements d'une tuile (rectangles de texels par
	 *  révision), pour qu'un lecteur (rendu) ne relise que ce qui a changé
	 *  depuis la révision qu'il a. */
	struct TileChangeLog
	{
		struct Entry { uint32_t Revision = 0; int32_t X0 = 0, Y0 = 0, X1 = -1, Y1 = -1; };
		static constexpr int kEntries = 16;
		Entry Entries[kEntries];
		int Count = 0;
		int Next = 0;
		uint32_t Floor = 0;  // avant cette révision (comprise), on ne sait plus

		void Reset(uint32_t Revision) { Count = 0; Next = 0; Floor = Revision; }
		void Add(uint32_t Revision, int32_t X0, int32_t Y0, int32_t X1, int32_t Y1)
		{
			if (Count == kEntries) { Floor = Entries[Next].Revision; --Count; }
			Entries[Next] = Entry{ Revision, X0, Y0, X1, Y1 };
			Next = (Next + 1) % kEntries;
			++Count;
		}
		/** Rectangle changé depuis Since (vide si rien : X1 < X0) ; faux si le journal ne remonte pas jusque-là. */
		bool Since(uint32_t Since, int32_t& X0, int32_t& Y0, int32_t& X1, int32_t& Y1) const
		{
			if (Since < Floor) return false;
			X0 = Y0 = 1 << 30; X1 = Y1 = -1;
			for (int K = 0; K < Count; ++K)
			{
				const Entry& E = Entries[(Next - 1 - K + kEntries) % kEntries];
				if (E.Revision <= Since) continue;
				X0 = E.X0 < X0 ? E.X0 : X0; Y0 = E.Y0 < Y0 ? E.Y0 : Y0;
				X1 = E.X1 > X1 ? E.X1 : X1; Y1 = E.Y1 > Y1 ? E.Y1 : Y1;
			}
			return true;
		}
	};

	class CleanlinessAuthority final : public ICleanAuthority, public IMaskTiles
	{
	public:
		explicit CleanlinessAuthority(const CleanlinessConfig& InConfig = CleanlinessConfig());
		~CleanlinessAuthority() override;
		CleanlinessAuthority(const CleanlinessAuthority&) = delete;
		CleanlinessAuthority& operator=(const CleanlinessAuthority&) = delete;

		// ICleanAuthority -----------------------------------------------------

		/** Fonction déterministe de (état, passage, limites). Sur l'hôte, charge
		 *  les tuiles sous les extrémités du passage si besoin. Sur un client,
		 *  n'écrit que dans les tuiles qu'il a (refus NotLoaded s'il n'en a
		 *  aucune sous le passage). Ne renvoie jamais OutOfReach (contrôle de
		 *  E0-10). */
		CleanResult ApplyStroke(const CleanStroke& Stroke, const StrokeLimits& Limits) override;
		uint8_t CellCleanliness(CellId Cell) const override;
		bool GetCellView(CellId Cell, CellView& Out) const override;
		void SetForbiddenZones(const std::vector<ForbiddenZone>& Zones) override;
		uint64_t StateHash() const override;

		// IMaskTiles ----------------------------------------------------------

		void TilesNear(const Vec3d& Where, double RadiusM, std::vector<MaskTileId>& Out) const override;
		bool GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const override;
		uint32_t TileRevision(MaskTileId Tile) const override;
		/** Texels changés depuis la révision Since (rectangle, vide si rien) ;
		 *  faux si on ne sait plus (tuile rechargée, journal trop court) : tout relire. */
		bool TileChangedSince(MaskTileId Tile, uint32_t Since, int32_t& X0, int32_t& Y0, int32_t& X1, int32_t& Y1) const;
		/** Texel = couverture des 8 sous-échantillons : 0, 32, 64, … 223, 255. */
		bool CopyTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint8_t* Out) const override;
		bool ExportTile(MaskTileId Tile, std::vector<uint8_t>& Out) const override;
		/** Remplace (ou charge) la tuile par l'instantané. Ne change pas les cumuls
		 *  de cellule : ceux-ci arrivent par SetCellCleaned. */
		bool ImportTile(const std::vector<uint8_t>& Data) override;

		/** Enlèvement de la couche, pour le rendu du creusé (2 octets par texel,
		 *  ligne par ligne comme CopyTexels) : [0] = part des sous-échantillons
		 *  touchés (propres ou entamés), 0..255 ; [1] = profondeur moyenne de
		 *  ces sous-échantillons, 0..255 (255 = couche entière). Sans couche
		 *  entamée, [0] = CopyTexels et [1] = 255 là où [0] > 0. */
		bool CopyRemovalTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint8_t* Out) const;
		/** Nombre de texels entamés (couche pas finie) dans les tuiles chargées. */
		size_t PartialTexelCount() const;

		// Résidence -----------------------------------------------------------

		/** Charge les tuiles proches des points donnés (positions des joueurs),
		 *  met au repos celles qui sont loin de tous. À appeler à chaque trame
		 *  ou chaque seconde : le balayage ne se refait que si un point a bougé
		 *  de plus de 8 m. */
		void UpdateResidency(const std::vector<Vec3d>& Focus);
		bool LoadTile(MaskTileId Tile);
		bool IsTileLoaded(MaskTileId Tile) const;

		/** Tuile (cellule de niveau 17) qui contient Where. */
		static MaskTileId TileIdAt(const Vec3d& Where);
		/** Cellule de propreté (niveau 11) qui contient la tuile. */
		static CellId CellOfTile(MaskTileId Tile);
		/** Repère d'une tuile, chargée ou non. Faux si l'identifiant n'est pas une tuile. */
		static bool ComputeTileFrame(MaskTileId Tile, MaskTileFrame& Out);
		/** Texel (fractionnaire, en texels) d'un point lune-fixe, par projection
		 *  centrale sur le plan de la tuile (la même que le tracé). Le rendu
		 *  (E0-2) doit projeter de la même façon. */
		static bool WorldToTexel(const MaskTileFrame& Frame, const Vec3d& Where, double& OutX, double& OutY);

		// Cellules ------------------------------------------------------------

		/** Variations des cellules depuis le dernier appel, triées par cellule. */
		void TakeCellDeltas(std::vector<CellDelta>& Out);
		/** Fixe le cumul d'une cellule (client ou Vérité qui reçoit un delta). */
		void SetCellCleaned(CellId Cell, AreaCm2 CleanedCm2);
		AreaCm2 TeamCleanedCm2() const;
		AreaCm2 PlayerCleanedCm2(PlayerId Player) const;

		// Divers ----------------------------------------------------------------

		/** Événements émis : passage_refuse, premier_m2, palier_surface (hôte seulement). */
		void SetEventSink(IGameEventSink* Sink);
		void SetDustDensity(MassG GPerM2);
		/** Quarts de couche par passage d'un outil (1 à 4), voir CleanlinessConfig. */
		void SetQuartersPerPass(Pan::Contracts::ToolId Tool, int Quarters);
		MaskMemoryStats GetMemoryStats() const;

		/** Empreinte des texels des tuiles chargées (comparaison hôte / client). */
		uint64_t MaskHash() const;
		/** Empreinte du contenu d'une tuile chargée, 0 si absente. */
		uint64_t TileHash(MaskTileId Tile) const;

		/** Sauvegarde complète (cellules, joueurs, tuiles chargées et au repos). */
		void SaveState(std::vector<uint8_t>& Out) const;
		/** Recharge une sauvegarde ; les tuiles reviennent au repos et se
		 *  rechargent avec UpdateResidency. Faux (état inchangé) si invalide. */
		bool LoadState(const std::vector<uint8_t>& Data);

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
	};

	/** Émet cellule_entree (local) quand un joueur change de cellule de propreté.
	 *  Valeur = propreté de la cellule (0..255). En ère 0 l'octet ne bouge pas
	 *  (~5 900 m² par pas) : afficher plutôt des m² (CellView::CleanedCm2). */
	class CellEntryTracker
	{
	public:
		void Update(PlayerId Player, const Vec3d& Where, GameTimeMs TimeMs, const ICleanAuthority& Authority, IGameEventSink* Sink);
		void Forget(PlayerId Player);

	private:
		std::map<PlayerId, CellId> LastCell;
	};
}
