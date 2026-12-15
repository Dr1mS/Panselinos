// Pansélinos - Trésorerie du hub (lot E0-22, sur l'économie du lot E0-4)
// Branche les achats de bâtiments du QG évolutif (lot E0-18 : balise de dépôt
// avancé, vestiaire) sur la Vérité de l'économie, par la nature de transaction
// TxKind::Build des contrats v1.2.
//
// Pan::Hq::HqAuthority valide d'abord ce qui dépend du terrain (état du QG,
// distance aux points de vente, sol propre, place libre), puis appelle
// IHqTreasury::Charge ; HqTreasury en fait une commande TxKind::Build sur le
// canal « transactions » du joueur (même CommandId) et la soumet à
// EconomyAuthority::Submit. D'où :
// - idempotence : rejouer la même commande renvoie l'issue d'origine, sans
//   second débit (le registre de la Vérité s'en charge, comme pour un achat) ;
// - le coût débité est celui de Data/Balance/hub_ere0.json, lu par
//   LoadBuildCostsFromJson, et non celui que le QG lit dans Data/Hq/qg_ere0.json :
//   si les deux diffèrent, la Vérité fait foi et l'écart est compté
//   (CostMismatches) ; tools/progsim/verifier_hub.py refuse cet écart en CI ;
// - l'enregistrement accepté entre au registre : la coop (E0-10) le diffuse à
//   tous les joueurs comme un achat, et chaque miroir le rejoue.
//
// C++17 pur, sans Unreal, sans flottant. Hôte seulement (la trésorerie d'un
// miroir client refuse en NotAuthority, comme EconomyAuthority::Submit).
#pragma once

#include "Economy/PanEconomyAuthority.h"
#include "Hq/PanHq.h"

namespace Pan::Economy
{
	/** BuildId du contrat 5 pour un bâtiment du QG : KeyToId(BuildKindKey(Kind)) ; 0 si None. */
	BuildId BuildIdOf(Pan::Hq::BuildKind Kind);

	class HqTreasury final : public Pan::Hq::IHqTreasury
	{
	public:
		/** Economy doit vivre plus longtemps que la trésorerie (non possédée). */
		explicit HqTreasury(EconomyAuthority& InEconomy) : Economy(InEconomy) {}

		/** Soumet TxKind::Build (Target = BuildIdOf(Kind), Quantity = 1) sous Id.
		 *  Cost est celui que le QG annonce : il ne sert qu'à compter les écarts. */
		TxStatus Charge(const CommandId& Id, Pan::Hq::BuildKind Kind, const CurrencyAmounts& Cost, GameTimeMs TimeMs) override;

		/** Dernier enregistrement rendu par la Vérité (LedgerIndex, variation). */
		const TxRecord& LastRecord() const { return Last; }
		/** Commandes dont le coût annoncé par le QG différait de celui du catalogue. */
		uint64_t CostMismatches() const { return Mismatches; }

	private:
		EconomyAuthority& Economy;
		TxRecord Last;
		uint64_t Mismatches = 0;
	};
}
