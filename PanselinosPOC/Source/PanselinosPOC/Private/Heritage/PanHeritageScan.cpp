// Pansélinos - lot E0-8 : scan (hôte) et proximité des sites (local).
// Mode flottant strict : la distance de scan contrôlée par l'hôte ne dépend pas
// du mode /fp du module.
#include "Heritage/PanHeritageScan.h"

#include "../GroundPatch/PanFloatModel.h"

#include <utility>

PAN_FP_STRICT_BEGIN

namespace Pan::Heritage
{
	using namespace Pan::Contracts;

	namespace
	{
		/** Vrai si B est à moins de RangeM de A à l'horizontale (B ramené sur la
		 *  sphère de A : la hauteur du joueur ne compte pas). */
		bool WithinHorizontal(const Vec3d& A, const Vec3d& B, double RangeM)
		{
			ForbiddenZone Disc;
			Disc.Shape = ZoneShape::Circle;
			Disc.Center = A;
			Disc.RadiusM = RangeM;
			return ZoneContains(Disc, B);
		}
	}

	HeritageScanAuthority::HeritageScanAuthority(const HeritageCatalog& InCatalog, IEconomyAuthority& InEconomy,
		IGameEventSink* InEvents, std::function<CommandId()> InNextHostTxId)
		: Catalog(InCatalog)
		, Economy(InEconomy)
		, Events(InEvents)
		, NextHostTxId(std::move(InNextHostTxId))
	{
	}

	ScanOutcome HeritageScanAuthority::RequestScan(const ScanRequest& Request)
	{
		ScanOutcome Out;
		if (!Request.Id.IsValid())
		{
			Out.Refusal = ScanRefusal::Malformed;
			return Out;
		}
		// Idempotence : une commande déjà traitée renvoie son issue d'origine, sans
		// nouvel événement ni nouvelle certification.
		const auto Seen = Done.find(Request.Id.Key());
		if (Seen != Done.end()) return Seen->second;

		const ObjectInfo* Object = Catalog.FindObject(Request.Object);
		const SiteInfo* Site = Object ? Catalog.FindSite(Object->Base.Site) : nullptr;
		if (!Object || !Site)
		{
			Out.Refusal = ScanRefusal::UnknownObject;
		}
		else if (!Object->bScannable)
		{
			Out.Refusal = ScanRefusal::NotScannable;
		}
		else if (!WithinHorizontal(Object->Base.Where, Request.PlayerWhere, Site->ScanRangeM))
		{
			Out.Refusal = ScanRefusal::OutOfRange;
		}
		else
		{
			TxRequest Tx;
			Tx.Id = Request.Id;
			Tx.Kind = TxKind::Scan;
			Tx.Target = Object->Base.Object;
			Tx.Quantity = 1;
			Tx.TimeMs = Request.TimeMs;
			Out.Tx = Economy.Submit(Tx);
			if (!Out.Tx.IsAccepted())
			{
				Out.Refusal = ScanRefusal::Economy;
			}
			else
			{
				if (Events)
				{
					GameEvent E;
					E.Type = GameEventType::HeritageScanned;
					E.Player = Request.Id.Player;
					E.TimeMs = Request.TimeMs;
					E.Value = Out.Tx.Delta[Currency::Heritage];
					E.Ref = Object->Base.Object;
					E.bHasWhere = true;
					E.Where = Object->Base.Where;
					Events->OnGameEvent(E);
				}
				// Proposition (GDD §2.3, « un site balisé compte comme surface traitée ») :
				// le premier scan accepté d'un site certifie l'aire de son périmètre.
				if (TreatedSites.count(Site->Base.Site) == 0 && Site->TreatedAreaCm2 > 0 && NextHostTxId)
				{
					TxRequest Cert;
					Cert.Id = NextHostTxId();
					Cert.Kind = TxKind::Certification;
					Cert.Target = 0;
					Cert.Quantity = Site->TreatedAreaCm2;
					Cert.TimeMs = Request.TimeMs;
					Out.CertificationTx = Economy.Submit(Cert);
					if (Out.CertificationTx.IsAccepted())
					{
						TreatedSites.insert(Site->Base.Site);
						Out.bSiteTreated = true;
						Out.TreatedAreaCm2 = Site->TreatedAreaCm2;
					}
				}
			}
		}
		// Un refus local (portée, objet inconnu) n'est pas mémorisé : le joueur peut
		// renvoyer la même commande en s'approchant. Ce que l'économie a vu l'est.
		if (Out.Refusal == ScanRefusal::None || Out.Refusal == ScanRefusal::Economy)
		{
			Done.emplace(Request.Id.Key(), Out);
		}
		return Out;
	}

	SiteProximityTracker::SiteProximityTracker(const HeritageCatalog& InCatalog, IGameEventSink* InEvents, double InHysteresisM)
		: Catalog(InCatalog)
		, Events(InEvents)
		, HysteresisM(InHysteresisM > 0.0 ? InHysteresisM : 0.0)
	{
	}

	SiteId SiteProximityTracker::Update(PlayerId Player, const Vec3d& Where, GameTimeMs TimeMs)
	{
		SiteId& Cur = Current[Player];
		if (Cur != 0)
		{
			const SiteInfo* Site = Catalog.FindSite(Cur);
			bool bStill = false;
			if (Site)
			{
				ForbiddenZone Exit;
				Exit.Shape = ZoneShape::Circle;
				Exit.Center = Site->Base.Center;
				Exit.RadiusM = Site->Base.QuietRadiusM + HysteresisM;
				bStill = ZoneContains(Exit, Where);
			}
			if (bStill) return Cur;
			if (Events)
			{
				GameEvent E;
				E.Type = GameEventType::SiteLeft;
				E.Player = Player;
				E.TimeMs = TimeMs;
				E.Ref = Cur;
				E.bHasWhere = true;
				E.Where = Where;
				Events->OnGameEvent(E);
			}
			Cur = 0;
		}
		const SiteId Entered = Catalog.QuietSiteAt(Where);
		if (Entered != 0)
		{
			Cur = Entered;
			if (Events)
			{
				GameEvent E;
				E.Type = GameEventType::SiteApproached;
				E.Player = Player;
				E.TimeMs = TimeMs;
				E.Ref = Entered;
				E.bHasWhere = true;
				E.Where = Where;
				Events->OnGameEvent(E);
			}
		}
		return Cur;
	}

	SiteId SiteProximityTracker::CurrentSite(PlayerId Player) const
	{
		const auto It = Current.find(Player);
		return It == Current.end() ? 0 : It->second;
	}
}

PAN_FP_STRICT_END
