// Pansélinos - Coop à 8 joueurs sur 2 hôtes (Proposition, voir tools/zones/README.md)
// Hôte de zone : ce qui s'ajoute à un hôte de la coop E0-10 (HostSession) pour
// partager la Lune avec d'autres hôtes et la Vérité.
//
// GDD §4.1 : chaque hôte de zone simule un ensemble de cellules et envoie ses
// deltas à la Vérité. Choix du lot (validés le 6 décembre 2026) :
// 1. un joueur n'est connecté qu'à un hôte ; ce que font les joueurs des
//    autres hôtes lui arrive relayé par son hôte (écart au GDD, qui connecte
//    le client « en lecture aux voisins ») ;
// 2. chaque tuile du masque a un seul propriétaire (celui de sa cellule de
//    propreté) ; chaque hôte applique tous les passages qu'il voit, mais ne
//    compte que ses tuiles (ITileOwnership de E0-1). Les tuiles des autres
//    sont des copies, demandées au propriétaire (abonnement) pour les joueurs
//    d'ici qui les voient ;
// 3. bascule d'un joueur distant quand tout, à 250 m autour de lui, est à un
//    autre hôte (bande de 500 m à cheval sur la frontière) : ticket par la
//    Vérité (réserve, séquences), le client garde son masque ;
// 4. passages compacts sur tous les liens.
//
// Les passages d'un joueur ont un seul chemin : son hôte les juge, dans
// l'ordre, et les relaie à l'hôte propriétaire des tuiles touchées et aux
// hôtes abonnés à ces tuiles. Le propriétaire compte l'aire et rend la
// poussière au joueur par son hôte.
//
// La colle (fil POC) porte les paquets : un lien avec la Vérité (boucle locale
// chez l'hôte créateur), un lien avec chaque autre hôte. À chaque trame :
// paquets reçus, HostSession::Tick, ZoneHost::Tick, paquets à envoyer, et
// AppendResidencyFocus avant Mask->UpdateResidency.
//
// C++17 pur, aucune dépendance Unreal.
#pragma once

#include "Coop/PanCoopHost.h"
#include "Cleanliness/PanCleanliness.h"
#include "Zones/PanZoneProtocol.h"

#include <memory>
#include <set>
#include <vector>

namespace Pan::Economy { class EconomyAuthority; }

namespace Pan::Zones
{
	using Pan::Coop::ChannelStats;
	using Pan::Coop::HostSession;
	using Pan::Coop::IZoneHooks;
	using Pan::Coop::PlayerRecord;

	/** Réglages (Proposition, voir tools/zones/README.md). */
	struct ZoneHostConfig
	{
		HostId Self = kNoHost;

		/** Bascule : un joueur distant change d'hôte quand tous les points à
		 *  HandoverStepM, 2 × HandoverStepM... HandoverDepthM de lui (8
		 *  directions) sont à un même autre hôte. Bande de 2 × 250 m. */
		bool bHandover = true;
		double HandoverDepthM = 250.0;
		double HandoverStepM = 50.0;
		GameTimeMs HandoverPeriodMs = 250;

		/** Positions des joueurs d'ici envoyées aux autres hôtes (résidence de
		 *  leurs tuiles, contrôle de portée à l'arrivée d'une bascule). */
		GameTimeMs PosePeriodMs = 100;
		GameTimeMs PoseHistoryMs = 1500;

		/** Contrôle des copies chez les abonnés : période et tuiles au plus par lien. */
		GameTimeMs TileCheckPeriodMs = 2000;
		uint32_t TileChecksPerPeriod = 64;

		/** Marge du test « le passage peut toucher cette tuile ». */
		double InterestMarginM = 2.0;

		/** Copies voulues autour du joueur de la machine hôte (il voit le masque de l'hôte). */
		double LocalInterestRadiusM = 160.0;
		double LocalInterestStepM = 10.0;

		/** Accueil accordé par la Vérité mais jamais utilisé : rendu après ce délai. */
		GameTimeMs GrantTimeoutMs = 10000;

		/** Passages au format compact sur les liens entre hôtes (s'ils sont déjà arrondis). */
		bool bCompactPeerStrokes = true;

		size_t MaxPacketBytes = Pan::Coop::kDefaultMaxPacketBytes;
	};

	/** Cœurs (non possédés). */
	struct ZoneHostCores
	{
		Pan::Cleanliness::CleanlinessAuthority* Mask = nullptr;  // Config.Ownership = ce ZoneHost
		Pan::Economy::EconomyAuthority* Mirror = nullptr;         // miroir (bIsAuthority = false), = HostCores::Economy
		HostSession* Session = nullptr;                           // HostCores::Zone = ce ZoneHost
	};

