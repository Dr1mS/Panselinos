// Pansélinos - tests du lot E0-13 (menu de test, Proposition) : en coop.
// Monde de test de la coop (tools/coop/coop_world.h, lot E0-10) : un hôte avec
// son joueur et deux joueurs distants à 75 ms. Les commandes du menu sont
// exécutées sur l'hôte (DevHost) ; on vérifie que ce qu'elles changent arrive
// aux joueurs par la coop, sans désynchronisation.
#include "DevMenu/PanDevMenuCore.h"

#include "coop_world.h"

#include <cstdio>

using namespace CoopWorld;
using namespace Pan::DevMenu;
using Pan::Contracts::Currency;

namespace
{
	void Walk(World& W, int Steps)
	{
		for (int I = 0; I < Steps; ++I)
		{
			const double Step = 0.4 * double(World::kDtMs) / 1000.0;
			if (W.LocalDo.bClean) W.LocalFeet = CoopScenario::Move(W.LocalFeet, 0.0, Step);
			for (auto& C : W.Clients)
			{
				if (C->Do.bClean) C->Feet = CoopScenario::Move(C->Feet, 0.0, Step);
			}
			W.Step();
		}
	}

	bool MirrorsMatch(const World& W)
	{
		for (const auto& C : W.Clients)
		{
			if (C->Mirror.StateHash() != W.Economy.StateHash()) return false;
		}
		return true;
	}

	Pan::DevMenu::HostCores CoresOf(World& W)
	{
		Pan::DevMenu::HostCores Cores;
		Cores.Economy = &W.Economy;
		Cores.Tools = &W.HostTools;
		Cores.Mask = &W.HostMask;
		return Cores;
	}
}

