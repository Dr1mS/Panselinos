// Pansélinos - lot E0-8 : scan des objets patrimoniaux et proximité des sites.
// C++17 pur.
//
// Scan (hôte) : un joueur vise un objet et le scanne. L'hôte contrôle la
// distance, transmet la commande à l'économie (TxKind::Scan, E0-4) qui rapporte
// les Dossiers Patrimoine et refuse un objet déjà scanné, puis émet l'événement
// « scan » (contrat 6). Proposition : au premier scan accepté d'un site, l'hôte
// certifie aussi l'aire du périmètre balisé comme surface traitée (GDD §2.3),
// par une transaction Certification.
//
// Proximité (local) : « site_proche » quand le joueur entre dans le rayon calme
// d'un site (GDD §6 : aucun gag), « site_quitte » quand il en sort, avec une
// hystérésis pour ne pas clignoter au bord.
#pragma once

#include "Heritage/PanHeritageCatalog.h"

#include <functional>
#include <map>
#include <set>

namespace Pan::Heritage
{
	using Pan::Contracts::CommandId;
	using Pan::Contracts::GameTimeMs;
	using Pan::Contracts::IEconomyAuthority;
	using Pan::Contracts::IGameEventSink;
	using Pan::Contracts::PlayerId;
	using Pan::Contracts::TxRecord;

	/** Pourquoi un scan est refusé. Valeurs stables. */
	enum class ScanRefusal : uint8_t
	{
		None = 0,
		Malformed = 1,       // CommandId invalide
		UnknownObject = 2,
		NotScannable = 3,
		OutOfRange = 4,      // joueur plus loin que ScanRangeM du site
		Economy = 5,         // l'économie a refusé : voir Tx.Status (déjà scanné, etc.)
	};

	struct ScanRequest
	{
		CommandId Id;                     // canal « transactions » du joueur (le même que les achats)
		HeritageObjectId Object = 0;
		Vec3d PlayerWhere;                // position du joueur vue par l'hôte (lune-fixe)
		GameTimeMs TimeMs = 0;
	};

	struct ScanOutcome
	{
		ScanRefusal Refusal = ScanRefusal::None;
		TxRecord Tx;                      // transaction Scan (si elle a été soumise)
		bool bSiteTreated = false;        // ce scan a fait compter le site comme traité
		TxRecord CertificationTx;         // transaction Certification de l'aire du site
		AreaCm2 TreatedAreaCm2 = 0;

		bool IsAccepted() const { return Refusal == ScanRefusal::None; }
	};

	/** Scan côté hôte (la Vérité). Ne garde que ce qu'il faut pour l'idempotence
	 *  et la certification unique de chaque site ; l'économie reste la seule à
	 *  savoir ce qui est scanné (TxStatus::AlreadyScanned). */
	class HeritageScanAuthority
	{
	public:
		/** NextHostTxId : identifiants des commandes émises par l'hôte lui-même
		 *  (Certification), fournis par l'intégration (E0-12) pour partager la
		 *  séquence kNoPlayer avec les autres lots sans collision. */
		HeritageScanAuthority(const HeritageCatalog& Catalog, IEconomyAuthority& Economy,
			IGameEventSink* Events, std::function<CommandId()> NextHostTxId);

		ScanOutcome RequestScan(const ScanRequest& Request);

		bool IsSiteTreated(SiteId Site) const { return TreatedSites.count(Site) != 0; }

	private:
		const HeritageCatalog& Catalog;
		IEconomyAuthority& Economy;
		IGameEventSink* Events = nullptr;
		std::function<CommandId()> NextHostTxId;
		std::map<uint64_t, ScanOutcome> Done;   // CommandId::Key() -> issue d'origine
		std::set<SiteId> TreatedSites;
	};

	/** Entrée et sortie du rayon calme des sites, sur la machine du joueur. */
	class SiteProximityTracker
	{
	public:
		/** HysteresisM : on sort du site à QuietRadiusM + HysteresisM. */
		SiteProximityTracker(const HeritageCatalog& Catalog, IGameEventSink* Events, double HysteresisM = 5.0);

		/** À appeler à chaque mise à jour de la position du joueur. Renvoie le site
		 *  où se trouve le joueur après la mise à jour (0 si aucun). */
		SiteId Update(PlayerId Player, const Vec3d& Where, GameTimeMs TimeMs);

		SiteId CurrentSite(PlayerId Player) const;

	private:
		const HeritageCatalog& Catalog;
		IGameEventSink* Events = nullptr;
		double HysteresisM = 5.0;
		std::map<PlayerId, SiteId> Current;
	};
}
