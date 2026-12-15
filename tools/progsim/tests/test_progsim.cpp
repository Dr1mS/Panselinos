// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5) : tests unitaires.
// Lecteur JSON, chargement des données, bouchon d'économie (règles du contrat 5),
// débits du GDD, déterminisme et vitesse du simulateur.
#include "PsBalance.h"
#include "PsEconomyStub.h"
#include "PsJson.h"
#include "PsSim.h"

#include <chrono>
#include <cstdlib>
#include <cstdio>
#include <string>

using namespace Pan::ProgSim;

namespace
{
	int Failures = 0;

	void Check(bool bCond, const char* What)
	{
		if (!bCond)
		{
			++Failures;
			std::printf("ECHEC %s\n", What);
		}
	}

	std::string RepoPath(const std::string& Rel) { return std::string(PAN_REPO_ROOT) + "/" + Rel; }

	void TestJson()
	{
		JsonValue V;
		std::string Err;
		Check(ParseJson("{\"a\": [1, -2, true, null, \"\\u00e9t\\u00e9\"], \"b\": {\"c\": 9007199254740993}}", V, Err), "json : document valide");
		Check(V["a"].Items.size() == 5 && V["a"].Items[1].Int == -2 && V["a"].Items[2].Bool, "json : tableau");
		Check(V["a"].Items[4].Str == "\xC3\xA9t\xC3\xA9", "json : échappement unicode");
		Check(V["b"]["c"].Int == 9007199254740993LL, "json : entier 64 bits exact");
		Check(V["absent"].Kind == JsonValue::Type::Null, "json : membre absent");
		Check(!ParseJson("{\"a\": 1.5}", V, Err), "json : flottant refusé");
		Check(!ParseJson("{\"a\": 1, \"a\": 2}", V, Err), "json : clé en double refusée");
		Check(!ParseJson("{\"a\": 1} x", V, Err), "json : texte après la valeur refusé");
		Check(!ParseJson("[1, 2", V, Err), "json : tableau non fermé refusé");
		Check(!ParseJson("{\"a\": 99999999999999999999}", V, Err), "json : dépassement refusé");
	}

	void TestBalanceFiles(Balance& Bal)
	{
		std::string Err;
		Check(LoadBalance(RepoPath("PanselinosPOC/Data/Balance/ere0.json"), Bal, Err), ("chargement de Data/Balance/ere0.json : " + Err).c_str());
		Balance Example;
		Check(LoadBalance(RepoPath("docs/contrats/exemples/balance_ere0.exemple.json"), Example, Err), ("chargement de l'exemple des contrats : " + Err).c_str());

		// Largeurs de base : celles du GDD §3.4.1 (kGddEra0Tools des contrats). La vitesse
		// de tête est le plafond de la pleine largeur : au moins celle du GDD, et au moins
		// la marche (3,5 m/s) depuis la décision du 15 décembre 2026 (toute la largeur,
		// même en marchant).
		for (const C::GddToolReference& G : C::kGddEra0Tools)
		{
			const C::ToolSpec& S = Bal.Tool(G.Tool).Base;
			Check(S.WidthMm == G.WidthMm, "largeurs de base = GDD §3.4.1");
			Check(S.HeadSpeedMmPerS >= G.HeadSpeedMmPerS && S.HeadSpeedMmPerS >= 3500, "vitesse de tête : au moins le GDD et la marche");
		}
		Check(Bal.Tool(C::ToolId::Toothbrush).bUnlockedAtStart, "la brosse à dents est fournie");
		Check(Bal.FinalNode() >= 0, "un nœud débloque l'autolaveuse");
	}

	C::TxRequest Tx(C::PlayerId P, uint32_t Seq, C::TxKind K, uint32_t Target, int64_t Q)
	{
		C::TxRequest R;
		R.Id = { P, Seq };
		R.Kind = K;
		R.Target = Target;
		R.Quantity = Q;
		return R;
	}

