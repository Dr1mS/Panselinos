// Pansélinos - Ressenti du nettoyage (fil « Rendre le nettoyage satisfaisant », 6 décembre 2026)
//
// Tout ce qui rend le geste satisfaisant sans rien changer à l'état partagé :
// - TraceLayer : couche cosmétique des sillons (outil et sens de chaque passage)
//   et prédiction locale de ses propres passages (le sol se creuse tout de suite,
//   sans attendre l'hôte) ;
// - FeelWindow : fenêtre RGBA8 autour du joueur, lue par le shader du creusé
//   (Shaders/CleanFeel/CleanFeel.ush) : R = part enlevée (bord), G = profondeur,
//   B = outil et prédiction, A = sens du passage ;
// - DustSim : grains projetés en arcs balistiques (vide, g = 1,62 m/s²) ;
// - ContactFeel : paramètres du son de contact (sale / propre), tics de la
//   réserve, bip du m², vibration.
//
// La seule vérité est le masque de propreté (lot E0-1, Cleanliness/) : rien ici
// ne part sur le réseau ni n'entre dans une empreinte. Les maths en double sont
// tolérées (cosmétique), mais rien ne dépend de l'ordre d'arrivée au-delà de ce
// que l'œil voit. Tout ce qui n'est pas dans le GDD v0.10 est une PROPOSITION
// (voir tools/cleanfeel/README.md).
//
// C++17 pur, aucune dépendance Unreal : testé hors moteur (tools/cleanfeel/).
#pragma once

#include "Contracts/PanContracts.h"

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <vector>

namespace Pan::Cleanliness { class CleanlinessAuthority; }

namespace Pan::CleanFeel
{
	using Pan::Contracts::AreaCm2;
	using Pan::Contracts::CleanResult;
	using Pan::Contracts::CleanStroke;
	using Pan::Contracts::CommandId;
	using Pan::Contracts::MaskTileFrame;
	using Pan::Contracts::MaskTileId;
	using Pan::Contracts::MassG;
	using Pan::Contracts::ToolId;
	using Pan::Contracts::Vec3d;

	constexpr uint32_t kCleanFeelVersion = 1;

	// ------------------------------------------------------------------------
	// Octets de trace (16 bits par texel de 4 cm, mêmes tuiles que le masque).
	// Bas : bits 0-2 = outil (ToolId, 0 = aucune trace), bit 3 = prédit,
	//       bits 4-6 = passages prédits non confirmés (0..7),
	//       bit 7 = un passage confirmé est passé là (sinon, une prédiction
	//       refusée ou expirée efface le texel).
	// Haut : sens du dernier passage, 256 pas sur un tour (0 = est de la tuile,
	//       64 = nord), le sens compte (rides « pelouse tondue »).
	// ------------------------------------------------------------------------

	constexpr uint16_t kTraceToolMask = 0x0007;
	constexpr uint16_t kTracePredicted = 0x0008;
	constexpr int kTracePendingShift = 4;
	constexpr uint16_t kTracePendingMask = 0x0070;
	constexpr uint16_t kTraceConfirmed = 0x0080;

	constexpr ToolId TraceTool(uint16_t V) { return static_cast<ToolId>(V & kTraceToolMask); }
	constexpr bool TraceIsPredicted(uint16_t V) { return (V & kTracePredicted) != 0; }
	constexpr bool TraceIsConfirmed(uint16_t V) { return (V & kTraceConfirmed) != 0; }
	constexpr int TracePending(uint16_t V) { return int((V & kTracePendingMask) >> kTracePendingShift); }
	constexpr uint8_t TraceDirection(uint16_t V) { return static_cast<uint8_t>(V >> 8); }

	/** Sens (0..255) d'un déplacement (DX vers l'est, DY vers le nord de la tuile). */
	uint8_t QuantizeDirection(double DX, double DY);

	struct TraceConfig
	{
		/** Tuiles de trace gardées en mémoire (1,2 Mo chacune) ; au-delà, les
		 *  moins récemment touchées sont oubliées (les sillons y deviennent
		 *  neutres, le creusé reste : il vient du masque). */
		size_t MaxTiles = 24;
		/** Une prédiction sans réponse de l'hôte disparaît après ce délai (ms). */
		uint32_t PredictionTimeoutMs = 2000;
		/** Quarts de couche par passage, comme CleanlinessConfig::QuartersPerPass
		 *  (pour montrer tout de suite la bonne profondeur d'un passage prédit). */
		uint8_t QuartersPerPass[5] = { 4, 4, 4, 4, 4 };
	};

