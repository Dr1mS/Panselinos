// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
//
// Première tranche du simulateur hors moteur du GDD (§7.2, gate P2) : des bots
// jouent l'ère 0 de la brosse à dents jusqu'à l'achat de l'autolaveuse, à pas de
// temps fixe et en entiers seulement (même résultat sur chaque compilateur).
//
// Modèle (Proposition, rien de tout cela n'est dans le GDD) :
// - un bot nettoie à la largeur de son outil × la plus petite de deux vitesses :
//   celle de la tête (Data/Balance/ere0.json, multiplicateurs de la Matrice ;
//   la tête nettoie en pleine largeur jusqu'à cette vitesse, décision du
//   15 décembre 2026) et l'allure du bot en nettoyant (profils.json) ; le tout
//   multiplié par son efficacité (recouvrement des passages, demi-tours, cailloux) ;
// - la poussière remplit sa réserve ; réserve pleine, l'outil cesse de ramasser
//   et le bot marche au dépôt, vend (Crédits = grammes × prix), achète dans la
//   Matrice selon sa politique, prend le meilleur outil débloqué et retourne au
//   front ;
// - le front est le bord d'un disque nettoyé centré sur le dépôt : distance =
//   écart de départ + rayon du disque de la surface nettoyée par l'équipe ;
// - l'hôte certifie la surface nettoyée toutes les 10 s (Points de Certification) ;
// - un joueur de l'équipe va scanner Apollo 11 (premier Dossier Patrimoine).
//
// Hub de l'ère 0 (lot E0-17, depuis le 15 décembre 2026) : vider au dépôt ne
// vend plus. La poussière va au silo et l'équipe est payée quand la fusée
// arrive sur Terre (décidé par Adrien). Le simulateur joue le vrai pas de tir
// du lot E0-16 (Launch/PanLaunchPad.h) et le vrai dépôt du lot E0-3 en mode
// silo, avec les fusées de Data/Launch/ere0.json et leurs nœuds de la Matrice.
// Les bots achètent la fusée suivante quand le silo s'engorge (c'est ce que
// P.É.N.É.L.O.P.E. leur dit, Proposition) ; l'optimiseur compte aussi le débit
// maximal du pas de tir dans son calcul de gain.
#pragma once

#include "PsBalance.h"
#include "Launch/PanLaunchBalance.h"

#include <string>
#include <utility>
#include <vector>

namespace Pan::ProgSim
{
	/** Façon d'acheter dans la Matrice. */
	enum class PurchasePolicy
	{
		Cheapest,      // le nœud abordable le moins cher, l'autolaveuse dès qu'elle est abordable
		BestRatio,     // le meilleur gain de débit par Crédit, s'il se rembourse avant la fin ; sinon épargne
		RequiredOnly,  // seulement les prérequis de l'autolaveuse (bot « économe »)
		None,          // n'achète rien
	};

	struct BotProfile
	{
		std::string Key;
		std::string Label;
		int64_t OnboardingMs = 0;        // accueil, prise en main, marche jusqu'au premier coin à nettoyer
		C::Permil Efficiency = 1000;     // part du débit nominal tenue en nettoyant
		int64_t WalkSpeedMmPerS = 3000;  // marche entre front et dépôt
		int64_t CleanSpeedMaxMmPerS = 0; // allure la plus rapide en nettoyant (0 : celle de la tête de l'outil)
		int64_t PauseEveryMs = 0;        // flânerie : une pause toutes les N ms de jeu...
		int64_t PauseMs = 0;             // ... de cette durée (0 : jamais)
		int64_t ScanAtMs = -1;           // part scanner Apollo 11 après cet instant (-1 : jamais)
		PurchasePolicy Policy = PurchasePolicy::Cheapest;
		/** Achats facultatifs plus chers que cette part du prix de l'autolaveuse :
		 *  remis à après elle (0 : aucune limite). Proposition du 15 décembre 2026 :
		 *  les joueurs choisissent, tout ne s'achète pas pendant l'ère 0. */
		C::Permil MaxOptionalPermilOfFinal = 0;
		bool bIdle = false;              // « attentiste » : ne fait rien
	};

	struct WorldParams
	{
		int64_t StepMs = 100;
		int64_t MaxMs = 6 * 3600 * 1000;
		int64_t FrontStartMm = 25000;        // distance du dépôt au premier coin nettoyé
		int64_t DepotInteractionMs = 5000;   // vider la réserve, vendre, acheter, changer d'outil
		int64_t ScanDistanceMm = 300000;     // dépôt -> site d'Apollo 11
		int64_t ScanDurationMs = 20000;
		int64_t CertificationPeriodMs = 10000;
		C::Permil EfficiencyJitterPermil = 50;  // ± sur l'efficacité de chaque bot, tiré par graine
		int64_t OnboardingJitterMs = 30000;     // + sur l'accueil de chaque bot, tiré par graine
		int Seeds = 20;
		// Améliorations du joueur (15 décembre 2026, Proposition) :
		int64_t DepotReachMm = 4000;         // portée de base de l'interaction au dépôt (PanDepot InteractRadiusM)
		/** Gain d'efficacité supposé d'une fonction de la visière (guide de bande,
		 *  détecteur d'oublis) : hypothèse du simulateur, le jeu n'a pas ce chiffre. */
		std::vector<std::pair<C::FeatureId, C::Permil>> FeatureEfficiency;
	};

