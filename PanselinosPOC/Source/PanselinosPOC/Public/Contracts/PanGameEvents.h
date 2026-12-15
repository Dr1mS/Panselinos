// Pansélinos - Contrats de l'ère 0 (lot E0-0)
// Contrat 6 : événements de jeu et bus d'événements.
//
// La liste des types est fixée ici ; chaque lot émet les siens. Lu par E0-6
// (objectifs et répliques), E0-7 (visière), E0-9 (son), E0-11 (télémétrie).
// Le nom texte de chaque type sert dans Data/Narrative/ et dans les journaux
// de session : il ne change jamais.
#pragma once

#include "Contracts/PanContractsCore.h"

#include <algorithm>
#include <cstring>
#include <vector>

namespace Pan::Contracts
{
	/** Types d'événements. Valeurs stables ; on en ajoute, on n'en renumérote jamais. */
	enum class GameEventType : uint16_t
	{
		None = 0,

		// Session (1..9)
		SessionStarted = 1,
		PlayerJoined = 2,
		PlayerLeft = 3,

		// Nettoyage (10..29)
		FirstSquareMeter = 10,       // l'équipe atteint 1 m² nettoyé
		CleanedAreaMilestone = 11,   // l'équipe franchit un palier de surface
		ReserveFull = 12,            // la réserve du joueur est pleine (une seule fois par remplissage)
		ToolEquipped = 13,
		ToolActionStarted = 14,      // action principale enfoncée (son de l'outil, < 50 ms)
		ToolActionStopped = 15,
		StrokeRefused = 16,

		// Dépôt et économie (30..49)
		DepotUnloaded = 30,          // réserve vidée au dépôt
		SaleCompleted = 31,
		PurchaseCompleted = 32,
		PurchaseRefused = 33,
		ToolUnlocked = 34,
		MachineUnlocked = 35,        // machine débloquée ; l'autolaveuse (RideOnScrubber) termine la slice de l'ère 0

		// Fusée vers la Terre (lot E0-16, ajout v1.1, Proposition)
		RocketFull = 36,             // la fusée du pas de tir est pleine : compte à rebours
		RocketLaunched = 37,         // décollage vers la Terre
		RocketDelivered = 38,        // la Terre a reçu la livraison : l'équipe est payée
		SiloBacklog = 39,            // le silo du dépôt dépasse ce que le pas de tir expédie (une fois par engorgement)

		// Monde et patrimoine (50..69)
		CellEntered = 50,            // le joueur entre dans une cellule de propreté
		SiteApproached = 51,         // le joueur entre dans le rayon calme d'un site (50 m)
		SiteLeft = 52,
		HeritageScanned = 53,

		// Récit (70..89)
		ObjectiveStarted = 70,
		ObjectiveCompleted = 71,
		PenelopeLine = 72,           // une ligne de P.É.N.É.L.O.P.E. commence
		RadioBeep = 73,              // bip radio (hommage aux communications Apollo)

		// QG évolutif (lot E0-18 ; ajout v1.2, lot E0-22, Proposition). 90..110.
		// Valeur = 89 + Pan::Hq::HqEventType : la colle relaie un HqEvent au bus
		// sans table (voir HqEventToGameEvent dans Hq/PanHq.h).
		HqStageReached = 90,         // le QG passe à l'état suivant (Préfabriqué, Base, QG)
		CapsuleQueued = 91,          // capsule achetée, mais aucune aire libre : elle attend à la station
		CapsuleDescending = 92,      // une capsule de la station descend vers le QG ou une balise
		CapsuleLanded = 93,          // la capsule touche le sol
		NodeDelivered = 94,          // l'outil ou la machine de la capsule est livré, utilisable
		SlotNeedsCleaning = 95,      // la coque attend que l'emplacement de son module soit propre
		ModuleBuilt = 96,            // la coque devient un module du QG (hall, salle du globe...)
		BeaconPlaced = 97,           // un joueur a planté (et l'équipe payé) une balise de dépôt avancé
		ForwardDepotOpened = 98,     // le dépôt avancé est posé : on peut y vider sa réserve
		LockerAssigned = 99,         // un joueur reçoit son casier dans un QG d'attache
		AgencyFull = 100,            // plus de casier libre dans ce QG : « Votre agence est complète. »
	};

