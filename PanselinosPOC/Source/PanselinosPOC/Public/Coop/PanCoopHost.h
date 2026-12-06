// Pansélinos - Coop du gameplay (lot E0-10)
// Côté hôte : reçoit les commandes des joueurs, les fait valider par les cœurs
// (propreté E0-1, outils et dépôt E0-3, économie E0-4) et renvoie à chacun,
// dans un canal ordonné, ce qu'il doit savoir.
//
// Ce que fait HostSession :
// - arrivée d'un joueur (Hello) : identifiant stable, séquences de départ,
//   instantané de l'économie, table des cumuls de cellule, réserve, puis
//   « prêt » ; les tuiles du masque suivent à la demande ;
// - passages : contrôle de portée (OutOfReach, à partir des positions que
//   donne la colle), puis ToolHost::ProcessStroke ; résultat et réserve au
//   joueur, passage accepté diffusé aux joueurs dont une tuile est sous lui ;
// - tuiles à la demande : un joueur qui charge une tuile la demande ; l'hôte la
//   charge si besoin (au repos ou neuve) et l'exporte à cet endroit du canal,
//   donc avec tous les passages qui précèdent. Débit borné par joueur ;
// - contrôle des tuiles : de temps en temps, l'empreinte des tuiles touchées
//   part dans le canal ; un joueur qui ne la retrouve pas redemande la tuile ;
// - registre de l'économie : chaque enregistrement accepté (achat, vente du
//   dépôt, certification, scan) part à tous, dans l'ordre du registre ;
// - cumuls de cellule : TakeCellDeltas toutes les secondes, diffusés ;
// - événements d'hôte : relayés aux joueurs (EventRelay, à abonner au bus).
//
// L'hôte d'une partie de l'ère 0 est aussi la Vérité (un seul listen server,
// Proposition du découpage). Le joueur de l'hôte passe par les mêmes
// contrôles (Submit*Local) et a son propre identifiant (jamais kNoPlayer,
// réservé au canal de l'hôte dans l'économie).
#pragma once

#include "Coop/PanCoopProtocol.h"

#include <map>
#include <memory>
#include <set>
#include <vector>

namespace Pan::Cleanliness { class CleanlinessAuthority; }
namespace Pan::CleaningTools { class ToolHost; }
namespace Pan::Economy { class EconomyAuthority; }
namespace Pan::Depot { class Depot; }

namespace Pan::Coop
{
	using Pan::Contracts::IGameEventSink;

	/** Connexion vue par l'hôte (choisie par HostSession, rendue à la colle). */
	using ConnectionId = uint32_t;
	constexpr ConnectionId kNoConnection = 0;

	/** Réglages de l'hôte (Proposition, voir tools/coop/README.md). */
	struct HostConfig
	{
		/** Joueurs distants au plus (le joueur de l'hôte en plus). Slice : 4 joueurs. */
		uint32_t MaxClients = 15;

		/** Portée : chaque extrémité d'un passage doit être à moins de ReachM des
		 *  pieds du joueur, pour au moins une position connue des ReachWindowMs
		 *  dernières millisecondes (horloge de l'hôte). E0-3 : centre du rang à
		 *  2 m au plus des pieds, rang de 1 m ; on ajoute 1,5 m de marge. */
		double ReachM = 4.0;
		GameTimeMs ReachWindowMs = 1500;

		/** Période des deltas de cellules (GDD §4.1 : 1 à 5 s). */
		GameTimeMs CellPeriodMs = 1000;

		/** Contrôle des tuiles touchées : période, et tuiles au plus par joueur. */
		GameTimeMs TileCheckPeriodMs = 2000;
		uint32_t TileChecksPerPeriod = 32;

		/** Débit des tuiles par joueur (seau à jetons) : octets par seconde et réserve. */
		uint64_t TileBytesPerSecond = 128 * 1024;
		uint64_t TileBurstBytes = 256 * 1024;

		/** Marge de l'intérêt : un passage part vers un joueur si une de ses tuiles
		 *  est à moins de (demi-longueur + demi-largeur + demi-diagonale de tuile
		 *  + marge) du milieu du passage. */
		double InterestMarginM = 2.0;

