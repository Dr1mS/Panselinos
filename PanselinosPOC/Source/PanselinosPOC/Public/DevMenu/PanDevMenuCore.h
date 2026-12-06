// Pansélinos - Menu de test (lot E0-13, PROPOSITION : rien de tout cela n'est dans le GDD)
//
// Cœur C++17 pur du menu de débogage : commandes qui passent par l'hôte, et
// petits calculs sans moteur (soleil, points de téléportation, aperçu des outils
// de l'ère 1). La colle Unreal (UPanDevMenuSubsystem, APanDevMenuRelay,
// SPanDevMenu) n'est compilée que hors Shipping ; ce cœur ne fait rien tout seul.
//
// Règle du lot : le menu ne contourne aucune Vérité. Tout ce qui change l'état
// partagé de la partie passe par l'hôte et par les cœurs des lots, avec leurs
// propres règles :
// - Crédits Albédo : une vente de poussière brute émise par l'hôte
//   (TxKind::Sale par SubmitAsHost) ; Points de Certification : une
//   certification de l'hôte (CertifyCleanedArea) ; Dossiers Patrimoine : des
//   scans (TxKind::Scan). Les enregistrements entrent au registre de E0-4, et la
//   coop (E0-10) les envoie à tous les joueurs dans l'ordre, comme un achat.
// - Achats : de vrais achats de la Matrice (prérequis d'abord), les fonds
//   manquants étant ajoutés comme ci-dessus.
// - Réserves : celles de l'hôte des outils (E0-3), qui font foi.
// - Sol : les tuiles du masque (E0-1) remises à neuf sur l'hôte.
//
// C++17 pur, sans exception ni RTTI, entiers pour tout ce qui touche à l'état.
#pragma once

#include "Contracts/PanContracts.h"

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::Economy { class EconomyAuthority; }
namespace Pan::CleaningTools { class ToolHost; class ToolCatalog; }
namespace Pan::Cleanliness { class CleanlinessAuthority; }

namespace Pan::DevMenu
{
	using namespace Pan::Contracts;

	/** Version du format des commandes (hôte et joueurs doivent avoir la même). */
	constexpr uint8_t kWireVersion = 1;

	// ------------------------------------------------------------------------
	// Commandes envoyées à l'hôte
	// ------------------------------------------------------------------------

	/** Valeurs stables (elles passent sur le réseau). */
	enum class CommandKind : uint8_t
	{
		None = 0,
		GrantCredits = 1,        // A = Crédits Albédo voulus (au moins)
		GrantCertification = 2,  // A = Points de Certification voulus
		GrantHeritage = 3,       // A = Dossiers Patrimoine voulus (scans d'objets non scannés)
		BuyNode = 4,             // A = MatrixNodeId ; prérequis achetés d'abord, fonds complétés
		BuyAll = 5,              // A = 1 : machines comprises (l'autolaveuse termine la slice)
		UnlockTool = 6,          // A = ToolId : achète le nœud qui le débloque
		FillReserves = 7,        // remplit la réserve de chaque joueur (capacité de l'outil en main)
		EmptyReserves = 8,       // vide les réserves sans rien vendre
		SetEndlessReserve = 9,   // A = 0 / 1 : l'hôte vend la réserve de chacun à mesure
		SetKeepFunds = 10,       // A = 0 / 1 : Crédits et Points jamais sous un plancher
		SetToolOverride = 11,    // A = ToolId porteur, B = largeur mm, C = vitesse mm/s ; B = C = 0 : retirer
		ResetMaskNear = 12,      // Where = point lune-fixe (m), A = rayon (m) : tuiles remises à neuf
	};

	constexpr int kNumCommandKinds = 13;

	struct Command
	{
		CommandKind Kind = CommandKind::None;
		int64_t A = 0;
		int64_t B = 0;
		int64_t C = 0;
		Vec3d Where;
	};

	enum class ResultStatus : uint8_t
	{
		Ok = 0,
		Partial = 1,      // fait en partie (ex. plus d'objet à scanner)
		Refused = 2,      // valeur hors bornes, cible inconnue
		Malformed = 3,    // paquet illisible ou d'une autre version
		Unavailable = 4,  // cœur absent sur cette machine (économie, masque...)
	};

	/** Réponse de l'hôte, à afficher telle quelle dans le menu. */
	struct Result
	{
		CommandKind Kind = CommandKind::None;
		ResultStatus Status = ResultStatus::Ok;
		int64_t Count = 0;        // transactions, tuiles ou réserves touchées
		std::string Message;      // français, une ligne
	};