	/** Un événement. Le sens de Value et de Ref dépend du type (voir kGameEventInfos). */
	struct GameEvent
	{
		GameEventType Type = GameEventType::None;
		PlayerId Player = kNoPlayer;  // kNoPlayer : événement d'équipe
		GameTimeMs TimeMs = 0;
		int64_t Value = 0;
		uint64_t Ref = 0;
		bool bHasWhere = false;
		Vec3d Where;
	};

	/** Qui émet un type d'événement, et où il vaut. */
	enum class EventScope : uint8_t
	{
		Local = 0,  // émis sur la machine du joueur (ressenti immédiat : son, visière)
		Host = 1,   // émis par l'hôte qui fait autorité, puis diffusé
	};

	struct GameEventInfo
	{
		GameEventType Type;
		const char* Name;      // nom stable : Data/Narrative/, journaux de session
		EventScope Scope;
		const char* Emitter;   // lot qui l'émet
		const char* Value;     // sens de Value
		const char* Ref;       // sens de Ref
	};

	inline constexpr GameEventInfo kGameEventInfos[] = {
		{ GameEventType::SessionStarted, "session_debut", EventScope::Host, "E0-12", "-", "graine de la partie" },
		{ GameEventType::PlayerJoined, "joueur_arrive", EventScope::Host, "E0-10", "nombre de joueurs", "-" },
		{ GameEventType::PlayerLeft, "joueur_part", EventScope::Host, "E0-10", "nombre de joueurs", "-" },

		{ GameEventType::FirstSquareMeter, "premier_m2", EventScope::Host, "E0-1", "cm² cumulés de l'équipe", "-" },
		{ GameEventType::CleanedAreaMilestone, "palier_surface", EventScope::Host, "E0-1", "cm² cumulés de l'équipe", "palier franchi, en m²" },
		{ GameEventType::ReserveFull, "reserve_pleine", EventScope::Local, "E0-3", "g dans la réserve", "ToolId" },
		{ GameEventType::ToolEquipped, "outil_equipe", EventScope::Local, "E0-3", "-", "ToolId" },
		{ GameEventType::ToolActionStarted, "outil_debut", EventScope::Local, "E0-3", "-", "ToolId" },
		{ GameEventType::ToolActionStopped, "outil_fin", EventScope::Local, "E0-3", "-", "ToolId" },
		{ GameEventType::StrokeRefused, "passage_refuse", EventScope::Host, "E0-1", "CleanRefusal", "ToolId" },

		{ GameEventType::DepotUnloaded, "depot_vide", EventScope::Host, "E0-3", "g déposés", "-" },
		{ GameEventType::SaleCompleted, "vente", EventScope::Host, "E0-4", "Crédits Albédo reçus", "ProductId" },
		{ GameEventType::PurchaseCompleted, "achat", EventScope::Host, "E0-4", "Crédits Albédo dépensés", "MatrixNodeId" },
		{ GameEventType::PurchaseRefused, "achat_refuse", EventScope::Host, "E0-4", "TxStatus", "MatrixNodeId" },
		{ GameEventType::ToolUnlocked, "outil_debloque", EventScope::Host, "E0-4", "-", "ToolId" },
		{ GameEventType::MachineUnlocked, "machine_debloquee", EventScope::Host, "E0-4", "-", "MachineId" },
		{ GameEventType::RocketFull, "fusee_pleine", EventScope::Host, "E0-16", "g à bord", "KeyToId(clé de la fusée)" },
		{ GameEventType::RocketLaunched, "fusee_decolle", EventScope::Host, "E0-16", "g à bord", "KeyToId(clé de la fusée)" },
		{ GameEventType::RocketDelivered, "fusee_livree", EventScope::Host, "E0-16", "Crédits Albédo reçus", "g livrés" },
		{ GameEventType::SiloBacklog, "silo_engorge", EventScope::Host, "E0-16", "g en attente au silo", "KeyToId(clé de la plus grosse fusée débloquée)" },

		{ GameEventType::CellEntered, "cellule_entree", EventScope::Local, "E0-1", "propreté de la cellule (0..255)", "CellId" },
		{ GameEventType::SiteApproached, "site_proche", EventScope::Local, "E0-8", "-", "SiteId" },
		{ GameEventType::SiteLeft, "site_quitte", EventScope::Local, "E0-8", "-", "SiteId" },
		{ GameEventType::HeritageScanned, "scan", EventScope::Host, "E0-8", "Dossiers Patrimoine reçus", "HeritageObjectId" },

		{ GameEventType::ObjectiveStarted, "objectif_debut", EventScope::Host, "E0-6", "-", "ObjectiveId" },
		{ GameEventType::ObjectiveCompleted, "objectif_fin", EventScope::Host, "E0-6", "-", "ObjectiveId" },
		{ GameEventType::PenelopeLine, "penelope", EventScope::Local, "E0-6", "durée en ms", "LineId" },
		{ GameEventType::RadioBeep, "bip_radio", EventScope::Local, "E0-6", "-", "1 = ouverture, 2 = fermeture" },

		{ GameEventType::HqStageReached, "qg_etape", EventScope::Host, "E0-18", "HqStage atteint", "HqId" },
		{ GameEventType::CapsuleQueued, "capsule_en_attente", EventScope::Host, "E0-18", "-", "n° de capsule" },
		{ GameEventType::CapsuleDescending, "capsule_descend", EventScope::Host, "E0-18", "heure d'atterrissage (ms)", "n° de capsule" },
		{ GameEventType::CapsuleLanded, "capsule_posee", EventScope::Host, "E0-18", "-", "n° de capsule" },
		{ GameEventType::NodeDelivered, "livraison", EventScope::Host, "E0-18", "-", "MatrixNodeId" },
		{ GameEventType::SlotNeedsCleaning, "emplacement_a_nettoyer", EventScope::Host, "E0-18", "part propre (‰)", "KeyToId(clé de l'emplacement)" },
		{ GameEventType::ModuleBuilt, "module_construit", EventScope::Host, "E0-18", "HqStage après", "KeyToId(clé du module)" },
		{ GameEventType::BeaconPlaced, "balise_posee", EventScope::Host, "E0-18", "rang du dépôt avancé", "DepotId" },
		{ GameEventType::ForwardDepotOpened, "depot_avance_ouvert", EventScope::Host, "E0-18", "rang du dépôt avancé", "DepotId" },
		{ GameEventType::LockerAssigned, "casier_attribue", EventScope::Host, "E0-18", "n° du casier", "HqId" },
		{ GameEventType::AgencyFull, "agence_complete", EventScope::Host, "E0-18", "-", "QG proposé (0 : aucun)" },
	};