	struct ZoneStats
	{
		uint64_t StrokesForwarded = 0;   // passages d'ici envoyés à un autre hôte (par lien)
		uint64_t StrokesFromPeers = 0;
		uint64_t PeerResults = 0;        // parts d'aire et de poussière rendues par les propriétaires
		uint64_t DustCreditedG = 0;
		uint64_t LateDustG = 0;          // poussière d'un joueur parti, rendue par la Vérité
		uint64_t SubscribeAdds = 0;
		uint64_t SubscribeRemoves = 0;
		uint64_t CopiesImported = 0;
		uint64_t CopiesRefused = 0;
		uint64_t Redraws = 0;            // passages redessinés sur une copie arrivée après eux
		uint64_t TilesServedToPeers = 0;
		uint64_t PeerChecksSent = 0;
		uint64_t PeerChecksOk = 0;
		uint64_t PeerChecksSkipped = 0;  // passages d'ici encore en route : pas comparable
		uint64_t PeerChecksBad = 0;      // copie redemandée
		uint64_t Redirects = 0;
		uint64_t Arrivals = 0;
		uint64_t ArrivalsWaitedMark = 0; // accueil retardé jusqu'aux derniers passages relayés
		uint64_t GrantTimeouts = 0;
		uint64_t LedgerApplied = 0;
		uint64_t LedgerResyncs = 0;
		uint64_t BadMessages = 0;
	};

	/** Observateur des passages jugés ici (tests, télémétrie). */
	class IZoneStrokeObserver
	{
	public:
		virtual ~IZoneStrokeObserver() = default;
		virtual void OnHomeStroke(HostId Host, const ReplicatedStroke& Stroke) = 0;
	};

	class ZoneHost final : public IZoneHooks, public Pan::Cleanliness::ITileOwnership
	{
	public:
		explicit ZoneHost(const ZoneHostConfig& Config);
		~ZoneHost() override;
		ZoneHost(const ZoneHost&) = delete;
		ZoneHost& operator=(const ZoneHost&) = delete;

		/** À appeler une fois les cœurs construits (le masque a besoin de ce
		 *  ZoneHost dans sa configuration, la session aussi). */
		void Attach(const ZoneHostCores& Cores);
		void AddPeer(HostId Peer);
		void SetStrokeObserver(IZoneStrokeObserver* Observer);

		// Liens -----------------------------------------------------------------
		void ReceiveTruth(const uint8_t* Data, size_t Size, GameTimeMs Now);
		bool TakeTruthPacket(std::vector<uint8_t>& Out);
		void ReceivePeer(HostId From, const uint8_t* Data, size_t Size, GameTimeMs Now);
		bool TakePeerPacket(HostId To, std::vector<uint8_t>& Out);

		/** Après HostSession::Tick, à chaque trame. */
		void Tick(GameTimeMs Now);
		/** Points à ajouter à ceux de Mask->UpdateResidency : joueurs des autres
		 *  hôtes (leurs passages comptent chez nous s'ils sont sur nos tuiles). */
		void AppendResidencyFocus(std::vector<Vec3d>& Focus) const;

		/** Vrai quand la Vérité a répondu (carte, économie, cumuls reçus). */
		bool IsReady() const;
		HostId Self() const;
		const ZoneMap& Map() const;
		const ZoneStats& Stats() const;
		const ChannelStats& TruthLinkStats() const;
		const ChannelStats* PeerLinkStats(HostId Peer) const;
		/** Copies de tuiles d'autres hôtes à jour ici. */
		std::vector<MaskTileId> ReadyCopies() const;
		/** Joueurs présents ici que la bascule a renvoyés vers un autre hôte (pas encore partis). */
		size_t RedirectsInFlight() const;

		// IZoneHooks ----------------------------------------------------------------
		ArrivalStatus ResolveArrival(uint64_t PlayerKey, Arrival& Out) override;
		void OnDeparture(const PlayerRecord& Record, MassG ReserveG, MassG CapacityG, bool bRedirected) override;
		bool IsTruth() const override;
		void ForwardTx(const TxRequest& Request) override;
		Pan::Contracts::IEconomyAuthority& DepotEconomy() override;
		bool OwnsTile(MaskTileId Tile) const override;  // aussi ITileOwnership
		bool ForeignTileReady(MaskTileId Tile) const override;
		void OnLocalStroke(const ReplicatedStroke& Stroke, const CleanResult& Local) override;
		void SetClientInterest(const std::set<MaskTileId>& ForeignTiles) override;
		void OnCellDeltas(const std::vector<CellValue>& Cells) override;
		AreaCm2 TeamCleanedCm2(AreaCm2 Local) const override;

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
	};
}