	struct Scenario
	{
		std::string Key;
		std::string Label;
		std::vector<std::string> Profiles;  // un profil par joueur
	};

	/** Économie utilisée par les parties : le bouchon du lot, ou le cœur de E0-4
	 *  (EconomyAuthority) quand il est compilé (PAN_PROGSIM_WITH_E04). */
	enum class EconomyBackend { Stub, E04 };

	/** true si ce binaire contient le cœur de E0-4. */
	bool HasE04Economy();

	struct SimConfig
	{
		EconomyBackend Economy = EconomyBackend::Stub;
		WorldParams World;
		std::vector<BotProfile> Profiles;
		std::vector<Scenario> Scenarios;
		/** Vente par fusée (hub de l'ère 0, lot E0-16) ; faux : vente au dépôt, comme avant le hub. */
		bool bRockets = false;
		Pan::Launch::LaunchBalance Launch;  // Data/Launch/ere0.json (si bRockets)

		const BotProfile* FindProfile(const std::string& Key) const;
		const Scenario* FindScenario(const std::string& Key) const;
	};

	bool LoadSimConfig(const std::string& Path, SimConfig& Out, std::string& Error);
	/** Lit Data/Launch/ere0.json et passe la configuration en vente par fusée. */
	bool LoadLaunchConfig(const std::string& Path, SimConfig& InOut, std::string& Error);

	struct UnlockEvent
	{
		int64_t TimeMs = 0;
		int NodeIndex = -1;
		C::PlayerId Buyer = C::kNoPlayer;
	};

	struct Sample
	{
		int64_t TimeMs = 0;
		int64_t TeamCm2 = 0;
		int64_t Credits = 0;
		int64_t Certification = 0;
		int64_t NominalTeamMm2PerS = 0;  // somme des débits nominaux des outils tenus
		int64_t FrontDistanceMm = 0;
		int64_t SiloG = 0;               // hub : poussière au silo, pas encore chargée
	};

	struct RunResult
	{
		uint64_t Seed = 0;
		int64_t FirstM2Ms = -1;      // l'équipe a nettoyé 1 m²
		int64_t ParkingMs = -1;      // 10³ m²
		int64_t FinalMs = -1;        // autolaveuse achetée (fin de la slice) ; -1 si jamais
		int64_t EndMs = 0;           // fin de la simulation
		int64_t MaxGapMs = 0;        // plus long intervalle sans déblocage (début et fin compris)
		int64_t MaxGapStartMs = 0;
		std::vector<UnlockEvent> Unlocks;
		std::vector<int64_t> PlayerCm2;
		int64_t TeamCm2 = 0;
		int64_t CreditsEarned = 0;
		int64_t WalkMs = 0;          // temps de marche front <-> dépôt, tous joueurs
		int64_t ActiveMs = 0;        // temps après l'accueil, tous joueurs actifs
		int64_t NominalTeamMm2PerSAtEnd = 0;
		int64_t EffectiveTeamMm2PerSLast10Min = 0;
		std::vector<Sample> Samples; // une par minute
		// Hub (vente par fusée) ; 0 ou -1 sans fusée.
		int64_t FirstPaidMs = -1;    // premiers Crédits de l'équipe (première fusée livrée)
		int64_t FirstDepositMs = -1; // premier vidage au dépôt
		int64_t RocketsLaunched = 0;
		int64_t MaxSiloG = 0;        // plus haut stock du silo
		int64_t BacklogMs = 0;       // temps passé avec le silo engorgé (au moins BacklogRockets fusées pleines)
		int64_t MaxPayGapMs = 0;     // plus long intervalle entre deux livraisons payées, après la première
		int64_t SiloAtEndG = 0;      // poussière pas encore payée à la fin (silo + fusée + vol)
		std::vector<UnlockEvent> RocketUnlocks;  // achats des fusées (aussi dans Unlocks)
		uint64_t Hash = 0;
	};

	/** Une partie : les bots de Profiles (un par joueur), avec la graine Seed. */
	RunResult RunOnce(const Balance& Bal, const SimConfig& Cfg, const std::vector<const BotProfile*>& Players, uint64_t Seed);

	struct ScenarioResult
	{
		const Scenario* Scen = nullptr;
		std::vector<RunResult> Runs;  // une par graine (1..Seeds)
	};

	/** Statistiques d'une mesure sur les graines : min, médiane, max (-1 si une partie ne l'atteint pas). */
	struct Stat
	{
		int64_t Min = 0, Median = 0, Max = 0;
		bool bAllReached = true;
	};
	Stat ComputeStat(const std::vector<int64_t>& Values);

	struct Criterion
	{
		std::string Label;
		std::string Threshold;
		std::string Measured;
		bool bOk = false;
	};

	struct Study
	{
		std::vector<ScenarioResult> Scenarios;
		std::vector<Criterion> Criteria;
		uint64_t Hash = 0;  // empreinte de toutes les parties
		bool AllOk() const;
		const ScenarioResult* Find(const std::string& Key) const;
	};

	/** Toutes les parties de tous les scénarios, puis les critères du lot E0-5. */
	Study RunStudy(const Balance& Bal, const SimConfig& Cfg);

	/** Nœuds requis (fermeture des prérequis) pour l'autolaveuse, nœud final compris. */
	std::vector<bool> RequiredForFinal(const Balance& Bal);

	std::string FormatMinutes(int64_t Ms);
}
