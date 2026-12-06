// Pansélinos - coop à 8 joueurs sur 2 hôtes (Proposition) : scénarios mesurés.
//
// La Vérité tourne chez l'hôte 1 (boucle locale) ; l'hôte 2 la joint par le
// réseau. Chaque hôte est un listen server avec son joueur local ; les autres
// joueurs sont distants. La frontière entre les zones est une limite de
// cellules de propreté, à l'est du site d'Apollo 11.
//
//   S1  8 joueurs groupés sur un hôte, brosse libre au plus vite (42 passages/s) :
//       débit reçu par joueur, format de base contre format compact ;
//   S2  4 + 4 joueurs éloignés, un groupe par hôte : copies, cellules, économie ;
//   S3  8 joueurs groupés à cheval sur la frontière : aire exacte (contre un
//       masque de référence qui voit tous les passages), copies et clients à
//       jour, débit entre hôtes ;
//   S4  traversées de frontière en continu (24 ; --traversees N) en nettoyant,
//       plus deux joueurs qui font des allers-retours dans la bande sans la
//       quitter : bascules, durée de la coupure, passages perdus ou doublés ;
//   S5  1 000 achats depuis les deux hôtes, envoyés deux fois : aucun double.
//
// Écrit « EMPREINTE zones=<hex> » (S3) : mêmes octets partout.
#include "zones_world.h"

#include "GroundPatch/PanCubeSphere.h"

#include <cinttypes>
#include <cstdlib>
#include <cstring>

using namespace ZWorld;

namespace
{
	struct Setup
	{
		ZoneMap Map;
		int64_t BorderE = 0;   // frontière (mm à l'est du site) le long de y = 0
		bool bOk = false;
	};

	/** Carte de la slice : la face de la cube-sphère du site coupée en deux à
	 *  la limite est de la cellule de propreté du site ; hôte 1 à l'ouest
	 *  (site), hôte 2 à l'est. */
	Setup MakeSetup()
	{
		Setup S;
		const Vec3d Site = ZoneScenario::GroundMm(0, 0);
		const Vec3d East = ZoneScenario::GroundMm(3000000, 0);
		int F0 = 0, L0 = 0, F1 = 0, L1 = 0;
		uint32_t I0 = 0, J0 = 0, I1 = 0, J1 = 0;
		PanGround::CubeSphere::DecodeCellId(CellIdAt(Site, kCleanlinessCellLevel), F0, L0, I0, J0);
		PanGround::CubeSphere::DecodeCellId(CellIdAt(East, kCleanlinessCellLevel), F1, L1, I1, J1);
		if (F0 != F1) return S;
		const bool bAlongI = I0 != I1;
		const bool bIncreasesEast = bAlongI ? I1 > I0 : J1 > J0;
		// Première cellule de propreté à l'est de celle du site : elle ouvre la zone de l'hôte 2.
		const CellId SiteCell = CellIdAt(Site, kCleanlinessCellLevel);
		int64_t FirstEast = 0;
		while (FirstEast < 3000000 && CellIdAt(ZoneScenario::GroundMm(FirstEast, 0), kCleanlinessCellLevel) == SiteCell) FirstEast += 10000;
		S.Map.SetDefaultHost(1);
		S.Map.SetSplit(ZoneMap::SplitThrough(ZoneScenario::GroundMm(FirstEast, 0), bAlongI, bIncreasesEast ? 1 : 2, bIncreasesEast ? 2 : 1));
		if (S.Map.OwnerAt(Site) != 1) return S;
		int64_t E = 0;
		while (E < 3000000 && S.Map.OwnerAt(ZoneScenario::GroundMm(E, 0)) == 1) E += 1000;
		int64_t Lo = E - 1000, Hi = E;
		while (Hi - Lo > 1)
		{
			const int64_t Mid = (Lo + Hi) / 2;
			if (S.Map.OwnerAt(ZoneScenario::GroundMm(Mid, 0)) == 1) Lo = Mid;
			else Hi = Mid;
		}
		S.BorderE = Hi;
		S.bOk = E < 3000000;
		return S;
	}

