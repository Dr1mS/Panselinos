// Pansélinos - tests du lot E0-10 : parties simulées avec les vrais cœurs.
//
// 1. Partie à 4 (hôte + 3 joueurs), réseau à 75 ms par trajet, 20 ms de gigue,
//    1 % de pertes : nettoyage, achats simultanés, dépôt, un joueur qui arrive
//    en cours de partie, une zone nettoyée loin puis visitée par un autre
//    joueur (tuiles au repos chez l'hôte, envoyées à la demande). Vérifie les
//    masques tuile par tuile, l'économie, les cumuls ; mesure le délai
//    d'affichage du passage d'un autre joueur et le débit reçu.
// 2. Même partie à 150 ms par trajet (mesures seulement).
// 3. 1 000 achats simultanés à 4, chaque commande envoyée deux fois.
//
// Écrit « EMPREINTE coop=<hex> » (partie 1) : mêmes octets partout.
#include "coop_world.h"

#include <cinttypes>

using namespace CoopWorld;

namespace
{
	struct GameReport
	{
		Latency Visible;
		Latency Confirm;
		double DownKiBPerS = 0.0;     // reçu par joueur, moyenne sur la fenêtre à 4
		double DownMaxKiBPerS = 0.0;  // le joueur qui reçoit le plus
		double UpKiBPerS = 0.0;
		uint64_t Hash = 0;
		uint64_t JoinBytes = 0;       // reçu par le joueur arrivé en cours de partie, jusqu'à ses tuiles complètes
		GameTimeMs JoinMs = 0;        // de son Hello à sa dernière tuile
		GameTimeMs FarMs = 0;         // de l'arrivée dans la zone lointaine à ses tuiles complètes
		uint64_t TileResyncs = 0;
		uint64_t ReplayOther = 0;
	};

	void SetCleaning(World& W, bool bClean)
	{
		W.LocalDo.bClean = bClean;
		for (auto& C : W.Clients) C->Do.bClean = bClean;
	}

	/** Avance chacun vers le nord à 0,3 m/s pendant qu'il nettoie (rangs parallèles). */
	void Walk(World& W)
	{
		const double Step = 0.3 * World::kDtMs / 1000.0;
		if (W.LocalDo.bClean) W.LocalFeet = CoopScenario::Move(W.LocalFeet, 0.0, Step);
		for (auto& C : W.Clients)
		{
			if (C->Do.bClean) C->Feet = CoopScenario::Move(C->Feet, 0.0, Step);
		}
	}

	void RunWalking(World& W, GameTimeMs Until)
	{
		while (W.Now < Until)
		{
			Walk(W);
			W.Step();
		}
	}

	/** Attend que le joueur ait toutes ses tuiles ; renvoie l'instant. */
	GameTimeMs WaitTiles(World& W, Client& C, GameTimeMs Limit)
	{
		while (W.Now < Limit && (!C.Session->IsReady() || C.Session->TilesAwaited() > 0))
		{
			Walk(W);
			W.Step();
		}
		return W.Now;
	}

	MatrixNodeId Node(const char* Key) { return KeyToId(Key); }

	void SendPurchase(Client& C, MatrixNodeId Target, GameTimeMs Now, bool bTwice)
	{
		TxRequest R;
		R.Id.Seq = C.Session->AllocateTxSeq();
		R.Kind = TxKind::Purchase;
		R.Target = Target;
		R.Quantity = 1;
		R.TimeMs = Now;
		C.Session->SendTx(R);
		if (bTwice) C.Session->SendTx(R);  // renvoi de la même commande : même CommandId
	}

	uint64_t TotalDown(const World& W)
	{
		uint64_t N = 0;
		for (const auto& C : W.Clients) N += C->Down.Bytes;
		return N;
	}

