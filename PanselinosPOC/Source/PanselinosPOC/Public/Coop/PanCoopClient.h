// Pansélinos - Coop du gameplay (lot E0-10)
// Côté joueur : se présente à l'hôte, envoie ses commandes, et tient à jour
// ses copies (masque fin de E0-1, miroir de l'économie de E0-4) avec ce que
// l'hôte lui envoie, dans l'ordre du canal.
//
// À chaque trame, la colle :
//   1. donne les paquets reçus à Receive ;
//   2. appelle Mask->UpdateResidency(position du joueur local), puis Tick :
//      les tuiles que la résidence vient de charger sont demandées à l'hôte,
//      celles qu'elle a déchargées lui sont rendues ;
//   3. envoie les passages de PlayerTools par SendStroke, les achats et les
//      dépôts par SendTx / SendUnload (séquence tirée de AllocateTxSeq) ;
//   4. envoie les paquets de TakePacket.
//
// Les passages arrivent numérotés par PlayerTools à partir de 1 ; ClientSession
// les décale de la séquence de départ donnée par l'hôte (un joueur qui revient
// reprend après sa dernière séquence, sinon E0-1 les prendrait pour des
// doublons), et rend les résultats dans la numérotation de PlayerTools.
#pragma once

#include "Coop/PanCoopProtocol.h"

#include <map>
#include <memory>
#include <set>
#include <vector>

namespace Pan::Cleanliness { class CleanlinessAuthority; }
namespace Pan::Economy { class EconomyAuthority; }
namespace Pan::Hq { class HqAuthority; }

namespace Pan::Coop
{
	using Pan::Contracts::IGameEventSink;

	/** Cœurs du joueur (non possédés). Mask est obligatoire. */
	struct ClientCores
	{
		Pan::Cleanliness::CleanlinessAuthority* Mask = nullptr;  // Config.bAuthority = false
		Pan::Economy::EconomyAuthority* Economy = nullptr;       // miroir (bIsAuthority = false), facultatif
		IGameEventSink* Events = nullptr;                        // bus local : événements d'hôte reçus
		/** Copie du QG évolutif (E0-18), facultative : chaque instantané reçu de l'hôte y est
		 *  appliqué (ApplySnapshot) ; la colle lit ensuite ses vues (Sites, Capsules...). Mêmes
		 *  données Data/Hq/ que l'hôte. Lot E0-22. */
		Pan::Hq::HqAuthority* Hq = nullptr;
	};

	/** Ce que la colle reçoit (toutes les fonctions sont facultatives). */
	class IClientListener
	{
	public:
		virtual ~IClientListener() = default;
		virtual void OnWelcome(PlayerId Player) { (void)Player; }
		virtual void OnRefused(RefuseReason Reason) { (void)Reason; }
		/** Instantané d'arrivée appliqué : le joueur peut jouer. */
		virtual void OnReady() {}
		/** Résultat d'un passage de ce joueur, numéroté comme PlayerTools
		 *  (PlayerTools::OnStrokeResult), et réserve qui fait foi. */
		virtual void OnStrokeResult(const CleanResult& Result, MassG ReserveG) { (void)Result; (void)ReserveG; }
		/** Réserve qui fait foi (arrivée, dépôt) : PlayerTools::SetReserveFromHost. */
		virtual void OnReserve(MassG ReserveG) { (void)ReserveG; }
		/** Passage rejoué sur le masque local (le sien ou celui d'un autre). */
		virtual void OnStrokeReplayed(const ReplicatedStroke& Stroke, const CleanResult& Local) { (void)Stroke; (void)Local; }
		/** Enregistrement du registre appliqué au miroir (achat : relire l'économie). */
		virtual void OnLedgerRecord(const TxRecord& Record) { (void)Record; }
		/** Issue d'une commande de ce joueur (acceptée, refusée ou rejouée). */
		virtual void OnTxResult(const TxRecord& Record) { (void)Record; }
		virtual void OnUnloadResult(const UnloadResultMsg& Result) { (void)Result; }
		/** Empreinte de pas diffusée par l'hôte (sol proche, PR 17), octets bruts à décoder. */
		virtual void OnFootprint(const std::vector<uint8_t>& Payload) { (void)Payload; }
		/** Empreintes d'une tuile reçue (FootprintStore::ImportTile), juste après son TileData. */
		virtual void OnFootprintTile(MaskTileId Tile, const uint8_t* Data, size_t Size) { (void)Tile; (void)Data; (void)Size; }
		/** Tuile du masque rendue à l'hôte (TileRelease) : ses empreintes aussi (FootprintStore::ReleaseTile). */
		virtual void OnTileReleased(MaskTileId Tile) { (void)Tile; }
		/** Couverture de la carte de l'équipe (lot E0-19), octets bruts pour MapCoverage::Import :
		 *  état complet à l'arrivée, puis pixels changés. */
		virtual void OnMapCoverage(const std::vector<uint8_t>& Payload) { (void)Payload; }
		/** Issue d'un achat de bâtiment de ce joueur (lot E0-22). Le débit accepté arrive aussi
		 *  par le registre (OnLedgerRecord), comme un achat. */
		virtual void OnBuildResult(const BuildResultMsg& Result) { (void)Result; }
		/** Instantané du QG reçu (lot E0-22) : octets de HqAuthority::WriteSnapshot ; bApplied
		 *  vrai s'il a été appliqué à ClientCores::Hq (faux si pas de copie ou illisible). */
		virtual void OnHqSnapshot(const std::vector<uint8_t>& Bytes, bool bApplied) { (void)Bytes; (void)bApplied; }
	};