	NetParams ClientNet()
	{
		NetParams N;
		N.OneWayMs = 75;
		N.JitterMs = 20;
		N.LossPermil = 10;
		return N;
	}

	NetParams PeerNet()
	{
		NetParams N;
		N.OneWayMs = 40;
		N.JitterMs = 10;
		N.LossPermil = 5;
		return N;
	}

	HostConfig Hosting(bool bCompact)
	{
		HostConfig C;
		C.bCompactStrokes = bCompact;
		return C;
	}

	ClientConfig Joining(bool bCompact)
	{
		ClientConfig C;
		C.bCompactStrokes = bCompact;
		return C;
	}

	bool WaitReady(World& W, GameTimeMs Limit)
	{
		while (W.Now < Limit && !W.AllReady()) W.Step();
		return W.AllReady();
	}

	double KiBPerS(uint64_t Bytes, GameTimeMs Ms)
	{
		return Ms > 0 ? double(Bytes) / 1024.0 * 1000.0 / double(Ms) : 0.0;
	}

	void ResetWindows(World& W)
	{
		for (auto& C : W.Clients)
		{
			for (auto& E : C->Conns)
			{
				E.second.Up.WindowBytes = 0;
				E.second.Down.WindowBytes = 0;
			}
		}
		for (auto& Ho : W.Hosts)
		{
			Ho->ToTruth.WindowBytes = 0;
			Ho->FromTruth.WindowBytes = 0;
			for (auto& E : Ho->ToPeer) E.second.WindowBytes = 0;
		}
	}

	struct Throughput
	{
		double DownMean = 0.0, DownMax = 0.0, UpMax = 0.0;
		double Peer12 = 0.0, Peer21 = 0.0, Truth2 = 0.0;
	};

	Throughput Measure(World& W, GameTimeMs Ms)
	{
		Throughput T;
		double Sum = 0.0;
		size_t N = 0;
		for (auto& C : W.Clients)
		{
			uint64_t Down = 0, Up = 0;
			for (auto& E : C->Conns)
			{
				Down += E.second.Down.WindowBytes;
				Up += E.second.Up.WindowBytes;
			}
			const double D = KiBPerS(Down, Ms);
			Sum += D;
			++N;
			T.DownMax = std::max(T.DownMax, D);
			T.UpMax = std::max(T.UpMax, KiBPerS(Up, Ms));
		}
		T.DownMean = N ? Sum / double(N) : 0.0;
		T.Peer12 = KiBPerS(W.HostOf(1).ToPeer[2].WindowBytes, Ms);
		T.Peer21 = KiBPerS(W.HostOf(2).ToPeer[1].WindowBytes, Ms);
		T.Truth2 = KiBPerS(W.HostOf(2).ToTruth.WindowBytes + W.HostOf(2).FromTruth.WindowBytes, Ms);
		return T;
	}

	void PrintExactness(const char* Name, const World::Exactness& X)
	{
		std::printf("%s : %zu tuiles touchées, %zu différente(s) chez leur propriétaire ; copies d'hôte %zu/%zu à jour ; tuiles des joueurs %zu/%zu à jour\n",
			Name, X.RefTiles, X.OwnerMismatch, X.CopiesCompared - X.CopyMismatch, X.CopiesCompared, X.ClientCompared - X.ClientMismatch, X.ClientCompared);
		std::printf("%s : aire référence %.4f m², somme des hôtes %.4f m², Vérité %.4f m²\n",
			Name, double(X.RefArea) / 1.0e4, double(X.HostsArea) / 1.0e4, double(X.TruthTeam) / 1.0e4);
	}

	// ------------------------------------------------------------------------
	// S1 : 8 joueurs groupés sur l'hôte 1.
	// ------------------------------------------------------------------------