	/** Bornes (Proposition) : assez pour tout acheter cent fois, pas assez pour
	 *  déborder un entier dans l'économie. */
	constexpr Amount kMaxGrant = 100000000;
	constexpr double kMaxResetRadiusM = 100.0;
	constexpr LengthMm kMaxOverrideWidthMm = 12000;      // moissonneuse (ère 2), 12 m
	constexpr SpeedMmPerS kMaxOverrideSpeedMmPerS = 8000;

	/** Paquet : version, nature, A, B, C (entiers signés à longueur variable), Where (3 doubles IEEE). */
	std::vector<uint8_t> EncodeCommand(const Command& In);
	bool DecodeCommand(const uint8_t* Data, size_t Size, Command& Out);
	std::vector<uint8_t> EncodeResult(const Result& In);
	bool DecodeResult(const uint8_t* Data, size_t Size, Result& Out);

	/** Vérifie les bornes ; faux (et un message) si la commande doit être refusée. */
	bool ValidateCommand(const Command& In, std::string& OutWhy);

	/** Nom stable d'une commande, pour les journaux (« credits », « matrice »...). */
	const char* CommandName(CommandKind Kind);

	// ------------------------------------------------------------------------
	// Aperçu des outils de l'ère 1 (GDD §3.4.1)
	// ------------------------------------------------------------------------

	/** Un outil des ères suivantes simulé par un outil de l'ère 0 dont la largeur
	 *  et la vitesse de tête sont remplacées. Aperçu du débit et du masque
	 *  seulement : ni conduite, ni véhicule (ils n'existent pas encore). */
	struct ToolPreset
	{
		const char* Key;
		const char* Label;
		ToolId Carrier;
		LengthMm WidthMm;
		SpeedMmPerS HeadSpeedMmPerS;
		int Era;
	};

	inline constexpr ToolPreset kToolPresets[] = {
		{ "autolaveuse", "Autolaveuse à conducteur, 1,5 m × 2 m/s (ère 1)", ToolId::BackpackVacuum, 1500, 2000, 1 },
		{ "rover_balayeur", "Rover-balayeur, 3 m × 4 m/s (ère 1)", ToolId::BackpackVacuum, 3000, 4000, 1 },
	};
	constexpr int kNumToolPresets = 2;

	struct ToolOverride
	{
		ToolId Tool = ToolId::None;
		LengthMm WidthMm = 0;
		SpeedMmPerS HeadSpeedMmPerS = 0;
	};

	/** Multiplicateurs qui donnent la largeur et la vitesse voulues à partir de
	 *  la spécification de base (exacts quand la cible est un multiple entier
	 *  d'un millième de la base, ce qui est le cas des préréglages). La capacité
	 *  de réserve garde le multiplicateur donné. */
	ToolModifiers ModifiersFor(const ToolSpec& Base, LengthMm WidthMm, SpeedMmPerS SpeedMmPerSecond, Permil ReserveCapacity);

	/** Applique les surcharges à un catalogue (hôte ou joueur). À rappeler après
	 *  chaque ToolCatalog::Sync, qui remet les multiplicateurs de la Matrice. */
	void ApplyOverrides(Pan::CleaningTools::ToolCatalog& Catalog, const std::vector<ToolOverride>& Overrides);

	// ------------------------------------------------------------------------
	// L'hôte : exécute les commandes sur les cœurs des autres lots
	// ------------------------------------------------------------------------

	struct HostCores
	{
		Pan::Economy::EconomyAuthority* Economy = nullptr;       // la Vérité (obligatoire pour l'économie)
		Pan::CleaningTools::ToolHost* Tools = nullptr;           // réserves qui font foi
		Pan::Cleanliness::CleanlinessAuthority* Mask = nullptr;  // masque de l'hôte (facultatif)
		std::vector<HeritageObjectId> HeritageObjects;           // objets scannables (E0-8)
		PlayerId MaxPlayerId = 64;                               // identifiants de la coop parcourus : 1..MaxPlayerId
	};

	/** Planchers de « fonds à volonté » (Proposition). */
	constexpr Amount kKeepCreditsFloor = 1000000;
	constexpr Amount kKeepCertificationFloor = 10000;

	class DevHost
	{
	public:
		explicit DevHost(const HostCores& InCores);

		/** Exécute une commande déjà décodée, au nom de l'hôte. */
		Result Execute(const Command& In, GameTimeMs Now);