	void TestEconomy(const Balance& Bal)
	{
		EconomyStub Eco(Bal);
		const uint32_t Dust = uint32_t(C::ProductId::RawDust);
		const C::MatrixNodeId First = Bal.Matrix[0].Id; // balayette
		const int64_t Price = Bal.RawDustPriceCreditsPerKg;

		// Vente : floor(g × prix / 1000).
		C::TxRecord S1 = Eco.Submit(Tx(1, 1, C::TxKind::Sale, Dust, 12345));
		Check(S1.IsAccepted() && S1.Delta[C::Currency::Credits] == 12345 * Price / 1000 && S1.LedgerIndex == 1, "vente : crédits = floor(g × prix / 1000)");
		// Idempotence : même commande, même enregistrement, rien ne change.
		C::TxRecord S1b = Eco.Submit(Tx(1, 1, C::TxKind::Sale, Dust, 12345));
		Check(S1b.LedgerIndex == S1.LedgerIndex && Eco.GetWallet().LedgerSize == 1, "vente : commande en double sans effet");
		Check(!Eco.Submit(Tx(1, 2, C::TxKind::Sale, 99, 10)).IsAccepted(), "vente : produit inconnu refusé");
		Check(!Eco.Submit(Tx(1, 3, C::TxKind::Sale, Dust, 0)).IsAccepted(), "vente : quantité nulle refusée");

		// Achat : prérequis, fonds, déjà possédé.
		int Second = -1;
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
			if (!Bal.Matrix[I].Requires.empty())
				Second = int(I);
		uint64_t Before = Eco.StateHash();
		C::TxRecord Locked = Eco.Submit(Tx(2, 1, C::TxKind::Purchase, Bal.Matrix[size_t(Second)].Id, 1));
		Check(Locked.Status == C::TxStatus::Locked && Locked.LedgerIndex == 0 && Eco.StateHash() == Before, "achat : prérequis manquant refusé sans effet");
		EconomyStub Poor(Bal);
		Check(Poor.Submit(Tx(2, 1, C::TxKind::Purchase, First, 1)).Status == C::TxStatus::InsufficientFunds, "achat : fonds insuffisants refusé");
		int64_t Credits = Eco.GetWallet().Balances[C::Currency::Credits];
		C::TxRecord Buy = Eco.Submit(Tx(2, 2, C::TxKind::Purchase, First, 1));
		Check(Buy.IsAccepted() && Eco.GetWallet().Balances[C::Currency::Credits] == Credits - Bal.Matrix[0].Cost[C::Currency::Credits], "achat : coût débité");
		Check(Eco.IsToolUnlocked(C::ToolId::HandBroom), "achat : balayette débloquée");
		Check(Eco.Submit(Tx(3, 1, C::TxKind::Purchase, First, 1)).Status == C::TxStatus::AlreadyOwned, "achat : nœud déjà possédé refusé");
		Check(Eco.Submit(Tx(2, 2, C::TxKind::Purchase, First, 1)).LedgerIndex == Buy.LedgerIndex, "achat : renvoi idempotent");

		// Certification : émise par l'hôte, report du reste.
		const int64_t Per = Bal.Cm2PerCertificationPoint;
		Check(Eco.Submit(Tx(0, 1, C::TxKind::Certification, 0, Per + Per / 2)).Delta[C::Currency::Certification] == 1, "certification : 1,5 point -> 1");
		Check(Eco.Submit(Tx(0, 2, C::TxKind::Certification, 0, Per / 2)).Delta[C::Currency::Certification] == 1, "certification : reste reporté");
		Check(Eco.Submit(Tx(4, 1, C::TxKind::Certification, 0, Per)).Status == C::TxStatus::NotAuthority, "certification : réservée à l'hôte");

		// Scan : une fois par objet.
		Check(Eco.Submit(Tx(4, 2, C::TxKind::Scan, 42, 1)).Delta[C::Currency::Heritage] == Bal.DossiersPerScan, "scan : Dossier reçu");
		Check(Eco.Submit(Tx(5, 1, C::TxKind::Scan, 42, 1)).Status == C::TxStatus::AlreadyScanned, "scan : objet déjà scanné");

		// Rejouer le même journal donne la même empreinte.
		EconomyStub Replay(Bal);
		Replay.Submit(Tx(1, 1, C::TxKind::Sale, Dust, 12345));
		Replay.Submit(Tx(2, 2, C::TxKind::Purchase, First, 1));
		Replay.Submit(Tx(0, 1, C::TxKind::Certification, 0, Per + Per / 2));
		Replay.Submit(Tx(0, 2, C::TxKind::Certification, 0, Per / 2));
		Replay.Submit(Tx(4, 2, C::TxKind::Scan, 42, 1));
		Check(Replay.StateHash() == Eco.StateHash(), "économie : même journal, même empreinte");
	}

