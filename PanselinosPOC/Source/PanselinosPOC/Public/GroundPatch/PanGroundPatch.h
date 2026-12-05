// Pansélinos - GroundPatch (lot B)
// Génération déterministe de la géométrie fine du sol lunaire autour d'un point :
// patch carré (512 m, pas de 0,5 m par défaut) = hauteur brute fournie par
// l'appelant + bruit fractal contraint + petits cratères + blocs.
//
// C++17 pur, aucune dépendance Unreal. Voir README.md pour l'intégration.
//
// Garanties :
// - Même requête + même échantillonneur + mêmes paramètres => mêmes octets de
//   sortie et même hash, quelle que soit la machine x64, l'option /fp ou le
//   nombre de threads (voir PanFloatModel.h et PanDetMath.h).
// - Deux patchs qui se chevauchent dans la même ancre ont, sur leur zone commune
//   hors fondu de bord, exactement les mêmes hauteurs, normales, cratères et
//   blocs (sommets sur un réseau commun).
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace PanGround
{
	/** Requête : interface imposée par le lot B. */
	struct PanPatchRequest
	{
		double latDeg = 0.0;
		double lonDeg = 0.0;
		uint64_t seed = 0;     // graine globale de la partie
		double sizeM = 512.0;  // côté du patch
		double stepM = 0.5;    // pas du maillage
	};

	/** Hauteur brute (m) au-dessus de la sphère de référence (rayon moonRadiusM),
	 *  ex. SLDEM2015 ou MNT NAC. Doit être une fonction pure et déterministe ;
	 *  appelée depuis plusieurs threads si un ParallelFor est fourni. */
	using PanHeightSampler = std::function<double(double latDeg, double lonDeg)>;

	/** Multiplicateur de densité (>= 0) à une position, ex. selon l'âge géologique
	 *  de l'unité (GDD §2.5.2 : « mers = moins de cratères ») ou les points
	 *  d'intérêt. Fonction pure et déterministe, comme l'échantillonneur. */
	using PanDensitySampler = std::function<double(double latDeg, double lonDeg)>;

	/** Optionnel : exécute Task(0..NumTasks-1), dans n'importe quel ordre et sur
	 *  n'importe quels threads (ex. ParallelFor d'Unreal). Le résultat ne dépend pas
	 *  du découpage. */
	using PanParallelFor = std::function<void(int NumTasks, const std::function<void(int TaskIndex)>& Task)>;

	struct PanVec3f
	{
		float x = 0.f, y = 0.f, z = 0.f;
	};

	/** Cratère procédural qui touche le patch. Position dans le repère du patch. */
	struct Crater
	{
		PanVec3f pos;            // centre ; z = hauteur brute au centre
		float radiusM = 0.f;     // rayon au sommet du rempart (D/2)
		float depthM = 0.f;      // profondeur sous le niveau d'origine
		float rimHeightM = 0.f;  // hauteur du rempart
		float degradation = 0.f; // 0 = frais, 1 = presque effacé
		uint64_t id = 0;         // identifiant global stable
	};

	/** Bloc (≥ rockMinDiameterM, destiné aux collisions). Position dans le repère du patch. */
	struct Rock
	{
		PanVec3f pos;        // point de pose : (x, y) du centre, z = sol du patch à cet endroit
		float radiusM = 0.f;
		uint64_t seed = 0;   // graine stable pour choisir l'asset, la rotation, l'échelle
	};

	/** Repère du patch (PROPOSITION, complète l'interface imposée).
	 *  Sommet (i, j) en coordonnées lune-fixes (m) :
	 *    origin + ((i - n/2) * stepM) * east + ((j - n/2) * stepM) * north + heightsM[j*n+i] * up
	 *  east/north/up sont ceux du centre de l'ancre (cellule cube-sphère), pas du
	 *  centre du patch : c'est ce qui permet à deux patchs voisins de partager
	 *  exactement les mêmes sommets. Écart d'orientation avec la verticale locale
	 *  du centre du patch : < 0,15°. */
	struct PanPatchFrame
	{
		double origin[3] = { 0, 0, 0 };
		double east[3] = { 1, 0, 0 };
		double north[3] = { 0, 1, 0 };
		double up[3] = { 0, 0, 1 };
		uint64_t anchorCellId = 0;
		double anchorRefHeightM = 0.0; // altitude du plan de référence de l'ancre
		int64_t latticeI0 = 0;         // indice du sommet (0, 0) dans le réseau de l'ancre
		int64_t latticeJ0 = 0;
		double stepM = 0.5;
	};

	struct PanPatchStats
	{
		double totalMs = 0.0;
		double coarseMs = 0.0;
		double interpMs = 0.0;
		double cratersMs = 0.0;
		double finalizeMs = 0.0;
		double rocksMs = 0.0;
		int samplerCalls = 0;
		int craterCandidates = 0;
		int featureCells = 0;
		double craterMeanCompensationM = 0.0;
	};

	/** Résultat : champs imposés par le lot B, puis extensions. */
	struct PanPatchResult
	{
		int n = 0;                       // sommets par côté (sizeM/stepM + 1)
		std::vector<float> heightsM;     // n*n, ligne j (nord) * n + i (est), relatives au plan de l'ancre
		std::vector<float> normals;      // n*n*3 (x est, y nord, z haut), unitaires
		std::vector<Crater> craters;
		std::vector<Rock> rocks;
		uint64_t hash = 0;               // empreinte de tout le résultat

		PanPatchFrame frame;
		bool valid = false;
		std::string error;
		PanPatchStats stats;
	};

	/** Disque où aucun cratère (rempart compris) ni bloc procédural ne doit
	 *  toucher (PROPOSITION du lot E0-8 : objets patrimoniaux). dir : direction
	 *  unitaire lune-fixe du centre ; radiusM : rayon sur la sphère. */
	struct PanExclusionDisc
	{
		double dir[3] = { 1.0, 0.0, 0.0 };
		double radiusM = 0.0;
	};

	/** Réglages. Les valeurs par défaut sont des PROPOSITIONS (voir README).
	 *  Tous les joueurs d'une partie doivent utiliser les mêmes. */
	struct PanGroundParams
	{
		double moonRadiusM = 1737400.0;   // sphère de référence (SLDEM / LOLA)

		int anchorLevel = 9;              // ancres ~5,3 km : réseau de sommets partagé
		int featureLevel = 14;            // cellules ~167 m : graines des cratères et blocs

		double rawStepM = 2.0;            // pas d'échantillonnage de la hauteur brute (multiple de stepM)
		int columnIterations = 1;         // corrections de la colonne verticale (1 => erreur < 1 mm)
		double edgeFadeM = 32.0;          // fondu vers la hauteur brute au bord

		// Bruit fractal contraint (GDD §2.5.1 : de 59 m à 5 m).
		int noiseOctaves = 4;
		double noiseBaseWavelengthM = 48.0;
		double noiseAmplitudeM = 1.2;     // amplitude de la 1re octave
		double noiseGain = 0.55;          // rapport d'amplitude entre octaves (~2^-0.86)

		// Petits cratères (GDD §2.5.2). N(>D) = K * D^-2 par m².
		double craterMinDiameterM = 1.0;
		double craterMaxDiameterM = 120.0; // GDD : 60 m ; 120 m décidé le 2026-12-05 (v2) pour avoir quelques grands cratères
		double craterDensityK = 0.0336;   // Minton et al. 2019 : N(>r) = 0,0084 r^-2
		double craterDensityScale = 1.0;  // réglage du créateur de partie (identique pour tous)
		PanDensitySampler craterDensityAt; // optionnel : modulation locale (centre de cellule de semis)
		double freshDepthRatio = 0.20;    // d/D frais
		double oldDepthRatio = 0.01;      // d/D le plus usé
		double freshRimRatio = 0.036;     // hauteur du rempart / D (Pike 1977)
		// Formes v2 (PROPOSITION, réglées à l'œil) : rompre l'effet « ronds parfaits ».
		double craterAgeExponent = 0.4;        // dégradation = U^0,4 : ~18 % de cratères plus frais que 0,5, 2 % plus frais que 0,2
		double craterRimIrregularity = 0.14;   // bruit angulaire du rayon (harmoniques 1 à 6)
		double craterRimHeightVariation = 1.0; // variation de la hauteur du rempart selon la direction
		double craterEllipticity = 0.12;       // ellipticité max des cratères ordinaires
		double craterObliqueFraction = 0.05;   // part d'impacts rasants
		double craterObliqueEllipticity = 0.35;
		double craterEjectaAsymmetry = 0.6;    // éjectas plus épais d'un côté (0 = symétrique)
		double craterDepthJitter = 0.25;       // profondeur x (1 +/- 0,25)
		double craterRimJitter = 0.4;          // hauteur du rempart x (1 +/- 0,4)
		double craterOverprint = 0.8;          // part du relief ancien effacée au fond d'un cratère frais
		double craterMaxWallSlope = 0.75;      // pente max de la paroi interne (~37°, pente de repos)
		bool compensateCraterMean = true; // garde la moyenne locale = donnée réelle (suit craterDensityAt)

		// Blocs (GDD §2.5.3). Fond : N(>D) = K * D^-gamma par m².
		double rockMinDiameterM = 0.30;
		double rockMaxDiameterM = 4.0;
		double rockDensityK = 3.7e-5;
		double rockExponent = 2.11;
		double rockDensityScale = 1.0;
		PanDensitySampler rockDensityAt;   // optionnel : modulation locale des blocs de fond
		// Champs de blocs autour des cratères frais.
		double blockyCraterMinDiameterM = 30.0;
		double blockyCraterMaxDegradation = 0.15;
		double ejectaBlocksAt10m = 12.0;  // nb de blocs pour D = 10 m (x (D/10)^2)
		double ejectaMaxRangeRadii = 3.0;

		// PROPOSITION E0-8 : disques d'exclusion (vide = comportement et hash inchangés).
		// Un cratère dont le rempart borné, ou un bloc dont le disque, touche un disque
		// n'est pas posé ; les tirages aléatoires restent dans le même ordre.
		std::vector<PanExclusionDisc> exclusions;
	};

	/** Génère un patch. Thread-safe (aucun état global). */
	PanPatchResult BuildGroundPatch(const PanPatchRequest& Request,
		const PanHeightSampler& Sampler,
		const PanGroundParams& Params = PanGroundParams(),
		const PanParallelFor& ParallelFor = nullptr);

	/** Hash des hauteurs et normales sur un rectangle du réseau de l'ancre
	 *  (indices inclusifs). Sert à vérifier que deux patchs se raccordent.
	 *  Renvoie 0 si le rectangle sort du patch. */
	uint64_t HashLatticeRegion(const PanPatchResult& Result, int64_t I0, int64_t J0, int64_t I1, int64_t J1);
}