	GameReport PlayGame(const Balance& B, const NetParams& Net, bool bChecks)
	{
		GameReport Rep;
		World W(B, Net, 20261205);
		W.AddLocalPlayer(1000, CoopScenario::Ground(0.0, 0.0));
		Client& C1 = W.AddClient(2001, CoopScenario::Ground(4.0, 0.0));
		Client& C2 = W.AddClient(2002, CoopScenario::Ground(-4.0, 0.0));
		W.RunUntil(1000);
		if (bChecks) Check(C1.Session->IsReady() && C2.Session->IsReady(), "partie : deux joueurs prêts");

		// L'équipe a de quoi acheter (vente faite par l'hôte, comme le dépôt).
		W.Economy.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), 1000000, W.Now);
		W.RunUntil(2000);
		// Achat simultané du même nœud par deux joueurs, chacun envoyé deux fois.
		SendPurchase(C1, Node("balayette"), W.Now, true);
		SendPurchase(C2, Node("balayette"), W.Now, true);
		W.RunUntil(3000);
		SendPurchase(C2, Node("balai_brosse"), W.Now, false);
		SetCleaning(W, true);
		RunWalking(W, 10000);

		// Arrivée en cours de partie, au milieu des traces.
		const uint64_t Before = 0;
		Client& C3 = W.AddClient(2003, CoopScenario::Ground(0.0, 2.0));
		const GameTimeMs JoinStart = W.Now;
		const GameTimeMs JoinDone = WaitTiles(W, C3, 20000);
		Rep.JoinMs = JoinDone - JoinStart;
		Rep.JoinBytes = C3.Down.Bytes - Before;
		// Pause d'une seconde : les passages encore en route arrivent, puis on compare.
		SetCleaning(W, false);
		W.RunUntil(W.Now + 1000);
		if (bChecks)
		{
			size_t Compared = 0;
			const size_t Bad = W.TileMismatches(C3, &Compared);
			std::printf("arrivée en cours de partie : %zu tuiles en %" PRId64 " ms, %" PRIu64 " octets ; %zu différentes de l'hôte\n",
				Compared, Rep.JoinMs, Rep.JoinBytes, Bad);
			Check(Compared > 50 && Bad == 0, "arrivée : masque identique à l'hôte, tuile par tuile");
			Check(C3.Mirror.StateHash() == W.Economy.StateHash(), "arrivée : économie identique à l'hôte");
		}
		SetCleaning(W, true);
		RunWalking(W, 15000);

		// Fenêtre de mesure : 4 joueurs qui nettoient.
		W.bMeasure = true;
		const uint64_t Down0 = TotalDown(W);
		std::vector<uint64_t> PerClient0;
		for (const auto& C : W.Clients) PerClient0.push_back(C->Down.Bytes);
		uint64_t Up0 = 0;
		for (const auto& C : W.Clients) Up0 += C->Up.Bytes;
		RunWalking(W, 20000);

		// Dépôt : C1 va au dépôt, vide sa réserve, revient.
		const Vec3d C1Back = C1.Feet;
		C1.Do.bClean = false;
		C1.Feet = CoopScenario::Ground(0.0, -18.0);
		RunWalking(W, 20500);
		UnloadMsg U;
		U.Id.Seq = C1.Session->AllocateTxSeq();
		U.Depot = KeyToId("depot_test");
		U.TimeMs = W.Now;
		C1.Session->SendUnload(U);
		RunWalking(W, 21500);
		C1.Feet = C1Back;
		C1.Do.bClean = true;
		RunWalking(W, 25000);
		const double Window = 10.0;
		Rep.DownKiBPerS = double(TotalDown(W) - Down0) / double(W.Clients.size()) / 1024.0 / Window;
		for (size_t I = 0; I < W.Clients.size(); ++I)
		{
			Rep.DownMaxKiBPerS = std::max(Rep.DownMaxKiBPerS, double(W.Clients[I]->Down.Bytes - PerClient0[I]) / 1024.0 / Window);
		}
		uint64_t Up1 = 0;
		for (const auto& C : W.Clients) Up1 += C->Up.Bytes;
		Rep.UpKiBPerS = double(Up1 - Up0) / double(W.Clients.size()) / 1024.0 / Window;
		W.bMeasure = false;
		Rep.Visible = W.Visible;
		Rep.Confirm = W.Confirm;

		if (bChecks)
		{
			Check(!C1.Unloads.empty() && C1.Unloads.back().Status == UnloadStatusWire::Accepted && C1.Unloads.back().DepositedG > 0,
				"dépôt : réserve vidée à l'hôte");
			Check(C1.Unloads.empty() || C1.Unloads.back().ReserveG == 0, "dépôt : réserve à zéro renvoyée au joueur");
		}

		// Zone lointaine : C1 nettoie à 850 m, puis revient ; l'hôte met ces tuiles au repos.
		const Vec3d Far = CoopScenario::Ground(800.0, 300.0);
		C1.Feet = Far;
		RunWalking(W, 36000);
		C1.Feet = CoopScenario::Ground(4.0, 10.0);
		RunWalking(W, 40000);
		std::vector<MaskTileId> HostFar;
		W.HostMask.TilesNear(Far, 30.0, HostFar);
		if (bChecks) Check(HostFar.empty(), "zone lointaine : plus chargée chez l'hôte (au repos)");

		// C2 y va : ses tuiles arrivent à la demande, avec les traces de C1.
		C2.Do.bClean = false;
		C2.Feet = CoopScenario::Move(Far, 0.0, 3.0);
		const GameTimeMs FarStart = W.Now;
		W.Step();
		Rep.FarMs = WaitTiles(W, C2, 50000) - FarStart;
		if (bChecks)
		{
			size_t Compared = 0;
			const size_t Bad = W.TileMismatches(C2, &Compared);
			std::vector<MaskTileId> Near;
			C2.Mask.TilesNear(Far, 5.0, Near);
			bool bTraces = false;
			std::vector<uint8_t> Texels(static_cast<size_t>(Pan::Cleanliness::kTileBytes));
			for (const MaskTileId T : Near)
			{
				C2.Mask.CopyTexels(T, 0, 0, Pan::Cleanliness::kTexelsPerSide, Pan::Cleanliness::kTexelsPerSide, Texels.data());
				for (const uint8_t V : Texels) bTraces = bTraces || V != 0;
			}
			std::printf("zone nettoyée avant l'arrivée : %zu tuiles en %" PRId64 " ms ; %zu différentes de l'hôte\n", Compared, Rep.FarMs, Bad);
			Check(bTraces, "zone lointaine : les traces de C1 sont chez C2");
			Check(Compared > 50 && Bad == 0, "zone lointaine : masque identique à l'hôte, tuile par tuile");
		}
		C2.Do.bClean = true;
		RunWalking(W, 50000);

		// Fin : tout le monde s'arrête, le canal se vide.
		SetCleaning(W, false);
		W.RunUntil(56000);

		if (bChecks)
		{
			for (auto& Ptr : W.Clients)
			{
				Client& C = *Ptr;
				size_t Compared = 0;
				const size_t Bad = W.TileMismatches(C, &Compared);
				char Msg[160];
				std::snprintf(Msg, sizeof(Msg), "fin : masque du joueur %u identique à l'hôte (%zu tuiles, %zu différentes)", C.Session->Player(), Compared, Bad);
				Check(Bad == 0 && Compared > 0, Msg);
				Check(C.Mirror.StateHash() == W.Economy.StateHash(), "fin : économie du joueur identique à la Vérité");
				Check(C.Session->TeamCleanedCm2() == W.HostMask.TeamCleanedCm2(), "fin : cumul de l'équipe identique");
				// Cumul de la cellule du joueur : celui de l'hôte.
				const CellId Cell = CellIdAt(C.Feet);
				CellView Mine, Host;
				const bool bMine = C.Mask.GetCellView(Cell, Mine);
				const bool bHost = W.HostMask.GetCellView(Cell, Host);
				Check(bMine && bHost && Mine.CleanedCm2 == Host.CleanedCm2, "fin : cumul de la cellule identique");
				Rep.TileResyncs += C.Session->Stats().TileResyncs;
				Rep.ReplayOther += C.Session->Stats().ReplayOtherRefusal;
				std::printf("joueur %u : %" PRIu64 " tuiles reçues, %" PRIu64 " contrôles bons, %" PRIu64 " redemandées, %" PRIu64 " passages rejoués dont %" PRIu64 " hors tuiles et %" PRIu64 " autres refus\n",
					C.Session->Player(), C.Session->Stats().TilesReceived, C.Session->Stats().TileChecksOk, C.Session->Stats().TileResyncs,
					C.Session->Stats().StrokesReplayed, C.Session->Stats().ReplayNotLoaded, C.Session->Stats().ReplayOtherRefusal);
				Check(C.Session->Stats().BadMessages == 0, "fin : aucun message illisible chez le joueur");
			}
			Check(W.Host->Stats().BadMessages == 0 && W.Host->Stats().Spoofed == 0, "fin : aucun message illisible chez l'hôte");
			// Un seul achat de « balayette » malgré 4 envois.
			int Brooms = 0;
			for (const TxRecord& R : W.Economy.GetLedger())
			{
				if (R.Request.Kind == TxKind::Purchase && R.Request.Target == Node("balayette")) ++Brooms;
			}
			Check(Brooms == 1, "achat simultané : un seul achat du même nœud");
			Check(W.Economy.IsNodePurchased(Node("balai_brosse")), "achat : balai-brosse débloqué");
			Check(C2.Tools && C2.Tools->Equipped() == ToolId::PushBroom, "achat : le balai-brosse s'équipe chez le joueur");
			Check(W.HostMask.TeamCleanedCm2() > 20 * kCm2PerM2, "partie : plus de 20 m² nettoyés");
			std::printf("partie : %.1f m² nettoyés, %zu enregistrements au registre, %" PRIu64 " passages acceptés, %" PRIu64 " diffusés, %" PRIu64 " filtrés\n",
				double(W.HostMask.TeamCleanedCm2()) / double(kCm2PerM2), W.Economy.GetLedger().size(), W.Host->Stats().StrokesAccepted,
				W.Host->Stats().StrokesSent, W.Host->Stats().StrokesFiltered);
		}

		uint64_t H = kFnvOffset;
		H = HashU64(H, W.HostMask.StateHash());
		H = HashU64(H, W.Economy.StateHash());
		H = HashU64(H, W.HostTools.StateHash());
		H = HashU64(H, W.Host->StateHash());
		for (const auto& C : W.Clients)
		{
			H = HashU64(H, C->Mask.MaskHash());
			H = HashU64(H, C->Mirror.StateHash());
		}
		Rep.Hash = H;
		return Rep;
	}

	void PrintReport(const char* Name, const GameReport& R)
	{
		std::printf("%s : passage d'un autre joueur affiché en %" PRId64 " ms (médiane), %" PRId64 " ms (95 %%), %" PRId64 " ms (99 %%), %" PRId64 " ms (max), %zu mesures\n",
			Name, R.Visible.Percentile(50), R.Visible.Percentile(95), R.Visible.Percentile(99), R.Visible.Percentile(100), R.Visible.Samples.size());
		std::printf("%s : son propre passage confirmé par l'hôte en %" PRId64 " ms (médiane), %" PRId64 " ms (95 %%), %" PRId64 " ms (99 %%), %" PRId64 " ms (max)\n",
			Name, R.Confirm.Percentile(50), R.Confirm.Percentile(95), R.Confirm.Percentile(99), R.Confirm.Percentile(100));
		std::printf("%s : reçu par joueur à 4 qui nettoient %.2f Kio/s en moyenne, %.2f Kio/s au plus ; envoyé %.2f Kio/s\n",
			Name, R.DownKiBPerS, R.DownMaxKiBPerS, R.UpKiBPerS);
	}

	void ThousandPurchases(const Balance& B)
	{
		NetParams Net;
		Net.OneWayMs = 75;
		Net.JitterMs = 20;
		Net.LossPermil = 10;
		World W(B, Net, 4242);
		W.AddLocalPlayer(1000, CoopScenario::Ground(0.0, 0.0));
		std::vector<Client*> Players;
		for (int I = 0; I < 3; ++I) Players.push_back(&W.AddClient(3000 + uint64_t(I), CoopScenario::Ground(3.0 * (I + 1), 0.0)));
		W.RunUntil(1500);
		W.Economy.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), 100000000, W.Now);
		W.Economy.SubmitAsHost(TxKind::Certification, 0, 1000000000, W.Now);
		W.Economy.SubmitAsHost(TxKind::Scan, KeyToId("objet_test"), 1, W.Now);
		std::vector<MatrixNodeView> Nodes;
		W.Economy.GetMatrix(Nodes);
		Rng R(99);
		int Sent = 0, Commands = 0;
		uint32_t LocalSeq = W.Host->NextTxSeq(W.LocalId);
		int LocalAccepted = 0;
		while (Sent < 1000)
		{
			// À chaque trame, chaque joueur (hôte compris) lance un achat au hasard ; les joueurs distants l'envoient deux fois.
			for (Client* C : Players)
			{
				SendPurchase(*C, Nodes[R.Below(uint32_t(Nodes.size()))].Node, W.Now, true);
				++Sent;
				++Commands;
			}
			TxRequest L;
			L.Id = CommandId{ W.LocalId, LocalSeq++ };
			L.Kind = TxKind::Purchase;
			L.Target = Nodes[R.Below(uint32_t(Nodes.size()))].Node;
			L.Quantity = 1;
			L.TimeMs = W.Now;
			LocalAccepted += W.Host->SubmitLocalTx(L, W.Now).IsAccepted() ? 1 : 0;
			++Sent;
			W.Step();
		}
		W.RunUntil(W.Now + 3000);
		std::map<MatrixNodeId, int> Bought;
		for (const TxRecord& Rec : W.Economy.GetLedger())
		{
			if (Rec.Request.Kind == TxKind::Purchase) ++Bought[Rec.Request.Target];
		}
		int Doubles = 0;
		for (const auto& E : Bought) Doubles += E.second > 1 ? E.second - 1 : 0;
		size_t Results = 0;
		bool bMirrors = true;
		for (Client* C : Players)
		{
			Results += C->TxResults.size();
			bMirrors = bMirrors && C->Mirror.StateHash() == W.Economy.StateHash();
		}
		std::printf("1 000 achats à 4 (%d commandes distantes envoyées deux fois) : %zu nœuds achetés, %d double(s), %zu réponses reçues\n",
			Commands, Bought.size(), Doubles, Results);
		Check(Doubles == 0, "1 000 achats : aucun double achat");
		Check(Bought.size() == Nodes.size(), "1 000 achats : chaque nœud finit acheté une fois");
		Check(Results == size_t(Commands) * 2, "1 000 achats : une réponse par envoi (renvoi = issue d'origine)");
		Check(bMirrors, "1 000 achats : miroirs identiques à la Vérité");
		(void)LocalAccepted;
	}
}