	Throughput GroupedOnOneHost(const Balance& B, const Setup& S, bool bCompact)
	{
		World W(B, S.Map, ClientNet(), PeerNet(), 1206, Hosting(bCompact), Joining(bCompact), true);
		W.SetLocalPlayer(1, 1000, 0, 0);
		for (int I = 0; I < 7; ++I)
		{
			W.AddClient(2000 + uint64_t(I), 1, int64_t(I % 4) * 3000 - 4500, int64_t(I / 4) * 4000 - 2000);
		}
		Check(WaitReady(W, 15000), "S1 : 8 joueurs prêts");
		W.SetCleaning(true);
		W.RunUntil(W.Now + 5000);
		ResetWindows(W);
		const GameTimeMs Start = W.Now;
		W.RunUntil(W.Now + 30000);
		const Throughput T = Measure(W, W.Now - Start);
		uint64_t Refused = 0;
		for (auto& C : W.Clients) Refused += C->Refused;
		Check(Refused == 0, "S1 : aucun passage refusé");
		std::printf("S1 %s : reçu par joueur %.2f Kio/s en moyenne, %.2f au plus ; envoyé %.2f Kio/s au plus\n",
			bCompact ? "compact" : "base   ", T.DownMean, T.DownMax, T.UpMax);
		return T;
	}

	// ------------------------------------------------------------------------
	// S2 : 4 + 4 éloignés.
	// ------------------------------------------------------------------------