int main()
{
	const Balance B(PAN_BALANCE_DATA);
	Check(B.bOk, "équilibrage lisible");
	if (!B.bOk) return 1;

	World W(B, NetParams{}, 1234);
	W.AddLocalPlayer(1001, CoopScenario::Ground(0.0, 0.0));
	Client& C1 = W.AddClient(2002, CoopScenario::Ground(6.0, 0.0));
	Client& C2 = W.AddClient(3003, CoopScenario::Ground(-6.0, 0.0));
	C1.Feet = CoopScenario::Ground(6.0, 0.0);
	C2.Feet = CoopScenario::Ground(-6.0, 0.0);
	W.LocalFeet = CoopScenario::Ground(0.0, 0.0);
	W.RunUntil(2000);
	Check(C1.Session->IsReady() && C2.Session->IsReady(), "deux joueurs arrivés");

	DevHost Dev(CoresOf(W));

	// 1. Crédits : une vente de l'hôte, rejouée par chaque miroir.
	Result R = Dev.Execute(Command{ CommandKind::GrantCredits, 100000, 0, 0, {} }, W.Now);
	Check(R.Status == ResultStatus::Ok, "crédits sur l'hôte");
	W.RunUntil(W.Now + 1000);
	Check(MirrorsMatch(W), "miroirs identiques après les crédits");
	Check(C1.Mirror.GetWallet().Balances[Currency::Credits] >= 100000, "le client voit les crédits");

	// 2. Matrice sans l'autolaveuse : les clients débloquent les outils par le registre.
	R = Dev.Execute(Command{ CommandKind::BuyAll, 0, 0, 0, {} }, W.Now);
	Check(R.Status == ResultStatus::Ok, "Matrice achetée sur l'hôte");
	W.RunUntil(W.Now + 1000);
	Check(MirrorsMatch(W), "miroirs identiques après la Matrice");
	Check(C1.Tools && C1.Tools->Catalog().IsUnlocked(ToolId::BackpackVacuum), "aspirateur débloqué chez le client");
	Check(C1.Tools && C1.Tools->Equipped() == ToolId::BackpackVacuum, "aspirateur équipé tout seul (E0-3)");

	// 3. Réserve sans fin : tout le monde nettoie, aucune réserve ne se remplit.
	Dev.Execute(Command{ CommandKind::SetEndlessReserve, 1, 0, 0, {} }, W.Now);
	const Amount CreditsBefore = W.Economy.GetWallet().Balances[Currency::Credits];
	W.LocalDo.bClean = C1.Do.bClean = C2.Do.bClean = true;
	bool bEverFull = false;
	for (int I = 0; I < 400; ++I)
	{
		Walk(W, 1);
		Dev.Tick(W.Now);
		for (PlayerId P = 1; P <= 4; ++P)
		{
			const Pan::CleaningTools::Reserve* Res = W.HostTools.FindReserve(P);
			if (Res && Res->IsFull()) bEverFull = true;
		}
	}
	Check(!bEverFull, "réserve sans fin : jamais pleine sur l'hôte");
	Check(C1.StrokesAccepted > 50 && C2.StrokesAccepted > 50, "les clients nettoient");
	Check(W.Economy.GetWallet().Balances[Currency::Credits] > CreditsBefore, "la poussière est vendue à mesure");
	W.LocalDo.bClean = C1.Do.bClean = C2.Do.bClean = false;
	W.RunUntil(W.Now + 1500);
	Check(MirrorsMatch(W), "miroirs identiques après les ventes à mesure");
	Dev.Execute(Command{ CommandKind::SetEndlessReserve, 0, 0, 0, {} }, W.Now);

	// 4. Aperçu de l'autolaveuse : l'hôte accepte 1,5 m de large.
	Dev.Execute(Command{ CommandKind::SetToolOverride, int64_t(ToolId::BackpackVacuum), 1500, 2000, {} }, W.Now);
	ApplyOverrides(C1.Tools->MutableCatalog(), Dev.Overrides());
	const Pan::Contracts::StrokeLimits L = W.HostTools.LimitsFor(C1.Session->Player(), ToolId::BackpackVacuum);
	// Au millième de la base près (multiplicateurs en millièmes, tête de base à 3,5 m/s).
	Check(L.MaxWidthMm == 1500 && L.MaxHeadSpeedMmPerS >= 1996 && L.MaxHeadSpeedMmPerS <= 2004, "limites de l'hôte : autolaveuse");
	const uint64_t AcceptedBefore = C1.StrokesAccepted;
	Dev.Execute(Command{ CommandKind::EmptyReserves, 0, 0, 0, {} }, W.Now);
	C1.Do.bClean = true;
	Walk(W, 60);
	C1.Do.bClean = false;
	W.RunUntil(W.Now + 1000);
	Check(C1.StrokesAccepted > AcceptedBefore, "passages larges acceptés");
	Check(C1.OutOfReach == 0, "aucun passage hors de portée");
	Check(W.TileMismatches(C1) == 0 && W.TileMismatches(C2) == 0, "masques identiques après l'aperçu");

	// 5. Sol à neuf sous C1 : l'hôte remet ses tuiles à neuf, les clients se recalent.
	const Pan::Contracts::MaskTileId Tile = Pan::Cleanliness::CleanlinessAuthority::TileIdAt(C1.Feet);
	const uint64_t Dirty = W.HostMask.TileHash(Tile);
	R = Dev.Execute(Command{ CommandKind::ResetMaskNear, 10, 0, 0, C1.Feet }, W.Now);
	Check(R.Count >= 1 && W.HostMask.TileHash(Tile) != Dirty, "tuile de l'hôte remise à neuf");
	W.RunUntil(W.Now + 6000);
	const size_t IdleMismatch = W.TileMismatches(C1) + W.TileMismatches(C2);
	std::printf("Sol à neuf : %zu tuile(s) encore différente(s) chez les clients après 6 s sans nettoyer\n", IdleMismatch);
	C1.Do.bClean = true;
	Walk(W, 60);
	C1.Do.bClean = false;
	W.RunUntil(W.Now + 6000);
	const size_t AfterMismatch = W.TileMismatches(C1) + W.TileMismatches(C2);
	std::printf("Sol à neuf : %zu tuile(s) différente(s) après un nouveau passage et 6 s (tuiles pas retouchées)\n", AfterMismatch);
	// Limite connue (README) : la coop ne contrôle que les tuiles touchées par un
	// passage. La tuile où l'on renettoie se recale ; les autres attendent un passage.
	const Pan::Contracts::MaskTileId Under = Pan::Cleanliness::CleanlinessAuthority::TileIdAt(C1.Feet);
	Check(C1.Session->HoldsTile(Under) && C1.Mask.TileHash(Under) == W.HostMask.TileHash(Under), "C1 recalé sur la tuile qu'il renettoie");
	Check(!C2.Session->HoldsTile(Under) || C2.Mask.TileHash(Under) == W.HostMask.TileHash(Under), "C2 recalé sur cette tuile");
	// Pas plus de tuiles différentes après le passage : selon la vitesse des outils
	// (Data/Balance), les tuiles encore différentes peuvent toutes être hors du trajet.
	Check(AfterMismatch <= IdleMismatch, "pas plus de tuiles différentes après le passage");
	Check(MirrorsMatch(W), "miroirs identiques à la fin");

	std::printf("EMPREINTE devmenu_coop=%016llx\n",
		static_cast<unsigned long long>(Pan::Contracts::HashU64(W.Economy.StateHash(), W.HostTools.StateHash())));
	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