	void TestSimulation(const Balance& Bal)
	{
		SimConfig Cfg;
		std::string Err;
		Check(LoadSimConfig(RepoPath("tools/progsim/profils.json"), Cfg, Err), ("chargement de profils.json : " + Err).c_str());
		const Scenario* Ref = Cfg.FindScenario("appliques_4");
		Check(Ref != nullptr, "scénario de référence présent");
		if (!Ref)
			return;
		std::vector<const BotProfile*> Players;
		for (const std::string& P : Ref->Profiles)
			Players.push_back(Cfg.FindProfile(P));

		auto T0 = std::chrono::steady_clock::now();
		RunResult A = RunOnce(Bal, Cfg, Players, 7);
		double Ms = double(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - T0).count()) / 1000.0;
		RunResult B = RunOnce(Bal, Cfg, Players, 7);
		RunResult Other = RunOnce(Bal, Cfg, Players, 8);
		std::printf("partie de 4 joueurs jusqu'à %s simulée en %.1f ms\n", FormatMinutes(A.EndMs).c_str(), Ms);
		Check(A.FinalMs >= 0, "la partie de référence atteint l'autolaveuse");
		Check(A.EndMs >= 2 * 3600 * 1000 - 10 * 60 * 1000 || A.FinalMs >= 0, "la partie couvre les 2 h");
		Check(Ms < 1000.0, "2 h simulées en moins d'une seconde");
		Check(A.Hash == B.Hash && A.Unlocks.size() == B.Unlocks.size(), "même graine, même partie");
		Check(A.Hash != Other.Hash, "graines différentes, parties différentes");

		// Achats dans l'ordre des prérequis, autolaveuse en dernier.
		bool bOrdered = true;
		std::vector<bool> Owned(Bal.Matrix.size(), false);
		for (const UnlockEvent& U : A.Unlocks)
		{
			for (const std::string& R : Bal.Matrix[size_t(U.NodeIndex)].Requires)
				bOrdered = bOrdered && Owned[size_t(Bal.FindNode(R))];
			Owned[size_t(U.NodeIndex)] = true;
		}
		Check(bOrdered && !A.Unlocks.empty() && A.Unlocks.back().NodeIndex == Bal.FinalNode(), "achats dans l'ordre des prérequis, autolaveuse en dernier");

		// La surface d'équipe est la somme des joueurs.
		int64_t Sum = 0;
		for (int64_t P : A.PlayerCm2)
			Sum += P;
		Check(std::llabs(Sum - A.TeamCm2) <= int64_t(A.PlayerCm2.size()), "surface d'équipe = somme des joueurs");
	}
}

int main()
{
	TestJson();
	Balance Bal;
	TestBalanceFiles(Bal);
	if (Failures == 0)
	{
		TestEconomy(Bal);
		TestSimulation(Bal);
	}
	if (Failures == 0)
		std::printf("OK\n");
	else
		std::printf("%d ECHEC(S)\n", Failures);
	return Failures == 0 ? 0 : 1;
}
