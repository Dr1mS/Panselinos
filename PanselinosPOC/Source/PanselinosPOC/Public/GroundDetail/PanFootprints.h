// Pansélinos - Détails du sol proche (chantier 2 : le pas)
// Empreintes persistantes, détection des pas, poussière soulevée.
//
// C++17 pur, aucune dépendance Unreal. Voir tools/grounddetail/README.md et
// INTEGRATION.md.
//
// Principe (PROPOSITION validée dans son principe le 6 décembre 2026) :
// - les empreintes sont rangées par tuile du masque de propreté (E0-1 :
//   cellule de niveau 17, 30,72 m de côté), 12 octets chacune ;
// - l'hôte détecte les pas (StepTracker), fabrique l'empreinte (MakeFootprint)
//   et la diffuse dans l'ordre de l'hôte, sur le même canal et avec le même
//   compteur HostOrder que les passages d'outil (E0-10) ; chaque machine
//   applique empreintes et passages dans cet ordre : mêmes octets partout ;
// - un passage d'outil efface une empreinte quand il a nettoyé au moins 90 %
//   de sa semelle (lecture du masque après le passage) ; le rendu masque déjà la
//   partie nettoyée d'une empreinte entamée ;
// - un pas posé sur du sol déjà propre laisse une empreinte « sur propre »
//   (relief faible, sans assombrissement) qu'un passage qui la touche efface ;
// - les empreintes patrimoniales (traces d'Apollo 11) ne s'effacent jamais ;
// - au-delà de MaxPerTile empreintes ordinaires, les plus anciennes se fondent
//   dans une carte « sol piétiné » de 32 × 32 cases (~1 m) par tuile.
//
// Garanties : même suite d'appels (Apply, ApplyStroke) avec le même masque =>
// même StateHash sur toute machine x64 (flottant strict, entiers ailleurs).
#pragma once

#include "Contracts/PanContracts.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <vector>

namespace Pan::GroundDetail
{
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::IMaskTiles;
	using Pan::Contracts::MaskTileFrame;
	using Pan::Contracts::MaskTileId;
	using Pan::Contracts::PlayerId;
	using Pan::Contracts::Vec3d;

	enum FootprintFlags : uint8_t
	{
		Foot_None = 0,
		Foot_Left = 1 << 0,      // pied gauche (semelle en miroir)
		Foot_Heritage = 1 << 1,  // trace historique : jamais effacée ni fondue
		Foot_OnClean = 1 << 2,   // posée sur du propre : relief faible, sans assombrissement
	};

	/** Une empreinte : 12 octets sur le réseau. Position dans la tuile en
	 *  1/65 536 de côté (0,47 mm), cap en 1/256 de tour depuis l'est de la tuile
	 *  vers le nord, profondeur en 1/8 de mm (3 mm à 3 cm : rapport préliminaire
	 *  d'Apollo 11, p. 48). */
	struct Footprint
	{
		uint16_t X = 0;
		uint16_t Y = 0;
		uint8_t Yaw = 0;
		uint8_t DepthQ = 0;
		uint8_t Flags = Foot_None;
		uint8_t Kind = 0;        // 0 = botte ; réservé (roues du rover en ère 1)
		uint32_t Order = 0;      // HostOrder (32 bits bas) ; 0 pour le patrimoine
	};
	constexpr size_t kFootprintWireBytes = 12;
	constexpr double kFootprintDepthUnitM = 0.000125;

	/** Empreinte et sa tuile, telles que l'hôte les diffuse (20 octets). */
	struct FootprintEvent
	{
		MaskTileId Tile = 0;
		Footprint Print;
	};
	constexpr size_t kFootprintEventBytes = 20;
	void EncodeFootprintEvent(const FootprintEvent& Event, uint8_t Out[kFootprintEventBytes]);
	bool DecodeFootprintEvent(const uint8_t* Data, size_t Size, FootprintEvent& Out);

