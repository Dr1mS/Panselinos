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
// - événements d'hôte : relayés aux joueurs (EventRelay, à abonner au bus) ;
// - QG évolutif (lot E0-18, branché par le lot E0-22, facultatif) : achats de
//   bâtiments (balise de dépôt avancé, vestiaire) validés par le QG et payés
//   par TxKind::Build à la Vérité ; instantané du QG avant « prêt », puis à
//   tous dès que son état change.
//
// L'hôte d'une partie de l'ère 0 est aussi la Vérité (un seul listen server,
// Proposition du découpage). Le joueur de l'hôte passe par les mêmes
// contrôles (Submit*Local) et a son propre identifiant (jamais kNoPlayer,
// réservé au canal de l'hôte dans l'économie).
#pragma once

#include "Coop/PanCoopProtocol.h"

#include <functional>
#include <map>
#include <memory>
#include <set>
#include <vector>

namespace Pan::Cleanliness { class CleanlinessAuthority; }
namespace Pan::CleaningTools { class ToolHost; }
namespace Pan::Economy { class EconomyAuthority; }
namespace Pan::Depot { class Depot; }
namespace Pan::Hq { class HqAuthority; class IFootprintProbe; }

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

		/** QG évolutif : période à laquelle l'hôte compare l'empreinte du QG et
		 *  diffuse un instantané s'il a changé (lot E0-22, Proposition : le QG
		 *  change quelques fois par minute, l'instantané fait 1 à 2 Ko). Un
		 *  achat de bâtiment accepté part tout de suite, sans attendre. */
		GameTimeMs HqSnapshotPeriodMs = 250;
	};

	/** Cœurs de l'hôte (non possédés). Mask, Tools et Economy sont obligatoires. */
	struct HostCores
	{
		Pan::Cleanliness::CleanlinessAuthority* Mask = nullptr;   // Config.bAuthority = true
		Pan::CleaningTools::ToolHost* Tools = nullptr;
		Pan::Economy::EconomyAuthority* Economy = nullptr;        // la Vérité (bIsAuthority = true)
		std::vector<Pan::Depot::Depot*> Depots;
		IGameEventSink* Events = nullptr;  // bus de l'hôte : joueur_arrive, joueur_part, passage_refuse (OutOfReach)
		/** Facultatif : chaque passage accepté par l'hôte (le sien ou celui d'un client), après son
		 *  application au masque. Sert à l'affichage local de l'hôte (creusé du nettoyage, PR 15). */
		std::function<void(const CleanStroke&, const CleanResult&)> OnStrokeApplied;
		/** Facultatif (sol proche, PR 17) : instantané des empreintes d'une tuile, envoyé juste après
		 *  chaque TileData de cette tuile (FootprintStore::ExportTile ; faux = rien à envoyer). */
		std::function<bool(MaskTileId, std::vector<uint8_t>&)> ExportFootprintTile;
		/** Facultatif (carte, lot E0-19) : état complet de la couverture de la carte
		 *  (MapCoverage::ExportAll), envoyé à chaque joueur qui arrive, juste après Ready.
		 *  Faux ou vide : rien n'est envoyé. Les deltas passent par BroadcastMapCoverage. */
		std::function<bool(std::vector<uint8_t>&)> ExportMapCoverage;
		/** Facultatif (QG évolutif E0-18, branché par le lot E0-22) : le QG de l'hôte. Sans lui,
		 *  un achat de bâtiment est refusé (NoHq) et aucun instantané du QG ne part. HostSession
		 *  ne fait pas avancer le QG (HqAuthority::Tick reste à la colle) : il porte ses
		 *  commandes, le paie par la trésorerie de l'économie (Pan::Economy::HqTreasury) et
		 *  diffuse son état. */
		Pan::Hq::HqAuthority* Hq = nullptr;
		/** Mesure du sol propre sous une balise (Pan::Hq::MaskFootprintProbe sur le masque de
		 *  l'hôte). Obligatoire si Hq est donné. */
		const Pan::Hq::IFootprintProbe* HqProbe = nullptr;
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
		uint64_t MapMessagesSent = 0;    // couverture de la carte (tous joueurs : état complet et deltas)
		uint64_t MapBytesSent = 0;
		uint64_t BuildsReceived = 0;     // achats de bâtiments (joueurs distants et joueur de l'hôte)
		uint64_t BuildsAccepted = 0;     // acceptés pour la première fois (rejeux non comptés)
		uint64_t HqSnapshotsSent = 0;    // instantanés du QG (tous joueurs)
		uint64_t HqBytesSent = 0;
	};

	/** Joueur connu de la partie (sauvegardé). */
	struct PlayerRecord
	{
		uint64_t PlayerKey = 0;
		PlayerId Player = Pan::Contracts::kNoPlayer;
		uint32_t MaxStrokeSeq = 0;
		uint32_t MaxTxSeq = 0;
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

		/** Présente le joueur de la machine hôte. Renvoie son identifiant. */
		PlayerId AddLocalPlayer(uint64_t PlayerKey, GameTimeMs Now);
		/** Première séquence libre des canaux de ce joueur (après une reprise de sauvegarde). */
		uint32_t NextStrokeSeq(PlayerId Player) const;
		uint32_t NextTxSeq(PlayerId Player) const;
		/** Mêmes contrôles qu'un passage reçu ; le passage accepté est diffusé. */
		CleanResult SubmitLocalStroke(const CleanStroke& Stroke, GameTimeMs Now);
		TxRecord SubmitLocalTx(const TxRequest& Request, GameTimeMs Now);
		UnloadResultMsg SubmitLocalUnload(const UnloadMsg& Request, GameTimeMs Now);
		/** Achat d'un bâtiment par le joueur de l'hôte (mêmes contrôles qu'un BuildMsg reçu). */
		BuildResultMsg SubmitLocalBuild(const BuildMsg& Request, GameTimeMs Now);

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
		/** Empreinte de pas (sol proche, PR 17) : envoyée aux joueurs arrivés qui tiennent sa tuile (même
		 *  règle d'intérêt que ReplStroke : sans les passages de la tuile, elle ne s'effacerait plus chez
		 *  eux), sur le canal ordonné des passages (même ordre d'application que chez l'hôte). */
		void BroadcastFootprint(MaskTileId Tile, const std::vector<uint8_t>& Payload);
		/** Couverture de la carte (lot E0-19) : delta de MapCoverage::TakeDelta, envoyé à tous les
		 *  joueurs arrivés, sur le canal ordonné (sans intérêt : chacun voit toute la carte). Un
		 *  joueur qui arrive reçoit l'état complet (HostCores::ExportMapCoverage) : un delta déjà
		 *  compris dedans ne change rien (fusion au maximum). Vide : rien n'est envoyé. */
		void BroadcastMapCoverage(const std::vector<uint8_t>& Payload);
		const HostStats& Stats() const;

		// Sauvegarde ----------------------------------------------------------

		/** Joueurs (clé, identifiant, séquences) et cumuls de cellule. À sauver
		 *  avec CleanlinessAuthority::SaveState et EconomyAuthority::Save. */
		void SaveState(std::vector<uint8_t>& Out) const;
		/** Faux (état inchangé) si invalide. Les connexions ouvertes sont gardées. */
		bool LoadState(const std::vector<uint8_t>& Data);
		/** Empreinte des joueurs, des cumuls et de l'ordre des passages. */
		uint64_t StateHash() const;

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
	};
}
