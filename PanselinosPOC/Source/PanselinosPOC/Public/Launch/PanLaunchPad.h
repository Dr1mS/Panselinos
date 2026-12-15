// Pansélinos - Fusée et silo du hub de l'ère 0 (lot E0-16)
// Pas de tir : la fusée se remplit depuis le silo du dépôt, décolle pleine
// vers la Terre, et l'équipe est payée à l'arrivée.
//
// Décidé par Adrien (15 décembre 2026) : la fusée part quand elle est pleine,
// et on est payé quand la Terre reçoit la livraison, pas au dépôt. Plan du hub
// (https://claude.ai/artifact/Wq9ynB3QRbu3MuLasFQqTB), toutes les durées et
// charges sont des Propositions :
//
//   Préparation ──► Remplissage ──► Compte à rebours ──► décollage ─┐
//        ▲          (depuis le silo,  (fusee_pleine)   (fusee_decolle) │
//        │           jauge à vue)                                     │
//        └────────────────────────────────────────────────────────────┘
//   Vol de 90 s, puis vente à la Vérité (E0-4) et « fusee_livree ».
//
// Le silo est le stock du dépôt en mode silo (DepotConfig::bSellOnUnload =
// faux) : vider au dépôt n'y vend plus rien. Rien n'est perdu : tant que le
// pas de tir prépare la fusée suivante, la poussière attend au silo. Quand le
// silo dépasse BacklogRockets fusées pleines (la plus grosse débloquée), « silo_engorge » part une fois
// (P.É.N.É.L.O.P.E. invite à acheter la fusée suivante dans la Matrice).
//
// La fusée en service est choisie quand le pas de tir commence à la dresser :
// la plus grosse que la Matrice a débloquée et que le silo remplit déjà, sinon
// la plus petite débloquée (le Colis). Acheter une plus grosse fusée ne
// ralentit donc jamais les paiements d'une équipe qui nettoie peu (lot E0-17,
// Proposition). Un achat pendant un remplissage vaut pour la fusée suivante.
//
// Vente idempotente : la fusée n° k du pas de tir n° c est vendue sous
// CommandId{ MachineChannel(c), k } (contrats v1.1). Après une reprise de
// sauvegarde, une livraison rejouée renvoie la vente d'origine sans payer deux
// fois. Si la Vérité refuse (cas anormal), la charge retourne au silo et
// repartira avec la fusée suivante.
//
// Tenu par l'hôte (GDD §4.1 : objets), sur le fil de jeu. Les autres machines
// affichent la vue répliquée (PadView). Entiers seulement.
#pragma once

#include "Contracts/PanContracts.h"
#include "Depot/PanDepot.h"
#include "Launch/PanLaunchBalance.h"

#include <vector>

namespace Pan::Launch
{
	using namespace Pan::Contracts;

	/** Pas de tir = KeyToId(clé) (ex. KeyToId("pas_de_tir_tranquillite")). */
	using PadId = uint32_t;

	struct PadConfig
	{
		PadId Pad = 0;
		uint32_t Channel = 0;  // canal de commande : MachineChannel(Channel), unique par pas de tir de la partie
		Vec3d Position;        // lune-fixe (m), lieu des événements
	};

	enum class PadPhase : uint8_t
	{
		Preparing = 0,  // la fusée suivante est dressée
		Loading = 1,    // la fusée se remplit depuis le silo
		Countdown = 2,  // pleine, décollage imminent
	};

	/** Une fusée partie, pas encore livrée. */
	struct Flight
	{
		uint32_t Number = 0;     // à partir de 1, propre au pas de tir
		uint32_t Rocket = 0;     // RocketDef::Id
		MassG PayloadG = 0;
		GameTimeMs LaunchMs = 0;
		GameTimeMs ArrivalMs = 0;
	};

	/** Issue d'une livraison. */
	struct Delivery
	{
		Flight Of;
		TxRecord Sale;            // réponse de la Vérité
		bool bPaid = false;       // faux : refusée, charge rendue au silo
		Amount Credits = 0;       // Crédits Albédo reçus
	};