	struct TraceStats
	{
		size_t Tiles = 0;
		size_t Bytes = 0;
		size_t PendingStrokes = 0;
		uint64_t Stamped = 0;
		uint64_t Rejected = 0;
		uint64_t Expired = 0;
	};

	/** Ce qu'un passage prédit a trouvé sous la tête (son, vibration). */
	struct StampResult
	{
		uint32_t Texels = 0;       // texels sous l'empreinte (tuile propriétaire seulement)
		uint32_t DirtyTexels = 0;  // dont sales (ni masque ni trace), d'après cette machine
	};

	class TraceLayer
	{
	public:
		explicit TraceLayer(const TraceConfig& InConfig = TraceConfig());
		~TraceLayer();
		TraceLayer(const TraceLayer&) = delete;
		TraceLayer& operator=(const TraceLayer&) = delete;

		/** Passage du joueur local, avant l'envoi à l'hôte : visible tout de
		 *  suite. Mask (facultatif) dit ce qui était déjà propre, pour le son. */
		StampResult StampPredicted(const CleanStroke& Stroke, int64_t NowMs, const Pan::Cleanliness::CleanlinessAuthority* Mask = nullptr);

		/** Passage accepté par l'hôte (rejoué, ou appliqué sur l'hôte) : sillons
		 *  posés, prédiction du même passage levée. */
		void StampConfirmed(const CleanStroke& Stroke);

		/** L'hôte a refusé le passage : sa prédiction est retirée. */
		void Reject(CommandId Stroke);

		/** Brouillon : le passage que la tête est en train de faire et n'a pas
		 *  encore envoyé (PlayerTools::PendingStroke), creusé tout de suite pour
		 *  que le creux suive la tête à chaque trame au lieu d'arriver par bonds
		 *  de 100 ms. Remplace le brouillon précédent ; nullptr l'efface. Jamais
		 *  confirmé ni expiré : le vrai passage (StampPredicted) le remplace. */
		void SetDraft(const CleanStroke* Stroke);

		/** Retire les prédictions restées sans réponse (à appeler chaque trame). */
		void Expire(int64_t NowMs);

		/** Oublie tout (changement de carte). */
		void Clear();

		/** Valeur d'un texel (0 si la tuile n'a pas de trace). */
		uint16_t TexelAt(MaskTileId Tile, uint32_t X, uint32_t Y) const;
		uint32_t TileRevision(MaskTileId Tile) const;
		/** Texels changés depuis la révision Since (rectangle, vide si rien) ; faux : tout relire. */
		bool TileChangedSince(MaskTileId Tile, uint32_t Since, int32_t& X0, int32_t& Y0, int32_t& X1, int32_t& Y1) const;
		/** Tuiles qui ont des traces, à moins de RadiusM de Where. */
		void TilesNear(const Vec3d& Where, double RadiusM, std::vector<MaskTileId>& Out) const;
		bool GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const;
		/** Copie le rectangle (16 bits par texel, ligne par ligne). */
		bool CopyTexels(MaskTileId Tile, uint32_t X0, uint32_t Y0, uint32_t W, uint32_t H, uint16_t* Out) const;

		/** Quarts de couche retirés par un passage de cet outil (TraceConfig). */
		int QuartersPerPass(ToolId Tool) const;

		TraceStats GetStats() const;

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
	};

	// ------------------------------------------------------------------------
	// Fenêtre lue par le shader du creusé.
	// ------------------------------------------------------------------------

	/** Carré au sol, dans le plan (Origin, East, North), en repère lune-fixe. */
	struct WindowFrame
	{
		Vec3d Origin;     // coin (0, 0)
		Vec3d East;       // unitaire
		Vec3d North;      // unitaire
		double SizeM = 64.0;
		uint32_t Texels = 1600;
	};

	struct WindowStats
	{
		uint32_t Tiles = 0;
		uint32_t TouchedTexels = 0;    // R > 0
		uint32_t TracedTexels = 0;     // B != 0
		uint32_t PredictedTexels = 0;
	};

