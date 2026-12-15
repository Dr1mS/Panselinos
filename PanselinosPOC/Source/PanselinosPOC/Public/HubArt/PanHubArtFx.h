// Pansélinos - Art et son du hub de l'ère 0 (lot E0-21)
// Effets visuels du hub, calculés hors moteur : décollage des fusées (flamme,
// panache éclairé, traînée, éjectas, auréole de souffle), pas de tir (érecteur,
// jauge, feux du compte à rebours, dégazage), trémie et convoyeur, éclat sur la
// Terre à la livraison, descente des capsules de la station Albédo.
//
// Critère d'Adrien pour le hub : « rendre ce monde vivant par notre passage ».
// Le décollage doit être très visuel, mais réaliste en base (GDD §1.2, pilier 5 ;
// §6, réalisme sobre fidèle aux photos Apollo). Choix du lot :
// - Vide : aucune volute, aucune fumée qui stagne. Les éjectas filent en nappe
//   rasante et retombent en paraboles (réel : films des modules lunaires
//   d'Apollo). Le panache s'étale très large et ne se voit que là où le Soleil
//   l'éclaire. La nuit, la fusée sort de l'ombre quelques kilomètres plus haut,
//   quand le Soleil la rattrape (calcul ci-dessous, réel).
// - Le souffle laisse une auréole claire autour du pas de tir, qui grandit avec
//   les décollages : LRO a photographié de telles « blast zones » plus claires
//   autour des sites d'atterrissage (réel). C'est la trace durable de l'équipe.
// - La traînée qui persiste et l'éclat sur la Terre sont des écarts au réel :
//   le premier est un curseur du créateur (RealismSliders::Trail, 0 = réel),
//   le second est demandé par le plan du hub.
//
// Tout se calcule en fonction du temps (fonctions pures d'un état de départ) :
// rejouable, sans accumulation, identique d'une machine à l'autre à la graine
// près. Les données de jeu viennent des lots E0-16 (fusée et silo : PadView,
// fusee_pleine, fusee_decolle, fusee_livree) et E0-18 (capsules) ; ce module
// n'en dépend pas : la colle recopie les quelques champs utiles dans les
// structures d'entrée ci-dessous (voir tools/hubart/INTEGRATION.md).
//
// Repère : local au hub, en mètres. X = est, Y = nord, Z = haut. La colle le
// raccorde au plan tangent du QG (même repère qu'E0-18, en m au lieu de cm).
// Temps : secondes locales (double), même horloge pour toutes les entrées.
//
// C++17 pur, sans Unreal.
#pragma once

#include "HubArt/PanHubArtSettings.h"

#include <cstdint>
#include <vector>

namespace Pan::HubArt
{
	struct V3
	{
		double X = 0.0;
		double Y = 0.0;
		double Z = 0.0;
	};