		/** À chaque trame, sur l'hôte : réserves vendues à mesure, planchers des
		 *  fonds, surcharges d'outil remises sur le catalogue de l'hôte. Renvoie
		 *  le nombre de transactions soumises. */
		int Tick(GameTimeMs Now);

		bool IsEndlessReserve() const { return bEndlessReserve; }
		bool IsKeepFunds() const { return bKeepFunds; }
		const std::vector<ToolOverride>& Overrides() const { return OverrideList; }
		/** Transactions soumises par le menu depuis le début (journal, télémétrie). */
		uint64_t TransactionsSubmitted() const { return TxCount; }

		/** Remplace les cœurs (le monde Unreal les crée après le sous-système). */
		void SetCores(const HostCores& InCores) { Cores = InCores; }
		const HostCores& GetCores() const { return Cores; }

	private:
		HostCores Cores;
		bool bEndlessReserve = false;
		bool bKeepFunds = false;
		std::vector<ToolOverride> OverrideList;
		uint64_t TxCount = 0;
		uint32_t SyntheticScan = 0;

		Amount GrantCredits(Amount Wanted, GameTimeMs Now, bool& bOk);
		Amount GrantCertification(Amount Wanted, GameTimeMs Now, bool& bOk);
		Amount GrantHeritage(Amount Wanted, GameTimeMs Now);
		/** Fonds manquants pour ce nœud ajoutés ; faux s'il en manque encore (Dossiers épuisés). */
		bool FundFor(MatrixNodeId Node, GameTimeMs Now);
		/** Achète Node et ses prérequis manquants. Renvoie le nombre d'achats, -1 en cas d'échec. */
		int BuyWithPrerequisites(MatrixNodeId Node, GameTimeMs Now, std::string& OutWhy, int Depth = 0);
		int ResetMask(const Vec3d& Where, double RadiusM);
	};

	// ------------------------------------------------------------------------
	// Soleil : heure lunaire locale (Proposition)
	// ------------------------------------------------------------------------

	/** Jour synodique lunaire, en secondes. */
	constexpr double kSynodicDayS = 29.530589 * 86400.0;

	struct SunAngles
	{
		double AzimuthDeg = 90.0;    // depuis le nord, vers l'est (convention de APanWorldSetup)
		double ElevationDeg = 0.0;
	};

	/** Heure lunaire locale (0 à 24 ; 6 = lever, 12 = midi, 18 = coucher) en
	 *  azimut et hauteur, à la latitude donnée. Déclinaison du Soleil vue de la
	 *  Lune : ±1,54° au plus, 0 par défaut. */
	SunAngles SunForLunarHour(double Hour, double LatitudeDeg, double DeclinationDeg = 0.0);

	/** Heure du matin où le Soleil est à cette hauteur (inverse, déclinaison 0). */
	double MorningHourForElevation(double ElevationDeg, double LatitudeDeg);

	/** Avance l'heure lunaire de DtS secondes réelles avec une compression du
	 *  temps (GDD §2.6 : ×60 par défaut, cycle complet en ~11,8 h). Résultat dans [0, 24). */
	double AdvanceLunarHour(double Hour, double DtS, double Compression);

	// ------------------------------------------------------------------------
	// Points de téléportation
	// ------------------------------------------------------------------------

	struct GeoPoint
	{
		double LatDeg = 0.0;
		double LonDeg = 0.0;
	};

	/** Point décalé de EastM vers l'est et NorthM vers le nord sur la sphère de
	 *  référence (exact à quelques mm près sur quelques km). */
	GeoPoint OffsetEastNorth(const GeoPoint& From, double EastM, double NorthM, double RadiusM = kMoonRadiusM);

	/** Distance au sol entre deux points (m, grand cercle sur la sphère de référence). */
	double GroundDistanceM(const GeoPoint& A, const GeoPoint& B, double RadiusM = kMoonRadiusM);

	/** Latitude et longitude d'un point lune-fixe. */
	GeoPoint ToGeo(const Vec3d& MoonFixed);

	struct NamedPoint
	{
		std::string Key;
		std::string Label;
		GeoPoint Where;
	};

	/** Points fixes (Proposition) autour de l'étage de descente d'Apollo 11 et du
	 *  point de départ des joueurs. Les dépôts et les objets patrimoniaux
	 *  s'ajoutent dans la colle, depuis les acteurs de la carte. */
	std::vector<NamedPoint> FixedTeleportPoints(const GeoPoint& LunarModule, const GeoPoint& Start);
}