	constexpr size_t kNumGameEventTypes = sizeof(kGameEventInfos) / sizeof(kGameEventInfos[0]);

	inline const GameEventInfo* FindGameEventInfo(GameEventType Type)
	{
		for (const GameEventInfo& Info : kGameEventInfos)
		{
			if (Info.Type == Type) return &Info;
		}
		return nullptr;
	}

	inline const GameEventInfo* FindGameEventInfo(const char* Name)
	{
		for (const GameEventInfo& Info : kGameEventInfos)
		{
			if (std::strcmp(Info.Name, Name) == 0) return &Info;
		}
		return nullptr;
	}

	/** Reçoit les événements. */
	class IGameEventSink
	{
	public:
		virtual ~IGameEventSink() = default;
		virtual void OnGameEvent(const GameEvent& Event) = 0;
	};

	/** Bus synchrone, sur le fil de jeu seulement. Les abonnés reçoivent les
	 *  événements dans l'ordre d'abonnement. Un abonné peut publier pendant
	 *  qu'il reçoit (l'événement imbriqué est livré tout de suite), mais ne
	 *  s'abonne ni ne se désabonne pendant une publication. En jeu, un
	 *  sous-système Unreal (E0-12) possède le bus ; les cœurs ne voient que
	 *  IGameEventSink. */
	class GameEventBus final : public IGameEventSink
	{
	public:
		void Subscribe(IGameEventSink* Sink)
		{
			if (Sink && std::find(Sinks.begin(), Sinks.end(), Sink) == Sinks.end()) Sinks.push_back(Sink);
		}
		void Unsubscribe(IGameEventSink* Sink)
		{
			Sinks.erase(std::remove(Sinks.begin(), Sinks.end(), Sink), Sinks.end());
		}
		void Publish(const GameEvent& Event)
		{
			for (size_t I = 0; I < Sinks.size(); ++I) Sinks[I]->OnGameEvent(Event);
		}
		void OnGameEvent(const GameEvent& Event) override { Publish(Event); }
		size_t NumSinks() const { return Sinks.size(); }

	private:
		std::vector<IGameEventSink*> Sinks;
	};
}