	struct FootprintParams
	{
		/** Empreintes ordinaires gardées par tuile avant fonte dans « sol piétiné ».
		 *  3 000 × 12 o = 36 Kio par tuile (PROPOSITION : « pour toujours », comme
		 *  en vrai, avec un plafond de mémoire). */
		uint32_t MaxPerTile = 3000;
		/** Assombrissement ajouté à une case de « sol piétiné » par empreinte fondue. */
		uint8_t TrampleStep = 24;
		/** Semelle (botte d'Apollo, PROPOSITION) : 33 × 13 cm. */
		double SoleLengthM = 0.33;
		double SoleWidthM = 0.13;
		/** Part de la semelle nettoyée qui efface l'empreinte (millièmes). */
		int32_t EraseCoveragePermil = 900;
		/** Marge d'effacement d'une empreinte « sur propre » autour du passage. */
		double OnCleanEraseMarginM = 0.05;
	};

	constexpr uint32_t kTrampleCellsPerSide = 32;

	/** Centre lune-fixe d'une empreinte SUR LE PLAN DE LA TUILE. Attention : les tuiles du
	 *  masque sont posées sur la sphère de référence, ce point peut donc être à des centaines
	 *  de mètres sous le sol. Pour le rendu, utiliser FootprintCenterAtRadius. */
	bool FootprintCenter(const MaskTileFrame& Frame, const Footprint& Print, Vec3d& OutCenter);
	/** Même direction depuis le centre de la Lune, ramenée au rayon RadiusM (par exemple le
	 *  rayon des pieds du joueur) ; la colle la pose ensuite au sol par une trace courte. */
	bool FootprintCenterAtRadius(const MaskTileFrame& Frame, const Footprint& Print, double RadiusM, Vec3d& OutCenter);
	double FootprintYawRad(const Footprint& Print);
	double FootprintDepthM(const Footprint& Print);

	class FootprintStore
	{
	public:
		explicit FootprintStore(const FootprintParams& InParams = FootprintParams());

		/** Hôte : fabrique l'empreinte d'un pas posé en Where (lune-fixe), pointe
		 *  du pied dans la direction Forward (tangente au sol), profondeur DepthM.
		 *  Lit le masque au centre pour le drapeau « sur propre ». Faux si Where
		 *  n'est sur aucune tuile. N'applique rien : appeler Apply ensuite. */
		bool MakeFootprint(const IMaskTiles* Mask, const Vec3d& Where, const Vec3d& Forward, double DepthM,
			bool bLeft, uint32_t HostOrder, FootprintEvent& Out) const;

		/** Toutes les machines, dans l'ordre de l'hôte. */
		void Apply(const FootprintEvent& Event);

		/** Toutes les machines, juste après que l'autorité de propreté a appliqué
		 *  le même passage (le masque doit déjà le contenir). Renvoie le nombre
		 *  d'empreintes effacées. */
		int ApplyStroke(const IMaskTiles& Mask, const CleanStroke& Stroke);

		// Lecture (rendu) -------------------------------------------------------

		const std::vector<Footprint>* TilePrints(MaskTileId Tile) const;
		/** 32 × 32 octets (0 = intact), nullptr si la tuile n'a rien de fondu. */
		const uint8_t* TrampleMap(MaskTileId Tile) const;
		/** Augmente à chaque changement de la tuile (le rendu ne reconstruit que si elle a changé). */
		uint32_t TileRevision(MaskTileId Tile) const;
		void TilesWithPrints(std::vector<MaskTileId>& Out) const;
		size_t TotalPrints() const;

		// Arrivée d'un joueur, sauvegarde ----------------------------------------

		/** Instantané d'une tuile, à envoyer avec la tuile du masque (TileData de E0-10),
		 *  juste après elle sur le même canal. Toujours vrai : une tuile sans empreinte
		 *  donne un instantané vide, qui vide la tuile chez le client. */
		bool ExportTile(MaskTileId Tile, std::vector<uint8_t>& Out) const;
		/** Remplace la tuile par l'instantané (un instantané vide la retire). */
		bool ImportTile(const std::vector<uint8_t>& Data);
		/** Client : la tuile du masque est déchargée (TileRelease), ses empreintes aussi. */
		void ReleaseTile(MaskTileId Tile);
		/** Empreinte d'une seule tuile (0 si absente), pour comparer hôte et client tuile par tuile. */
		uint64_t TileHash(MaskTileId Tile) const;
		void SaveState(std::vector<uint8_t>& Out) const;
		bool LoadState(const std::vector<uint8_t>& Data);

		uint64_t StateHash() const;
		const FootprintParams& Params() const { return P; }