		size_t MaxPacketBytes = kDefaultMaxPacketBytes;

		/** Passages diffusés au format compact (ReplStrokeQ), et passages locaux
		 *  arrondis sur sa grille (Proposition, lot « coop à 8 sur 2 hôtes »).
		 *  Les passages compacts des joueurs (StrokeQ) sont lus dans tous les cas. */
		bool bCompactStrokes = false;
	};

	/** Joueur connu de la partie (sauvegardé). */
	struct PlayerRecord
	{
		uint64_t PlayerKey = 0;
		PlayerId Player = Pan::Contracts::kNoPlayer;
		uint32_t MaxStrokeSeq = 0;
		uint32_t MaxTxSeq = 0;
	};

	/** Multi-hôte (Proposition, lot « coop à 8 sur 2 hôtes », mis en œuvre par
	 *  Zones/ZoneHost). La Vérité tient l'économie et les identifiants ; chaque
	 *  hôte de zone compte les m² de ses tuiles. nullptr dans HostCores : un
	 *  seul hôte, qui est aussi la Vérité (E0-10), comportement inchangé. */
	class IZoneHooks
	{
	public:
		virtual ~IZoneHooks() = default;

		enum class ArrivalStatus : uint8_t { Ready, Pending, Refuse };
		struct Arrival
		{
			PlayerId Player = Pan::Contracts::kNoPlayer;
			uint32_t MaxStrokeSeq = 0;
			uint32_t MaxTxSeq = 0;
			MassG ReserveG = 0;          // réserve apportée par une bascule
			MassG ReserveCapacityG = 0;
		};
		/** Joueur qui se présente : identifiant donné par la Vérité, séquences et
		 *  réserve (bascule depuis un autre hôte). Pending : redemandé à chaque Tick. */
		virtual ArrivalStatus ResolveArrival(uint64_t PlayerKey, Arrival& Out) = 0;
		/** Le joueur quitte cet hôte (départ, perte, ou Bye après RedirectPlayer). */
		virtual void OnDeparture(const PlayerRecord& Record, MassG ReserveG, MassG CapacityG, bool bRedirected) = 0;

		/** Vrai : cet hôte tient l'économie. Faux : HostCores::Economy est un miroir. */
		virtual bool IsTruth() const = 0;
		/** Commande d'un joueur de cet hôte, à juger par la Vérité. */
		virtual void ForwardTx(const TxRequest& Request) = 0;
		/** Économie que le dépôt voit pour vendre (hôte qui n'est pas la Vérité). */
		virtual Pan::Contracts::IEconomyAuthority& DepotEconomy() = 0;

		virtual bool OwnsTile(MaskTileId Tile) const = 0;
		/** Copie d'une tuile d'un autre hôte à jour (reçue de son propriétaire et
		 *  suivie) : servie aux joueurs et contrôlée seulement alors. */
		virtual bool ForeignTileReady(MaskTileId Tile) const = 0;
		/** Passage d'un joueur de cet hôte après l'application locale (acceptée,
		 *  ou NotLoaded : rien à nous dessous). */
		virtual void OnLocalStroke(const ReplicatedStroke& Stroke, const CleanResult& Local) = 0;
		/** Tuiles d'autres hôtes que les joueurs de cet hôte tiennent ou attendent. */
		virtual void SetClientInterest(const std::set<MaskTileId>& ForeignTiles) = 0;
		/** Variations des cellules (TakeCellDeltas), chaque CellPeriodMs. */
		virtual void OnCellDeltas(const std::vector<CellValue>& Cells) = 0;
		/** Cumul de l'équipe à montrer aux joueurs (celui de la Vérité). */
		virtual AreaCm2 TeamCleanedCm2(AreaCm2 Local) const = 0;
	};