	/** Ce que la visière, la carte et l'art affichent (répliqué aux clients). */
	struct PadView
	{
		PadPhase Phase = PadPhase::Preparing;
		uint32_t Rocket = 0;            // fusée en service (KeyToId de sa clé)
		MassG PayloadG = 0;
		MassG LoadedG = 0;              // jauge sur la coque
		GameTimeMs PhaseStartMs = 0;
		GameTimeMs PhaseEndMs = -1;     // -1 : remplissage, la fin dépend du silo
		Permil PhaseProgress = 0;       // 0..1000
		MassG SiloG = 0;
		bool bBacklog = false;
		std::vector<Flight> InFlight;   // dans l'ordre des arrivées
		uint32_t FlightsLaunched = 0;
		uint32_t FlightsPaid = 0;
		MassG DeliveredG = 0;
		Amount CreditsEarned = 0;
	};

	/** État complet, pour la sauvegarde de l'hôte. */
	struct PadSnapshot
	{
		bool bStarted = false;
		PadPhase Phase = PadPhase::Preparing;
		uint32_t Rocket = 0;
		MassG LoadedG = 0;
		GameTimeMs PhaseStartMs = 0;
		GameTimeMs LastMs = 0;
		int64_t FillCarry = 0;
		uint32_t FlightsLaunched = 0;
		uint32_t FlightsPaid = 0;
		uint32_t FlightsRefused = 0;
		MassG DeliveredG = 0;
		MassG ReturnedG = 0;
		Amount CreditsEarned = 0;
		bool bBacklog = false;
		std::vector<Flight> InFlight;
	};

	class LaunchPad
	{
	public:
		LaunchPad(const PadConfig& InConfig, const LaunchBalance& InBalance);

		/** Avance jusqu'à Now (horloge de l'hôte ; une heure qui recule est
		 *  ignorée) : préparation, remplissage depuis Silo, décollage, puis
		 *  livraison de chaque fusée arrivée. Les ventes partent à la Vérité ;
		 *  les événements, sur Events (peut être nul). Le premier appel dresse
		 *  la première fusée, prête à remplir. */
		void Tick(GameTimeMs Now, Depot::Depot& Silo, IEconomyAuthority& Economy, IGameEventSink* Events);

		PadView View(GameTimeMs Now, const Depot::Depot& Silo) const;
		/** Livraisons récentes (au plus kRecentDeliveries), de la plus ancienne à la plus récente. */
		const std::vector<Delivery>& RecentDeliveries() const { return Recent; }
		const RocketDef* CurrentRocket() const { return Balance.Find(S.Rocket); }
		const PadConfig& Config() const { return Cfg; }
		const LaunchBalance& BalanceData() const { return Balance; }

		PadSnapshot Save() const { return S; }
		/** Reprend un état sauvegardé. Faux (et rien ne change) si la fusée en
		 *  service ou une fusée en vol n'existe plus dans les réglages. */
		bool Restore(const PadSnapshot& Snapshot);

		uint64_t StateHash() const;

		static constexpr size_t kRecentDeliveries = 16;

	private:
		uint32_t SelectRocket(const IEconomyAuthority& Economy, MassG SiloG) const;
		void Emit(IGameEventSink* Events, GameEventType Type, GameTimeMs TimeMs, int64_t Value, uint64_t Ref) const;
		void StartPreparing(GameTimeMs T, const IEconomyAuthority& Economy, MassG SiloG);
		void StartLoading(GameTimeMs T);
		void Deliver(GameTimeMs Now, Depot::Depot& Silo, IEconomyAuthority& Economy, IGameEventSink* Events);
		void CheckBacklog(GameTimeMs Now, const Depot::Depot& Silo, const IEconomyAuthority& Economy, IGameEventSink* Events);

		PadConfig Cfg;
		LaunchBalance Balance;
		PadSnapshot S;
		std::vector<Delivery> Recent;
	};
}
