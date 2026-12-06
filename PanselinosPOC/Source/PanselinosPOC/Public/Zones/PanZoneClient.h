// Pansélinos - Coop à 8 joueurs sur 2 hôtes (Proposition, voir tools/zones/README.md)
// Côté joueur : une ClientSession (E0-10) à la fois, et la bascule d'un hôte
// de zone à l'autre quand l'hôte la demande (Redirect).
//
// Bascule (GDD §4.3, choix 3 du lot) :
// 1. l'hôte envoie Redirect ; ZoneClient envoie Bye à cet hôte et se présente
//    (Hello) au nouvel hôte avec une nouvelle ClientSession sur les mêmes
//    cœurs : le masque et le miroir de l'économie sont gardés (pas d'écran de
//    chargement, pas de sol qui disparaît) ;
// 2. ce que l'ancien hôte envoie encore est lu jusqu'à ce que la colle ferme
//    sa connexion ; ce qui vient du nouvel hôte attend jusque-là ;
// 3. le masque oublie l'ordre des passages vus (le nouvel hôte renvoie les
//    tuiles et les passages dans son ordre) ;
// 4. les passages produits pendant la bascule attendent l'accueil du nouvel
//    hôte, puis partent dans l'ordre (aucun perdu, aucun en double).
//
// La colle ouvre une connexion par hôte qu'on lui nomme (TakePacket dit à
// qui envoyer), et appelle OnConnectionClosed quand l'hôte a fermé.
#pragma once

#include "Coop/PanCoopClient.h"
#include "Zones/PanZoneMap.h"

#include <deque>
#include <memory>
#include <vector>

namespace Pan::Zones
{
	using Pan::Coop::ClientConfig;
	using Pan::Coop::ClientCores;
	using Pan::Coop::ClientSession;
	using Pan::Coop::IClientListener;

	struct ZoneClientStats
	{
		uint64_t Switches = 0;
		uint64_t StrokesQueued = 0;        // produits pendant une bascule, envoyés après
		Pan::Contracts::GameTimeMs LastSwitchMs = 0;   // durée de la dernière bascule (Redirect -> prêt)
		Pan::Contracts::GameTimeMs MaxSwitchMs = 0;
	};

	class ZoneClient final : public IClientListener
	{
	public:
		/** Outer reçoit tout (sauf Redirect, traité ici), non possédé. */
		ZoneClient(const ClientCores& Cores, IClientListener* Outer, const ClientConfig& Config = ClientConfig());
		~ZoneClient() override;
		ZoneClient(const ZoneClient&) = delete;
		ZoneClient& operator=(const ZoneClient&) = delete;

		void Start(uint64_t PlayerKey, HostId Host, Pan::Contracts::GameTimeMs Now);
		void Receive(HostId From, const uint8_t* Data, size_t Size, Pan::Contracts::GameTimeMs Now);
		/** Paquet suivant et hôte à qui l'envoyer ; false s'il n'y a rien. */
		bool TakePacket(HostId& To, std::vector<uint8_t>& Out);
		/** La connexion à cet hôte est fermée (après avoir livré ce qu'il avait envoyé). */
		void OnConnectionClosed(HostId Host);
		void Tick(Pan::Contracts::GameTimeMs Now);

		/** Passage numéroté comme PlayerTools ; mis en attente pendant une bascule. */
		bool SendStroke(const Pan::Contracts::CleanStroke& Stroke);
		/** 0 pendant une bascule (réessayer après) ; sinon comme ClientSession. */
		uint32_t AllocateTxSeq();
		bool SendTx(const Pan::Contracts::TxRequest& Request);

		HostId CurrentHost() const;
		/** Hôte quitté dont la connexion n'est pas encore fermée (0 sinon). */
		HostId DrainingHost() const;
		bool IsSwitching() const;
		bool IsReady() const;
		ClientSession& Session();
		const ClientSession& Session() const;
		const ZoneClientStats& Stats() const;

		// IClientListener (sessions internes)
		void OnWelcome(Pan::Contracts::PlayerId Player) override;
		void OnRefused(Pan::Coop::RefuseReason Reason) override;
		void OnReady() override;
		void OnStrokeResult(const Pan::Contracts::CleanResult& Result, Pan::Contracts::MassG ReserveG) override;
		void OnReserve(Pan::Contracts::MassG ReserveG) override;
		void OnStrokeReplayed(const Pan::Contracts::ReplicatedStroke& Stroke, const Pan::Contracts::CleanResult& Local) override;
		void OnLedgerRecord(const Pan::Contracts::TxRecord& Record) override;
		void OnTxResult(const Pan::Contracts::TxRecord& Record) override;
		void OnUnloadResult(const Pan::Coop::UnloadResultMsg& Result) override;
		void OnRedirect(const Pan::Coop::RedirectMsg& Message) override;

	private:
		void SwitchNow();

		ClientCores Cores;
		IClientListener* Outer = nullptr;
		ClientConfig Config;
		uint64_t Key = 0;
		std::unique_ptr<ClientSession> Current;
		HostId CurrentHostId = kNoHost;
		std::unique_ptr<ClientSession> Old;
		HostId OldHostId = kNoHost;
		std::deque<std::vector<uint8_t>> Held;     // paquets du nouvel hôte, lus après la fermeture de l'ancien
		std::vector<Pan::Contracts::CleanStroke> Queued;
		bool bSwitching = false;
		bool bRedirectPending = false;
		Pan::Coop::RedirectMsg Pending;
		Pan::Contracts::GameTimeMs Now = 0;
		Pan::Contracts::GameTimeMs SwitchStartMs = 0;
		ZoneClientStats Counters;
	};
}