	/** Cœurs de l'hôte (non possédés). Mask, Tools et Economy sont obligatoires. */
	struct HostCores
	{
		Pan::Cleanliness::CleanlinessAuthority* Mask = nullptr;   // Config.bAuthority = true
		Pan::CleaningTools::ToolHost* Tools = nullptr;
		Pan::Economy::EconomyAuthority* Economy = nullptr;        // la Vérité (bIsAuthority = true)
		std::vector<Pan::Depot::Depot*> Depots;
		IGameEventSink* Events = nullptr;  // bus de l'hôte : joueur_arrive, joueur_part, passage_refuse (OutOfReach)
		IZoneHooks* Zone = nullptr;        // multi-hôte ; nullptr = hôte unique et Vérité
	};

	struct HostStats
	{
		uint64_t StrokesReceived = 0;
		uint64_t StrokesAccepted = 0;
		uint64_t StrokesOutOfReach = 0;
		uint64_t StrokesSent = 0;        // passages diffusés (tous joueurs)
		uint64_t StrokesFiltered = 0;    // passages non envoyés à un joueur (aucune de ses tuiles dessous)
		uint64_t TilesSent = 0;
		uint64_t TileBytesSent = 0;
		uint64_t TileChecksSent = 0;
		uint64_t LedgerRecordsSent = 0;
		uint64_t TxReceived = 0;
		uint64_t UnloadsReceived = 0;
		uint64_t Spoofed = 0;            // commande au nom d'un autre joueur (ignorée)
		uint64_t BadMessages = 0;        // message illisible ou hors séquence d'arrivée
		uint64_t EconomyResyncs = 0;
		// Multi-hôte
		uint64_t ForeignStrokes = 0;     // passages d'autres hôtes appliqués ici
		uint64_t ForwardedOnly = 0;      // passages d'un joueur d'ici sans tuile à nous dessous
		uint64_t TxForwarded = 0;
		uint64_t ForeignTilesImported = 0;
		uint64_t Redirects = 0;
	};

	class HostSession
	{
	public:
		explicit HostSession(const HostCores& InCores, const HostConfig& InConfig = HostConfig());
		~HostSession();
		HostSession(const HostSession&) = delete;
		HostSession& operator=(const HostSession&) = delete;

		// Connexions --------------------------------------------------------

		/** Nouvelle connexion (le joueur se présente ensuite par Hello). */
		ConnectionId OpenConnection();
		/** Fin d'une connexion (départ, perte). Émet joueur_part si le joueur était arrivé. */
		void CloseConnection(ConnectionId Conn, GameTimeMs Now);
		/** Paquet reçu de cette connexion. */
		void Receive(ConnectionId Conn, const uint8_t* Data, size_t Size, GameTimeMs Now);
		/** Paquet suivant à envoyer à cette connexion ; false s'il n'y a rien. */
		bool TakePacket(ConnectionId Conn, std::vector<uint8_t>& Out);
		/** Joueur de la connexion (kNoPlayer tant qu'il ne s'est pas présenté). */
		PlayerId PlayerOf(ConnectionId Conn) const;
		/** Vrai si la connexion doit être fermée par la colle (refusée, ou partie par Bye). */
		bool ShouldClose(ConnectionId Conn) const;
		std::vector<ConnectionId> Connections() const;
		const ChannelStats* ConnectionStats(ConnectionId Conn) const;

		// Joueur de l'hôte (listen server) ----------------------------------

		/** Présente le joueur de la machine hôte. Renvoie son identifiant.
		 *  Multi-hôte : kNoPlayer tant que la Vérité n'a pas répondu (rappeler). */
		PlayerId AddLocalPlayer(uint64_t PlayerKey, GameTimeMs Now);
		/** Première séquence libre des canaux de ce joueur (après une reprise de sauvegarde). */
		uint32_t NextStrokeSeq(PlayerId Player) const;
		uint32_t NextTxSeq(PlayerId Player) const;
		/** Mêmes contrôles qu'un passage reçu ; le passage accepté est diffusé. */
		CleanResult SubmitLocalStroke(const CleanStroke& Stroke, GameTimeMs Now);
		TxRecord SubmitLocalTx(const TxRequest& Request, GameTimeMs Now);
		UnloadResultMsg SubmitLocalUnload(const UnloadMsg& Request, GameTimeMs Now);