	/** Construit la fenêtre (Texels² × 4 octets) :
	 *  R = part du texel enlevée, au moins entamée (interpolée dans la tuile,
	 *      comme la fenêtre du masque d'E0-2), prédiction comprise ;
	 *  G = profondeur enlevée 0..255 (255 = couche entière), étendue d'un texel
	 *      autour des texels touchés pour que la paroi garde sa hauteur ;
	 *  B = outil (bits 0-2) + 8 si prédit + 16 × quarts par passage (1..4) ;
	 *  A = sens du dernier passage (0..255).
	 *  Garde une copie des tuiles et ne relit que celles dont la révision a
	 *  changé ; ne refait que les texels de la fenêtre qu'elles touchent. */
	class FeelWindow
	{
	public:
		FeelWindow();
		~FeelWindow();
		FeelWindow(const FeelWindow&) = delete;
		FeelWindow& operator=(const FeelWindow&) = delete;

		/** Mask ou Traces peuvent manquer (nullptr). Out garde sa taille d'un appel à l'autre. */
		WindowStats Fill(const Pan::Cleanliness::CleanlinessAuthority* Mask, const TraceLayer* Traces, const WindowFrame& Frame, std::vector<uint8_t>& Out);

		/** Boîte des texels non nuls de la dernière fenêtre (I0, J0 inclus, I1, J1 exclus). */
		int BoxI0 = 0, BoxJ0 = 0, BoxI1 = 0, BoxJ1 = 0;
		/** Rectangle réécrit par le dernier appel (à envoyer au GPU ; vide si rien
		 *  n'a changé). Fill ne refait que ce qui a changé dans les tuiles depuis
		 *  l'appel précédent, sauf si la fenêtre a bougé : on peut l'appeler à
		 *  chaque trame. */
		int DirtyI0 = 0, DirtyJ0 = 0, DirtyI1 = 0, DirtyJ1 = 0;

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
	};

	// ------------------------------------------------------------------------
	// Grains balistiques.
	// ------------------------------------------------------------------------

	struct DustConfig
	{
		double Gravity = 1.62;           // m/s², Lune (NASA NSSDC)
		size_t MaxGrains = 1500;         // au-delà, les plus anciens disparaissent
		/** Grains visibles par gramme ramassé, par outil (un grain visible = une
		 *  motte de milliers de vrais grains). Proposition. */
		double GrainsPerGram[5] = { 0.0, 60.0, 30.0, 12.0, 6.0 };
		/** Curseur du créateur « poussière soulevée plus visible » (GDD §6), 0 = réel. */
		double Visibility = 0.0;
		uint32_t Seed = 1;
	};

	/** Un grain : position(t) = P0 + V0 t + ½ G t², pour t dans [0, Life]. */
	struct DustGrain
	{
		Vec3d P0;
		Vec3d V0;
		Vec3d G;            // gravité (vers le bas local)
		double T0 = 0.0;    // instant d'émission (s)
		double Life = 0.0;  // durée du vol (s)
		float Size = 0.003f;  // m
		uint8_t Shade = 128;  // 0..255, clair = éclat
		bool bToHead = false; // aspirateur : le grain finit dans la buse
	};

	struct GrainInstance
	{
		Vec3d Position;
		Vec3d Velocity;
		float Size = 0.0f;
		uint8_t Shade = 0;
	};

	class DustSim
	{
	public:
		explicit DustSim(const DustConfig& InConfig = DustConfig());

		/** Un passage qui a ramassé DustG grammes (prédit ou confirmé). Up = normale
		 *  du sol ; NowS = horloge locale (s). Positions dans n'importe quel repère
		 *  métrique cohérent (la colle passe le repère d'Unreal en mètres). */
		void EmitForStroke(ToolId Tool, const Vec3d& From, const Vec3d& To, const Vec3d& Up, Pan::Contracts::LengthMm WidthMm, double DustG, double NowS);

		/** Retire les grains retombés. */
		void Advance(double NowS);

		/** Positions courantes des grains en vol. */
		void Evaluate(double NowS, std::vector<GrainInstance>& Out) const;

		size_t Count() const { return Grains.size(); }
		const std::vector<DustGrain>& All() const { return Grains; }
		DustConfig Config;

	private:
		uint64_t Rng = 0;
		double Uniform();
		std::vector<DustGrain> Grains;
	};

	// ------------------------------------------------------------------------
	// Son de contact, réserve, m², vibration.
	// ------------------------------------------------------------------------