	inline V3 operator+(const V3& A, const V3& B) { return { A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
	inline V3 operator-(const V3& A, const V3& B) { return { A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
	inline V3 operator*(const V3& A, double S) { return { A.X * S, A.Y * S, A.Z * S }; }
	double Dot(const V3& A, const V3& B);
	double Length(const V3& A);
	V3 Normalize(const V3& A, const V3& Fallback = { 0.0, 0.0, 1.0 });

	/** Rayon moyen de la Lune (m), pour l'horizon vu d'en haut. Réel (NSSDC). */
	constexpr double kMoonRadiusM = 1737400.0;

	/** Vrai si un point à AltitudeM au-dessus du sol voit le Soleil, élevé de
	 *  SunElevationDeg au-dessus de l'horizon du lieu (négatif la nuit). Sans
	 *  relief : l'horizon s'abaisse de acos(R / (R + h)). Réel. */
	bool IsSunlit(double SunElevationDeg, double AltitudeM);

	/** Altitude (m) où un objet sort de l'ombre (0 si le Soleil est levé). */
	double SunlitAltitude(double SunElevationDeg);

	// ------------------------------------------------------------------
	// Sprites : ce que la colle dessine (grains, traînée, dégazage).
	// ------------------------------------------------------------------

	enum class SpriteKind : uint8_t
	{
		Grain = 0,      // éjecta ou grain versé : gris régolithe, éclairé par le Soleil
		Trail = 1,      // échantillon de panache éclairé laissé par la fusée
		Vent = 2,       // dégazage d'ergols au compte à rebours (cristaux qui s'évaporent)
		Packet = 3,     // paquet de poussière sur le convoyeur
	};

	struct Sprite
	{
		SpriteKind Kind = SpriteKind::Grain;
		V3 Pos;
		V3 Vel;              // pour étirer le sprite dans le sens du mouvement
		double RadiusM = 0.05;
		double Alpha = 1.0;  // 0..1
		bool bSunlit = true; // faux : dans l'ombre (la colle ne garde que la lueur du moteur)
	};

	// ------------------------------------------------------------------
	// Fusée : décollage, vol vers la Terre, éclat à la livraison.
	// ------------------------------------------------------------------

	struct LaunchInput
	{
		uint32_t Rocket = 0;        // KeyToId de la clé (PadView::Rocket d'E0-16)
		uint32_t Flight = 0;        // numéro de vol (Flight::Number d'E0-16), graine des effets
		V3 Pad;                     // centre du pas de tir
		double IgnitionS = 0.0;     // heure de « fusee_decolle » : allumage
		double ArrivalS = 90.0;     // heure de « fusee_livree » prévue (Flight::ArrivalMs)
		V3 EarthDir = { 0.0, 0.0, 1.0 };  // direction de la Terre (unitaire), PanSky::GetEarthDirection
		bool bEarthAboveHorizon = true;
		double SunElevationDeg = 30.0;    // négatif la nuit
		double Dirt = 1.0;          // saleté de l'anneau autour de la dalle (0 propre .. 1 vierge), masque E0-1
	};

	struct RocketState
	{
		bool bStarted = false;      // allumage passé
		bool bLifted = false;       // la fusée a quitté la dalle
		bool bVisible = false;      // encore à dessiner (maillage près, point lumineux loin)
		V3 Pos;                     // base de la fusée (sortie de tuyère)
		V3 Axis = { 0.0, 0.0, 1.0 };  // vers le nez
		V3 Vel;
		double AltitudeM = 0.0;
		double Throttle = 0.0;      // 0..1
		double NozzleGlow = 0.0;    // rougeoiement de la tuyère, 0..1
		double CoreLengthM = 0.0;   // cœur de flamme bleu pâle
		double CoreRadiusM = 0.0;
		double PlumeLengthM = 0.0;  // panache éclairé (cône très ouvert)
		double PlumeHalfAngleDeg = 0.0;
		double PlumeAlpha = 0.0;
		bool bSunlit = true;
		double PointBrightness = 0.0;  // point lumineux vu de loin, 0..1
	};

	class RocketShow
	{
	public:
		RocketShow(const LaunchInput& In, const RocketLook& Look, const HubArtSettings& Settings, const RealismSliders& Sliders);

		RocketState StateAt(double T) const;
		/** Échantillons de traînée vivants à T (ajoutés à Out). */
		void TrailAt(double T, std::vector<Sprite>& Out) const;
		/** Heure où le jet cesse d'arracher le sol (fin des éjectas). */
		double ImpingeEndS() const { return ImpingeEnd; }
		/** Fini : livraison passée et éclat éteint. */
		bool IsFinished(double T) const;
		/** Direction visée (unitaire) : la Terre, ou une élévation minimale vers son azimut. */
		const V3& TargetDir() const { return Target; }
		const LaunchInput& Input() const { return In; }
		const RocketLook& Look() const { return L; }

	private:
		double ThrottleAt(double Tl) const;   // Tl : secondes depuis l'allumage
		void SampleKinematics(double Tl, V3& OutPos, V3& OutVel) const;
		double TrailLife() const;

		LaunchInput In;
		RocketLook L;
		FlightLook F;
		PlumeLook P;
		EarthFlashLook E;
		double MinPoint = 0.06;
		double TrailSlider = 1.0;
		V3 Target;
		double ImpingeEnd = 0.0;
		std::vector<V3> TablePos;  // pas F.TableStepS depuis la fin du maintien, jusqu'à l'extinction
		std::vector<V3> TableVel;
	};

	/** Éclat sur le disque de la Terre à la livraison (plan du hub ; écart au réel). */
	struct EarthFlashState
	{
		bool bActive = false;
		double Intensity = 0.0;  // 0..1, multiplié par l'éclat de la fusée
		double OffsetRight = 0.0;  // position sur le disque, en rayons apparents de la Terre
		double OffsetUp = 0.0;     // (repère écran autour de la direction de la Terre)
		double SizeRadii = 0.0;    // rayon de l'éclat, en rayons de la Terre
		double RingRadii = 0.0;    // anneau qui s'étend
		double RingAlpha = 0.0;
	};

	EarthFlashState EarthFlashAt(double T, double ArrivalS, uint32_t Flight, double Glow, const EarthFlashLook& Look);

	// ------------------------------------------------------------------
	// Souffle au sol : éjectas balistiques et auréole durable.
	// ------------------------------------------------------------------

	struct BlastInput
	{
		V3 Center;
		double StartS = 0.0;        // le jet commence à arracher
		double EndS = 1.0;          // il cesse (fusée trop haute, ou capsule posée)
		double InnerRadiusM = 6.0;  // dalle frittée : pas de poussière dessous
		double NozzleDiameterM = 1.0;
		double Strength = 1.0;      // saleté × éclat, 0..1
		uint32_t Grains = 500;
		uint32_t Seed = 1;
		double SunElevationDeg = 30.0;
	};

	class BlastSpray
	{
	public:
		BlastSpray(const BlastInput& In, const BlastLook& Look, const RealismSliders& Sliders);
		void GrainsAt(double T, std::vector<Sprite>& Out) const;
		/** Dernier grain retombé. */
		double EndS() const { return LastLanding; }
		size_t NumGrains() const { return Grains.size(); }
		/** Portée maximale d'un grain (m depuis le centre). */
		double MaxRangeM() const { return MaxRange; }

	private:
		struct Grain
		{
			double EmitS;
			double Cos, Sin;  // azimut
			double R0;
			double Vh, Vz;    // vitesses horizontale et verticale
			double Size;
			double Flight;    // durée de vol
		};
		BlastInput In;
		double G = 1.62;
		double Spread = 0.02;
		std::vector<Grain> Grains;
		double LastLanding = 0.0;
		double MaxRange = 0.0;
	};

	/** Auréole claire laissée autour du pas de tir (décal au sol). */
	struct HaloState
	{
		double RadiusM = 0.0;
		double Strength = 0.0;  // 0 : rien ; 1 : aussi clair qu'un sol nettoyé
	};

	/** Force du souffle selon la saleté autour de la dalle (0 propre .. 1 vierge).
	 *  Un sol nettoyé n'a plus sa couche de poussière, mais le jet y arrache
	 *  encore des fines : jamais zéro (Proposition : 35 %). */
	double BlastStrength(double Dirt);

	/** Après Launches décollages, avec la plus grosse fusée de BiggestLook. */
	HaloState BlastHalo(uint32_t Launches, const RocketLook& BiggestLook, const BlastLook& Look);

	// ------------------------------------------------------------------
	// Pas de tir : phases d'E0-16 -> érecteur, jauge, feux, dégazage.
	// ------------------------------------------------------------------

	enum class PadPhaseIn : uint8_t
	{
		Preparing = 0,  // = Launch::PadPhase d'E0-16
		Loading = 1,
		Countdown = 2,
	};

	struct PadInput
	{
		PadPhaseIn Phase = PadPhaseIn::Preparing;
		double PhaseStartS = 0.0;
		double PhaseEndS = -1.0;  // < 0 : inconnue (remplissage)
		double NowS = 0.0;
		double Loaded = 0.0;      // LoadedG / PayloadG, 0..1
		uint32_t Rocket = 0;
		uint32_t Seed = 1;        // FlightsLaunched + 1 : graine du dégazage
	};

	struct PadVisual
	{
		double ErectorDeg = 90.0;   // 0 = fusée couchée sur l'érecteur, 90 = dressée
		bool bRocketOnPad = true;
		double Gauge = 0.0;         // bande de jauge sur la coque, 0..1
		double Lights = 0.0;        // feux ambrés du pas de tir, 0..1
		double CountdownLeftS = -1.0;
		bool bVenting = false;
	};

	/** Évalue le pas de tir ; ajoute les sprites de dégazage à Vent (peut être nul). */
	PadVisual EvaluatePad(const PadInput& In, const RocketLook& Look, const PadLook& Pad, const V3& PadCenter, std::vector<Sprite>* Vent);

	// ------------------------------------------------------------------
	// Trémie et convoyeur.
	// ------------------------------------------------------------------

	struct PourInput
	{
		V3 From;          // sortie de la réserve, dans le dos du joueur
		V3 To;            // gueule de la trémie
		double StartS = 0.0;
		double MassG = 0.0;
		uint32_t Seed = 1;
	};

	class HopperPour
	{
	public:
		HopperPour(const PourInput& In, const HopperLook& Look);
		void GrainsAt(double T, std::vector<Sprite>& Out) const;
		double EndS() const { return End; }
		size_t NumGrains() const { return Grains.size(); }

	private:
		struct Grain
		{
			double EmitS;
			double Flight;
			V3 V0;
			V3 Start;
			double Size;
		};
		std::vector<Grain> Grains;
		double End = 0.0;
	};

	/** Paquets sur le convoyeur (polyligne Path) après TravelM mètres de tapis. */
	void ConveyorPackets(double TravelM, const std::vector<V3>& Path, const HopperLook& Look, std::vector<Sprite>& Out);

	// ------------------------------------------------------------------
	// Capsule de la station Albédo (E0-18 : capsule_descend, capsule_posee).
	// ------------------------------------------------------------------

	struct CapsuleInput
	{
		V3 Pad;                 // centre de l'aire
		double StartS = 0.0;    // capsule_descend reçu
		double LandS = 20.0;    // Value de capsule_descend (heure d'atterrissage)
		double AltitudeM = 3000.0;  // E0-18 : descente.altitude_m
		uint32_t Seed = 1;
		double SunElevationDeg = 30.0;
	};

	struct CapsuleState
	{
		bool bVisible = false;
		bool bLanded = false;
		V3 Pos;
		double Retro = 0.0;          // rétrofusée, 0..1
		double FlameLengthM = 0.0;
		bool bSunlit = true;
	};

	CapsuleState CapsuleAt(double T, const CapsuleInput& In, const CapsuleLook& Look);
	/** Souffle de la capsule à l'atterrissage (même modèle que les fusées). */
	BlastInput CapsuleBlast(const CapsuleInput& In, const CapsuleLook& Look);
}