		// Monde ---------------------------------------------------------------

		/** Pieds du joueur (lune-fixes, m), donnés par la colle à chaque trame
		 *  depuis le pion répliqué (déplacement décidé par le client). */
		void SetPlayerPosition(PlayerId Player, const Vec3d& Feet, GameTimeMs Now);
		/** Dernière position connue ; false si aucune. */
		bool GetPlayerPosition(PlayerId Player, Vec3d& Out) const;

		/** À abonner au bus de l'hôte : relaie les événements d'hôte aux joueurs
		 *  (passage_refuse seulement au joueur concerné). */
		IGameEventSink& EventRelay();

		/** Deltas de cellules, registre, contrôles et envoi des tuiles. À chaque trame. */
		void Tick(GameTimeMs Now);

		/** Cumuls de cellule connus de l'hôte (tirés de TakeCellDeltas, que
		 *  HostSession est seul à appeler). */
		const std::map<CellId, AreaCm2>& CellTotals() const;

		/** Joueurs connus, connectés ou non. */
		std::vector<PlayerRecord> Players() const;
		uint32_t NumPlayersPresent() const;
		uint64_t HostOrder() const;
		const HostStats& Stats() const;

		// Sauvegarde ----------------------------------------------------------

		/** Joueurs (clé, identifiant, séquences) et cumuls de cellule. À sauver
		 *  avec CleanlinessAuthority::SaveState et EconomyAuthority::Save. */
		void SaveState(std::vector<uint8_t>& Out) const;
		/** Faux (état inchangé) si invalide. Les connexions ouvertes sont gardées. */
		bool LoadState(const std::vector<uint8_t>& Data);
		/** Empreinte des joueurs, des cumuls et de l'ordre des passages. */
		uint64_t StateHash() const;

		// Multi-hôte (appelé par Zones/ZoneHost) ------------------------------

		/** Passage d'un joueur d'un autre hôte : appliqué au masque (seules nos
		 *  tuiles comptent) et diffusé aux joueurs d'ici qui tiennent une tuile
		 *  dessous. Renvoie le résultat local (aire et poussière de notre part). */
		CleanResult ApplyForeignStroke(const ReplicatedStroke& Stroke, GameTimeMs Now);
		/** Tuile d'un autre hôte reçue de son propriétaire : copie chargée ici,
		 *  servie aux joueurs qui l'attendent, contrôlée chez ceux qui la tiennent. */
		bool ImportForeignTile(MaskTileId Tile, const std::vector<uint8_t>& Blob, CellId Cell, AreaCm2 CellCleanedCm2);
		/** Issue d'une commande transmise à la Vérité. bNew : acceptée pour la
		 *  première fois (le joueur l'aura par le registre du miroir). */
		void OnTxOutcome(const TxRecord& Record, bool bNew);
		/** Cumuls de cellules d'autres hôtes et cumul d'équipe, venus de la Vérité. */
		void SetForeignCells(const std::vector<CellValue>& Cells, AreaCm2 TeamCleanedCm2);  // TeamCleanedCm2 : déjà rendu par IZoneHooks::TeamCleanedCm2
		/** Poussière ramassée pour un joueur d'ici par un autre hôte. */
		void CreditDust(PlayerId Player, MassG DustG);
		/** Demande au joueur de rejoindre un autre hôte. false si ce n'est pas un joueur distant connecté. */
		bool RedirectPlayer(PlayerId Player, const RedirectMsg& Message);
		/** Événement d'hôte venu de la Vérité (premier m², paliers d'équipe...). */
		void RelayEvent(const GameEvent& Event);
		/** Réserve d'un joueur chez cet hôte. */
		MassG ReserveOf(PlayerId Player) const;
		/** Vrai si ce joueur est présent ici (connecté et arrivé, ou joueur de l'hôte). */
		bool IsPresent(PlayerId Player) const;
		/** Joueur de la machine hôte (kNoPlayer s'il n'y en a pas). */
		PlayerId LocalPlayer() const;

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
	};
}