	void Separated(const Balance& B, const Setup& S)
	{
		World W(B, S.Map, ClientNet(), PeerNet(), 2206, Hosting(true), Joining(true), true);
		const int64_t EastGroup = S.BorderE + 800000;
		W.SetLocalPlayer(1, 1000, 0, 0);
		W.SetLocalPlayer(2, 1001, EastGroup, 0);
		for (int I = 0; I < 3; ++I) W.AddClient(2000 + uint64_t(I), 1, int64_t(I) * 3000 + 3000, 0);
		for (int I = 0; I < 3; ++I) W.AddClient(3000 + uint64_t(I), 2, EastGroup + int64_t(I) * 3000 + 3000, 0);
		Check(WaitReady(W, 15000), "S2 : 8 joueurs prêts");
		W.Economy.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), 1000000, W.Now);
		W.SetCleaning(true);
		ResetWindows(W);
		const GameTimeMs Start = W.Now;
		W.RunUntil(W.Now + 20000);
		const Throughput T = Measure(W, W.Now - Start);
		W.SetCleaning(false);
		W.RunUntil(W.Now + 4000);
		const World::Exactness X = W.CompareWithReference();
		PrintExactness("S2", X);
		std::printf("S2 : entre hôtes %.2f Kio/s (1->2) et %.2f Kio/s (2->1) ; Vérité <-> hôte 2 %.2f Kio/s\n", T.Peer12, T.Peer21, T.Truth2);
		Check(X.OwnerMismatch == 0, "S2 : tuiles identiques à la référence");
		Check(X.ClientMismatch == 0, "S2 : tuiles des joueurs à jour");
		Check(X.RefArea == X.HostsArea && X.RefArea == X.TruthTeam, "S2 : aire exacte (hôtes, Vérité)");
		Check(W.MirrorsMatch(), "S2 : miroirs de l'économie identiques à la Vérité");
		Check(W.HostOf(1).Zone.Stats().StrokesForwarded == 0 && W.HostOf(2).Zone.Stats().StrokesForwarded == 0, "S2 : aucun passage relayé entre groupes éloignés");
	}

	// ------------------------------------------------------------------------
	// S3 : 8 joueurs à cheval sur la frontière.
	// ------------------------------------------------------------------------

	uint64_t AtTheBorder(const Balance& B, const Setup& S)
	{
		World W(B, S.Map, ClientNet(), PeerNet(), 3206, Hosting(true), Joining(true), true);
		const int64_t X0 = S.BorderE;
		W.SetLocalPlayer(1, 1000, X0 - 6000, 0);
		W.SetLocalPlayer(2, 1001, X0 + 6000, 0);
		for (int I = 0; I < 3; ++I) W.AddClient(2000 + uint64_t(I), 1, X0 - 3000 * int64_t(I) - 2000, 4000);
		for (int I = 0; I < 3; ++I) W.AddClient(3000 + uint64_t(I), 2, X0 + 3000 * int64_t(I) + 2000, -4000);
		// Allers-retours lents de part et d'autre de la frontière (bien moins que la bande).
		for (auto& C : W.Clients)
		{
			C->Walk.Route = { { X0 - 40000, C->Walk.N }, { X0 + 40000, C->Walk.N } };
			C->Walk.SpeedMmPerS = 1000;
		}
		for (auto& Ho : W.Hosts)
		{
			Ho->LocalWalk.Route = { { X0 + 30000, 1000 }, { X0 - 30000, 1000 } };
			Ho->LocalWalk.SpeedMmPerS = 1000;
		}
		Check(WaitReady(W, 15000), "S3 : 8 joueurs prêts");
		W.SetCleaning(true);
		W.RunUntil(W.Now + 3000);
		ResetWindows(W);
		const GameTimeMs Start = W.Now;
		W.bMeasure = true;
		W.RunUntil(W.Now + 60000);
		W.bMeasure = false;
		const Throughput T = Measure(W, W.Now - Start);
		W.SetCleaning(false);
		for (auto& C : W.Clients) C->Walk.SpeedMmPerS = 0;
		for (auto& Ho : W.Hosts) Ho->LocalWalk.SpeedMmPerS = 0;
		W.RunUntil(W.Now + 6000);
		const World::Exactness X = W.CompareWithReference();
		PrintExactness("S3", X);
		uint64_t Refused = 0, Sent = 0;
		for (auto& C : W.Clients)
		{
			Refused += C->Refused;
			Sent += C->Sent;
		}
		const ZoneStats& Z1 = W.HostOf(1).Zone.Stats();
		const ZoneStats& Z2 = W.HostOf(2).Zone.Stats();
		std::printf("S3 : reçu par joueur %.2f Kio/s en moyenne, %.2f au plus ; entre hôtes %.2f Kio/s (1->2), %.2f Kio/s (2->1) ; Vérité <-> hôte 2 %.2f Kio/s\n",
			T.DownMean, T.DownMax, T.Peer12, T.Peer21, T.Truth2);
		std::printf("S3 : %" PRIu64 " passages relayés, %" PRIu64 " copies reçues, %" PRIu64 " redessins, contrôles %" PRIu64 " bons / %" PRIu64 " redemandés / %" PRIu64 " remis\n",
			Z1.StrokesForwarded + Z2.StrokesForwarded, Z1.CopiesImported + Z2.CopiesImported, Z1.Redraws + Z2.Redraws,
			Z1.PeerChecksOk + Z2.PeerChecksOk, Z1.PeerChecksBad + Z2.PeerChecksBad, Z1.PeerChecksSkipped + Z2.PeerChecksSkipped);
		std::printf("S3 : confirmation de ses passages p50 %" PRId64 " ms, p99 %" PRId64 " ms ; %" PRIu64 " passages envoyés par les joueurs distants, %" PRIu64 " refusés\n",
			W.M.Confirm.Percentile(50), W.M.Confirm.Percentile(99), Sent, Refused);
		Check(X.OwnerMismatch == 0, "S3 : tuiles des propriétaires identiques à la référence");
		Check(X.CopyMismatch == 0, "S3 : copies des hôtes à jour");
		Check(X.ClientMismatch == 0, "S3 : tuiles des joueurs à jour");
		Check(X.RefArea == X.HostsArea, "S3 : aire comptée une fois et une seule (somme des hôtes = référence)");
		Check(X.RefArea == X.TruthTeam, "S3 : cumul d'équipe de la Vérité = référence");
		Check(Refused == 0, "S3 : aucun passage refusé");
		Check(Z1.Redirects + Z2.Redirects == 0, "S3 : aucune bascule dans la bande");
		Check(W.MirrorsMatch(), "S3 : miroirs de l'économie identiques");
		return W.StateHash();
	}

	// ------------------------------------------------------------------------
	// S4 : traversées.
	// ------------------------------------------------------------------------

	void Crossings(const Balance& B, const Setup& S, uint64_t Target)
	{
		World W(B, S.Map, ClientNet(), PeerNet(), 4206, Hosting(true), Joining(true), true);
		const int64_t X0 = S.BorderE;
		const int64_t Far = 350000;
		const int64_t SpeedMmPerS = 20000;  // essai accéléré (Proposition) : 20 m/s
		W.SetLocalPlayer(1, 1000, X0 - Far, 2000);
		W.SetLocalPlayer(2, 1001, X0 + Far, -2000);
		for (int I = 0; I < 3; ++I) W.AddClient(2000 + uint64_t(I), 1, X0 - Far, int64_t(I) * 4000 + 6000);
		for (int I = 0; I < 3; ++I) W.AddClient(3000 + uint64_t(I), 2, X0 + Far, -int64_t(I) * 4000 - 6000);
		// Deux joueurs de plus font des allers-retours dans la bande (±200 m) : aucune bascule attendue.
		W.AddClient(4000, 1, X0 - 200000, 30000);
		W.AddClient(4001, 2, X0 + 200000, -30000);
		for (size_t I = 0; I < W.Clients.size(); ++I)
		{
			Client& C = *W.Clients[I];
			const bool bBand = I >= 6;
			const int64_t Reach = bBand ? 200000 : Far;
			const bool bWest = C.Walk.E < X0;
			C.Walk.Route = { { bWest ? X0 + Reach : X0 - Reach, C.Walk.N }, { bWest ? X0 - Reach : X0 + Reach, C.Walk.N } };
			C.Walk.SpeedMmPerS = SpeedMmPerS;
		}
		for (auto& Ho : W.Hosts)
		{
			const bool bWest = Ho->LocalWalk.E < X0;
			Ho->LocalWalk.Route = { { bWest ? X0 + Far : X0 - Far, Ho->LocalWalk.N }, { bWest ? X0 - Far : X0 + Far, Ho->LocalWalk.N } };
			Ho->LocalWalk.SpeedMmPerS = SpeedMmPerS;
		}
		Check(WaitReady(W, 15000), "S4 : joueurs prêts");
		W.SetCleaning(true);
		W.bMeasure = true;
		auto Crossed = [&]() {
			uint64_t N = 0;
			for (size_t I = 0; I < 6; ++I) N += W.Clients[I]->Walk.Legs;
			for (auto& Ho : W.Hosts) N += Ho->LocalWalk.Legs;
			return N;
		};
		const GameTimeMs Start = W.Now;
		while (Crossed() < Target && W.Now < Start + GameTimeMs(Target) * 60000) W.Step();
		const GameTimeMs Duration = W.Now - Start;
		W.bMeasure = false;
		W.SetCleaning(false);
		for (auto& C : W.Clients) C->Walk.SpeedMmPerS = 0;
		for (auto& Ho : W.Hosts) Ho->LocalWalk.SpeedMmPerS = 0;
		W.RunUntil(W.Now + 8000);

		uint64_t Sent = 0, Accepted = 0, Refused = 0, OutOfReach = 0, Duplicates = 0, Switches = 0, BandSwitches = 0, Queued = 0, Missing = 0;
		for (size_t I = 0; I < W.Clients.size(); ++I)
		{
			Client& C = *W.Clients[I];
			Sent += C.Sent;
			Accepted += C.Accepted;
			Refused += C.Refused;
			OutOfReach += C.OutOfReach;
			Duplicates += C.Duplicates;
			Missing += C.SentAt.size();
			Queued += C.ZC->Stats().StrokesQueued;
			if (I >= 6) BandSwitches += C.ZC->Stats().Switches;
			else Switches += C.ZC->Stats().Switches;
		}
		const World::Exactness X = W.CompareWithReference();
		const ZoneStats& Z1 = W.HostOf(1).Zone.Stats();
		const ZoneStats& Z2 = W.HostOf(2).Zone.Stats();
		std::printf("S4 : %" PRIu64 " traversées en %.0f s de jeu (20 m/s), %" PRIu64 " bascules de joueurs distants, %" PRIu64 " dans la bande\n",
			Crossed(), double(Duration) / 1000.0, Switches, BandSwitches);
		std::printf("S4 : bascule (Redirect reçu -> prêt chez le nouvel hôte) p50 %" PRId64 " ms, p99 %" PRId64 " ms, max %" PRId64 " ms ; accueils retardés par les derniers passages relayés : %" PRIu64 "\n",
			W.M.SwitchMs.Percentile(50), W.M.SwitchMs.Percentile(99), W.M.SwitchMs.Percentile(100), Z1.ArrivalsWaitedMark + Z2.ArrivalsWaitedMark);
		std::printf("S4 : %" PRIu64 " passages envoyés (%" PRIu64 " mis en attente pendant une bascule), %" PRIu64 " acceptés, %" PRIu64 " refusés (dont %" PRIu64 " hors de portée, %" PRIu64 " doublons), %" PRIu64 " sans réponse\n",
			Sent, Queued, Accepted, Refused, OutOfReach, Duplicates, Missing);
		std::printf("S4 : confirmation de ses passages p50 %" PRId64 " ms, p99 %" PRId64 " ms, max %" PRId64 " ms\n",
			W.M.Confirm.Percentile(50), W.M.Confirm.Percentile(99), W.M.Confirm.Percentile(100));
		std::printf("S4 : poussière rendue par l'autre hôte %" PRIu64 " g, dont %" PRIu64 " g par la Vérité (joueur déjà parti)\n",
			Z1.DustCreditedG + Z2.DustCreditedG, W.Truth->Stats().LateDustG);
		PrintExactness("S4", X);
		Check(Crossed() >= Target, "S4 : nombre de traversées atteint");
		Check(Switches >= Target * 6 / 8 - 6, "S4 : une bascule par traversée d'un joueur distant");
		Check(BandSwitches == 0, "S4 : aucune bascule inutile dans la bande");
		Check(Missing == 0 && Accepted + Refused == Sent, "S4 : une réponse par passage (aucun perdu)");
		Check(Duplicates == 0, "S4 : aucun passage en double");
		Check(Refused == 0, "S4 : aucun passage refusé");
		Check(X.OwnerMismatch == 0, "S4 : tuiles des propriétaires identiques à la référence");
		Check(X.CopyMismatch == 0, "S4 : copies des hôtes à jour");
		Check(X.ClientMismatch == 0, "S4 : tuiles des joueurs à jour");
		Check(X.RefArea == X.HostsArea && X.RefArea == X.TruthTeam, "S4 : aire exacte");
	}

	// ------------------------------------------------------------------------
	// S5 : achats.
	// ------------------------------------------------------------------------

	void Purchases(const Balance& B, const Setup& S)
	{
		World W(B, S.Map, ClientNet(), PeerNet(), 5206, Hosting(true), Joining(true), true);
		const int64_t EastGroup = S.BorderE + 800000;
		W.SetLocalPlayer(1, 1000, 0, 0);
		W.SetLocalPlayer(2, 1001, EastGroup, 0);
		for (int I = 0; I < 3; ++I) W.AddClient(2000 + uint64_t(I), 1, int64_t(I) * 3000 + 3000, 0);
		for (int I = 0; I < 3; ++I) W.AddClient(3000 + uint64_t(I), 2, EastGroup + int64_t(I) * 3000 + 3000, 0);
		Check(WaitReady(W, 15000), "S5 : joueurs prêts");
		W.Economy.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), 100000000, W.Now);
		W.Economy.SubmitAsHost(TxKind::Certification, 0, 1000000000, W.Now);
		W.Economy.SubmitAsHost(TxKind::Scan, KeyToId("objet_test"), 1, W.Now);
		W.RunUntil(W.Now + 1000);
		std::vector<MatrixNodeView> Nodes;
		W.Economy.GetMatrix(Nodes);
		Rng R(99);
		int Sent = 0, Remote = 0;
		std::map<HostId, uint32_t> LocalSeq;
		for (auto& Ho : W.Hosts) LocalSeq[Ho->Id] = Ho->Session->NextTxSeq(Ho->LocalId);
		while (Sent < 1000)
		{
			for (auto& C : W.Clients)
			{
				TxRequest Rq;
				Rq.Id.Seq = C->ZC->AllocateTxSeq();
				Rq.Kind = TxKind::Purchase;
				Rq.Target = Nodes[R.Below(uint32_t(Nodes.size()))].Node;
				Rq.Quantity = 1;
				Rq.TimeMs = W.Now;
				C->ZC->SendTx(Rq);
				C->ZC->SendTx(Rq);  // renvoi : même CommandId
				++Sent;
				++Remote;
			}
			for (auto& Ho : W.Hosts)
			{
				TxRequest L;
				L.Id = CommandId{ Ho->LocalId, LocalSeq[Ho->Id]++ };
				L.Kind = TxKind::Purchase;
				L.Target = Nodes[R.Below(uint32_t(Nodes.size()))].Node;
				L.Quantity = 1;
				L.TimeMs = W.Now;
				Ho->Session->SubmitLocalTx(L, W.Now);
				++Sent;
			}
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
		for (auto& C : W.Clients) Results += C->TxResults.size();
		std::printf("S5 : 1 000 achats depuis les deux hôtes (%d commandes distantes envoyées deux fois) : %zu nœuds achetés, %d double(s), %zu réponses reçues\n",
			Remote, Bought.size(), Doubles, Results);
		Check(Doubles == 0, "S5 : aucun double achat");
		Check(Bought.size() == Nodes.size(), "S5 : chaque nœud finit acheté une fois");
		Check(Results == size_t(Remote) * 2, "S5 : une réponse par envoi");
		Check(W.MirrorsMatch(), "S5 : miroirs (hôtes et joueurs) identiques à la Vérité");
	}
}