	struct ContactInput
	{
		ToolId Tool = ToolId::None;
		bool bActive = false;          // action tenue et tête au sol
		uint32_t SweptTexels = 0;      // texels passés sous la tête depuis la trame précédente (StampResult)
		uint32_t DirtyTexels = 0;      // dont sales
		MassG ReserveG = 0;
		MassG ReserveCapacityG = 0;
		AreaCm2 PlayerCleanedCm2 = 0;  // total du joueur (résultats de l'hôte)
		double DtS = 0.0;
	};

	struct ContactOutput
	{
		float Dirt = 0.0f;       // 0 = propre sous la tête, 1 = sale (lissé)
		float Grit = 0.0f;       // volume de la couche « crissement granuleux » (sale)
		float Smooth = 0.0f;     // volume de la couche « frottement lisse et creux » (propre)
		float Pitch = 1.0f;      // hauteur du frottement (outil, réserve)
		int ReserveTicks = 0;    // tics à jouer cette trame
		float TickPitch = 1.0f;  // monte avec le remplissage
		bool bSquareMeter = false;  // un m² entier vient d'être franchi
		float Rumble = 0.0f;     // vibration de la manette 0..1
		float ToolDirt = 0.0f;   // salissure de la tête et des bottes (part de la réserve)
	};

	class ContactFeel
	{
	public:
		ContactOutput Update(const ContactInput& In);
		/** Grammes entre deux tics de réserve, par outil (Proposition). */
		double GramsPerTick[5] = { 1.0, 0.25, 2.0, 10.0, 25.0 };

	private:
		float DirtSmoothed = 0.0f;
		float Activity = 0.0f;
		double TickAccumG = 0.0;
		MassG LastReserveG = -1;
		AreaCm2 LastCleanedCm2 = -1;
	};

	// ------------------------------------------------------------------------
	// Outil en 3D sous le curseur (Proposition) : la tête de l'outil, à sa
	// vraie largeur, posée là où elle nettoie, pour voir la portée et la forme
	// de l'outil (demande d'Adrien après l'essai : « un objet 3D au lieu du
	// cercle de range »). Des boîtes et des cylindres, sans asset : la colle
	// les dessine avec les formes de base du moteur.
	// ------------------------------------------------------------------------

	struct ToolPart
	{
		enum class Shape : uint8_t { Box = 0, Cylinder = 1 };  // cylindre : axe AxisZ
		Shape Kind = Shape::Box;
		Vec3d Center;
		Vec3d AxisX, AxisY, AxisZ;  // unitaires, repère lune-fixe
		Vec3d HalfM;                // demi-tailles le long des axes (m)
		uint8_t R = 200, G = 200, B = 200;
	};

	struct ToolModelInput
	{
		ToolId Tool = ToolId::None;
		Pan::Contracts::LengthMm WidthMm = 0;  // largeur effective (améliorations comprises)
		Vec3d HeadPos;              // centre de la tête, au sol (ToolHead::HeadPosition)
		Vec3d Up;                   // normale du sol
		Vec3d Feet;                 // pieds du joueur (le manche part vers lui)
		bool bWorking = false;      // la tête frotte le sol (ToolHead::IsWorking)
		double MaxSpeedMps = 0.4;   // vitesse de l'outil (poils couchés à fond au-delà)
	};

	/** Pose animée de l'outil : la tête suit HeadPos, sa largeur est en travers
	 *  du mouvement (comme le passage qu'elle nettoie), les poils se couchent
	 *  vers l'arrière selon la vitesse, la tête se lève de 3 cm quand on ne
	 *  frotte pas. */
	class ToolModel
	{
	public:
		void Update(const ToolModelInput& In, double DtS);
		const std::vector<ToolPart>& Parts() const { return Out; }
		/** Direction de la largeur de la tête (unitaire), pour les tests. */
		Vec3d WidthAxis() const { return Side; }

	private:
		std::vector<ToolPart> Out;
		Vec3d Fwd{ 0.0, 0.0, 0.0 };   // axe du mouvement, lissé, au signe près
		Vec3d Side{ 0.0, 0.0, 0.0 };
		Vec3d LastPos{ 0.0, 0.0, 0.0 };
		Vec3d MoveDir{ 0.0, 0.0, 0.0 };
		bool bHasLast = false;
		double Speed = 0.0;           // m/s, lissée
		double Lift = 1.0;            // 0 posée .. 1 levée, lissée
	};
}