	struct ClientConfig
	{
		size_t MaxPacketBytes = kDefaultMaxPacketBytes;
	};

	struct ClientStats
	{
		uint64_t StrokesSent = 0;
		uint64_t StrokesDropped = 0;     // envoyés avant l'arrivée : ignorés
		uint64_t StrokesReplayed = 0;    // passages diffusés reçus
		uint64_t ReplayNotLoaded = 0;    // aucune tuile locale sous le passage (normal au bord)
		uint64_t ReplayOtherRefusal = 0; // refus inattendu en rejouant (copie à vérifier)
		uint64_t TilesRequested = 0;
		uint64_t TilesReceived = 0;
		uint64_t TilesIgnored = 0;       // arrivées après avoir été rendues
		uint64_t TileResyncs = 0;        // contrôle d'empreinte raté : tuile redemandée
		uint64_t TileChecksOk = 0;
		uint64_t LedgerApplied = 0;
		uint64_t LedgerResyncs = 0;      // miroir décroché : instantané redemandé
		uint64_t BadMessages = 0;
		uint64_t MapMessages = 0;        // couverture de la carte reçue
		uint64_t MapBytes = 0;
		uint64_t HqSnapshots = 0;        // instantanés du QG reçus
		uint64_t HqSnapshotFailures = 0; // illisibles par la copie du QG
	};

	class ClientSession
	{
	public:
		ClientSession(const ClientCores& InCores, IClientListener* InListener = nullptr, const ClientConfig& InConfig = ClientConfig());
		~ClientSession();
		ClientSession(const ClientSession&) = delete;
		ClientSession& operator=(const ClientSession&) = delete;

		/** Se présente (premier message). PlayerKey : identité stable du joueur. */
		void Start(uint64_t PlayerKey);
		/** Départ propre (Bye). */
		void Leave();

		void Receive(const uint8_t* Data, size_t Size, GameTimeMs Now);
		bool TakePacket(std::vector<uint8_t>& Out);
		/** Après Mask->UpdateResidency : demande et rend les tuiles. */
		void Tick(GameTimeMs Now);

		bool IsReady() const;
		/** Séquence sur le réseau = séquence de PlayerTools + ce décalage (après Welcome). */
		uint32_t StrokeSeqOffset() const;
		bool IsRefused() const;
		PlayerId Player() const;

		/** Passage numéroté par PlayerTools (1, 2, 3...). false avant l'arrivée. */
		bool SendStroke(const CleanStroke& Stroke);
		/** Séquence suivante du canal « transactions » (achats, scans, dépôts). */
		uint32_t AllocateTxSeq();
		/** Id.Player est remplacé par celui du joueur ; Id.Seq doit venir de AllocateTxSeq. */
		bool SendTx(const TxRequest& Request);
		bool SendUnload(const UnloadMsg& Request);
		/** Achat d'un bâtiment du hub (lot E0-22). Id.Player est remplacé par celui du joueur ;
		 *  Id.Seq doit venir de AllocateTxSeq. false avant l'arrivée. */
		bool SendBuild(const BuildMsg& Request);

		/** Cumul de l'équipe chez l'hôte (dernier reçu). */
		AreaCm2 TeamCleanedCm2() const;
		/** Tuiles demandées dont la réponse n'est pas encore arrivée. */
		size_t TilesAwaited() const;
		/** Tuiles reçues de l'hôte et gardées à jour. */
		size_t TilesHeld() const;
		bool HoldsTile(MaskTileId Tile) const;
		const ClientStats& Stats() const;
		const ChannelStats& ChannelCounters() const;

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
	};
}