	private:
		struct TileData
		{
			std::vector<Footprint> Prints;
			std::vector<uint8_t> Trample;   // vide ou 32 × 32
			uint32_t Revision = 0;
		};
		void FoldOldest(TileData& T);
		FootprintParams P;
		std::map<MaskTileId, TileData> Tiles;
	};

	// ---------------------------------------------------------------------------
	// Détection des pas (hôte, un suivi par joueur).
	// ---------------------------------------------------------------------------

	struct StepParams
	{
		double StrideM = 0.95;         // distance au sol entre deux pas (bonds lunaires : PROPOSITION)
		double MinSpeedMps = 0.15;     // en dessous, pas de nouveau pas (piétinement sur place)
		double FootOffsetM = 0.11;     // demi-écart des pieds
		double DepthMinM = 0.006;      // pas lent
		double DepthMaxM = 0.022;      // pas rapide
		double LandingDepthM = 0.03;   // réception d'un saut : deux empreintes côte à côte
		double SpeedForMaxDepthMps = 3.0;
	};

	struct StepOut
	{
		Vec3d Where;        // centre de la semelle, au sol
		Vec3d Forward;      // tangent au sol
		double DepthM = 0.0;
		bool bLeft = false;
	};

	class StepTracker
	{
	public:
		explicit StepTracker(const StepParams& InParams = StepParams()) : SP(InParams) {}
		void Reset();
		/** Position des pieds (au sol) et normale du sol à chaque tick. Ajoute
		 *  0, 1 ou 2 pas à Out (2 à la réception d'un saut). Seed = graine de la
		 *  partie ; la profondeur ne dépend que de (Seed, Player, numéro de pas,
		 *  vitesse). */
		void Update(const Vec3d& FeetPos, const Vec3d& Up, bool bGrounded, double DtS, uint64_t Seed,
			PlayerId Player, std::vector<StepOut>& Out);
		uint32_t StepCount() const { return Steps; }

	private:
		StepParams SP;
		bool bHasLast = false;
		bool bWasGrounded = true;
		Vec3d Last;
		Vec3d Heading;
		bool bHasHeading = false;
		double Accum = 0.0;
		bool bNextLeft = false;
		uint32_t Steps = 0;
	};

	/** Traces patrimoniales le long d'une polyligne lune-fixe (positions au sol),
	 *  pas alternés, profondeur 1,5 à 3 cm. Drapeau Foot_Heritage, Order 0. */
	void HeritageTrailEvents(const std::vector<Vec3d>& Polyline, uint64_t Seed, const StepParams& Params,
		std::vector<FootprintEvent>& Out);

	// ---------------------------------------------------------------------------
	// Poussière soulevée au pas (rendu seul, aucun effet sur le masque).
	// ---------------------------------------------------------------------------

	/** Paramètres d'un jet de grains (rapport Apollo 11, p. 37 : presque tous les
	 *  grains partent avec le même angle et la même vitesse, trajectoires
	 *  balistiques, pas de nuage qui flotte). Repère du pas : x = avant, y = gauche,
	 *  z = haut. */
	struct DustKick
	{
		int Count = 0;
		double SpeedMinMps = 0.0;
		double SpeedMaxMps = 0.0;
		double ElevationRad = 0.0;
		double ElevationJitterRad = 0.0;
		double AzimuthJitterRad = 0.0;
		double SpawnRadiusM = 0.0;
		double GrainSizeM = 0.0;       // taille d'affichage d'un grain
		double GravityMps2 = 1.62;
		double LifetimeS = 0.0;        // vol le plus long
	};

	/** Jet d'un pas. Visibility = curseur du créateur « poussière soulevée plus
	 *  visible » (GDD §6), 0 = réel. */
	DustKick DustKickForStep(double DepthM, double SpeedMps, double Visibility);

	struct DustParticle
	{
		float Pos[3] = { 0.f, 0.f, 0.f };
		float Vel[3] = { 0.f, 0.f, 0.f };
		float SizeM = 0.f;
		float LandS = 0.f;  // instant où le grain retombe au sol (z = 0)
	};
	/** Grains au départ (pour Niagara ou un rendu CPU), déterministes. */
	void SampleDustKick(const DustKick& Kick, uint64_t Seed, std::vector<DustParticle>& Out);
}