int main(int argc, char** argv)
{
	uint64_t Target = 24;
	for (int I = 1; I + 1 < argc; ++I)
	{
		if (std::strcmp(argv[I], "--traversees") == 0) Target = uint64_t(std::strtoull(argv[I + 1], nullptr, 10));
	}
	const Balance B(PAN_BALANCE_DATA);
	Check(B.bOk, "Data/Balance/ere0.json lu");
	if (!B.bOk) return 1;
	const Setup S = MakeSetup();
	Check(S.bOk, "carte des zones : frontière trouvée à l'est du site");
	if (!S.bOk) return 1;
	std::printf("Frontière à %.3f m à l'est du site (limite de cellules de propreté)\n", double(S.BorderE) / 1000.0);

	const Throughput Base = GroupedOnOneHost(B, S, false);
	const Throughput Compact = GroupedOnOneHost(B, S, true);
	Check(Compact.DownMax < 10.0, "S1 : moins de 10 Kio/s reçus par joueur à 8 en format compact");
	Check(Compact.DownMax < Base.DownMax, "S1 : le format compact réduit le débit");

	Separated(B, S);
	const uint64_t Hash = AtTheBorder(B, S);
	std::printf("EMPREINTE zones=%016" PRIx64 "\n", Hash);
#ifndef PAN_SKIP_REFERENCE_HASH
	// Référence : g++ 13 (C++17), clang 18 (C++20) et clang 18 en fast-math (6 décembre 2026).
	Check(Hash == 0x7e1a1e70934cc1b0ull, "empreinte de référence");
#endif
	Crossings(B, S, Target);
	Purchases(B, S);

	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
