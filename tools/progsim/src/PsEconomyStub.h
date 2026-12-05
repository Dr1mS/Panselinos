// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
// Bouchon de l'économie (contrat 5, IEconomyAuthority) en attendant le cœur du
// lot E0-4. Le simulateur ne parle à l'économie que par l'interface des
// contrats : remplacer ce bouchon par le cœur de E0-4 ne demandera que de
// changer la ligne qui le crée dans RunOnce() (PsSim.cpp).
//
// Règles suivies (contrats E0-0, docs/contrats/ere0.md) :
// - vente : Crédits = floor(grammes × prix / 1000), le reste en grammes est perdu
//   (Proposition : le choix « perdu ou reporté » revient à E0-4 ; perdre est le
//   cas prudent pour l'équilibrage) ;
// - achat immédiat, sans capsule (réponse par défaut validée) ;
// - certification : l'hôte convertit les cm² nettoyés en Points, avec report du reste ;
// - commande déjà traitée : l'enregistrement d'origine, sans rien changer ;
//   commande refusée : rien ne change, rien au journal.
#pragma once

#include "PsBalance.h"

#include <map>
#include <set>

namespace Pan::ProgSim
{
	class EconomyStub final : public C::IEconomyAuthority
	{
	public:
		explicit EconomyStub(const Balance& InBalance);

		C::TxRecord Submit(const C::TxRequest& Request) override;
		C::WalletView GetWallet() const override;
		void GetMatrix(std::vector<C::MatrixNodeView>& Out) const override;
		C::ToolModifiers GetToolModifiers(C::ToolId Tool) const override;
		bool IsToolUnlocked(C::ToolId Tool) const override;
		bool IsMachineUnlocked(C::MachineId Machine) const override;
		uint64_t StateHash() const override;

	private:
		C::TxRecord Process(const C::TxRequest& Request);
		bool IsPurchased(size_t NodeIndex) const { return Purchased[NodeIndex]; }

		const Balance& Bal;
		C::CurrencyAmounts Balances;
		uint64_t LedgerSize = 0;
		std::vector<bool> Purchased;
		std::set<uint32_t> Scanned;
		int64_t CertificationCarryCm2 = 0;
		std::map<uint64_t, C::TxRecord> Processed; // par CommandId::Key()
	};
}
