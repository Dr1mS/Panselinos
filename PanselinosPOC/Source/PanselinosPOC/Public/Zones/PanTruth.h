// Pansélinos - Coop à 8 joueurs sur 2 hôtes (Proposition, voir tools/zones/README.md)
// La Vérité (GDD §4.1) : tourne chez l'hôte créateur, à côté de son hôte de zone.
//
// Ce qu'elle tient :
// - l'économie (E0-4, seule autorité) : les hôtes lui transmettent les
//   commandes de leurs joueurs ; chaque enregistrement accepté repart à tous
//   les hôtes, dans l'ordre du registre (leurs miroirs le rejouent) ;
// - le registre des joueurs : clé -> identifiant, séquences, réserve d'un
//   joueur hors ligne ou en bascule, hôte où il est ; c'est elle qui accueille
//   un joueur sur un hôte (ticket de bascule, GDD §4.3) ;
// - la carte des zones (bail des cellules) ;
// - les cumuls de toutes les cellules de propreté, et le cumul d'équipe : les
//   hôtes lui envoient les variations des cellules qu'ils possèdent, elle les
//   renvoie aux autres ; elle émet les paliers d'équipe (premier m², 10ⁿ m²).
//
// Les hôtes sont tous des hôtes de zone « ordinaires » : l'hôte créateur parle
// à la Vérité par une boucle locale, comme l'autre par le réseau.
//
// C++17 pur, aucune dépendance Unreal.
#pragma once

#include "Zones/PanZoneProtocol.h"

#include <map>
#include <memory>
#include <set>
#include <vector>

namespace Pan::Economy { class EconomyAuthority; }

namespace Pan::Zones
{
	using Pan::Contracts::IGameEventSink;

	struct TruthConfig
	{
		/** Période des cumuls renvoyés aux hôtes (GDD §4.1 : 1 à 5 s). */
		GameTimeMs CellPeriodMs = 1000;
		size_t MaxPacketBytes = Pan::Coop::kDefaultMaxPacketBytes;
	};

	struct TruthStats
	{
		uint64_t TxReceived = 0;
		uint64_t TxAccepted = 0;
		uint64_t TxReplayed = 0;       // commande déjà jugée : issue d'origine renvoyée
		uint64_t Arrivals = 0;
		uint64_t ArrivalsWaited = 0;   // demande arrivée avant le départ de l'autre hôte
		uint64_t Departures = 0;
		uint64_t LateDustG = 0;
		uint64_t CellUpdates = 0;
		uint64_t BadMessages = 0;
	};

	/** Joueur connu de la Vérité. */
	struct TruthPlayer
	{
		uint64_t PlayerKey = 0;
		PlayerId Player = Pan::Contracts::kNoPlayer;
		uint32_t MaxStrokeSeq = 0;
		uint32_t MaxTxSeq = 0;
		MassG ReserveG = 0;            // réserve gardée pendant une bascule ou hors ligne
		MassG ReserveCapacityG = 0;
		HostId Home = kNoHost;         // hôte où il est (0 : nulle part)
		HostId LastHost = kNoHost;     // dernier hôte quitté
		std::vector<std::pair<HostId, uint64_t>> PeerMarks;  // du dernier départ
	};

	class TruthService
	{
	public:
		/** Economy : l'économie de la partie (bIsAuthority = true), non possédée. */
		TruthService(Pan::Economy::EconomyAuthority& Economy, const ZoneMap& Map, const TruthConfig& Config = TruthConfig());
		~TruthService();
		TruthService(const TruthService&) = delete;
		TruthService& operator=(const TruthService&) = delete;

		/** Hôte de zone attendu (ouvre son lien). */
		void AddHost(HostId Host);
		void Receive(HostId From, const uint8_t* Data, size_t Size, GameTimeMs Now);
		bool TakePacket(HostId To, std::vector<uint8_t>& Out);
		/** Registre (ventes ou certifications faites ici), cumuls et paliers. À chaque trame. */
		void Tick(GameTimeMs Now);

		/** Bus de l'hôte créateur (paliers d'équipe), facultatif, non possédé. */
		void SetEventSink(IGameEventSink* Sink);

		const ZoneMap& Map() const;
		AreaCm2 TeamCleanedCm2() const;
		const std::map<CellId, AreaCm2>& Cells() const;
		const std::map<uint64_t, TruthPlayer>& Players() const;
		const TruthStats& Stats() const;
		const Pan::Coop::ChannelStats* LinkStats(HostId Host) const;
		uint64_t StateHash() const;

		struct Impl;

	private:
		std::unique_ptr<Impl> P;
	};
}