int main()
{
	const Balance B(PAN_BALANCE_DATA);
	Check(B.bOk, "Data/Balance/ere0.json lu");
	if (!B.bOk) return 1;

	NetParams Net;
	Net.OneWayMs = 75;
	Net.JitterMs = 20;
	Net.LossPermil = 10;
	const GameReport A = PlayGame(B, Net, true);
	PrintReport("75 ms par trajet, 1 % de pertes", A);
	Check(A.Visible.Samples.size() > 500, "mesures de délai d'affichage");
	Check(A.Visible.Percentile(99) < 400, "passage d'un autre joueur affiché en moins de 400 ms (99 %)");
	Check(A.Confirm.Percentile(99) < 400, "passage confirmé au joueur en moins de 400 ms (99 %)");
	Check(A.DownMaxKiBPerS < 10.0, "moins de 10 Kio/s reçus par joueur à 4 qui nettoient");
	std::printf("EMPREINTE coop=%016" PRIx64 "\n", A.Hash);
#ifndef PAN_SKIP_REFERENCE_HASH
	// Référence : g++ 13 et clang 18, C++17 et C++20, clang en fast-math (5 décembre 2026).
	Check(A.Hash == 0x4040d95d7013a320ull, "empreinte de référence");
#endif

	Net.OneWayMs = 150;
	const GameReport Slow = PlayGame(B, Net, false);
	PrintReport("150 ms par trajet, 1 % de pertes", Slow);

	ThousandPurchases(B);

	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
