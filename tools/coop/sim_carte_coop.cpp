// Pansélinos - carte partagée en coop (lot E0-10 + lot E0-19), en simulation.
//
// Chaque coéquipier doit voir sur sa carte tout ce que l'équipe a nettoyé, pas
// seulement ce qu'il a eu sous les pieds. L'hôte relit son masque (E0-1) autour
// de tous les joueurs (MapCoverage::UpdateFromMask, 3 fois par seconde), puis
// envoie les pixels changés de la carte toutes les 1,5 s (message MapCoverage,
// type 80, sur le canal ordonné de la coop). Un joueur qui arrive reçoit l'état
// complet juste après Ready.
//
// 1. Un hôte et 8 joueurs (l'hôte + 7) qui nettoient chacun leur carré en
//    marchant, réseau à 75 ms par trajet, 20 ms de gigue, 1 % de pertes ; une
//    zone nettoyée à 850 m ; un joueur qui arrive à la fin. Vérifie que toutes
//    les cartes sont identiques à celle de l'hôte, mesure le débit de la carte
//    et le délai d'affichage d'un nouveau chantier chez les autres.
// 2. 8 joueurs sur 2 hôtes (4 + 4, prototype de la PR 20, Proposition) : chaque
//    hôte envoie ses pixels changés à la Vérité (chez l'hôte créateur), qui les
//    renvoie à l'autre hôte, qui les relaie à ses joueurs. Les deux zones se
//    touchent (tuiles nettoyées des deux côtés) : la fusion au maximum doit
//    donner la même carte partout.
//
// Écrit « EMPREINTE coop_carte=<hex> » : mêmes octets dans toutes les configurations.
#include "coop_world.h"

#include "Map/PanMapCoverage.h"

#include <cinttypes>

using namespace CoopWorld;
using Pan::Map::MapCoverage;

namespace
{
	/** Réglages de la carte (Proposition, mêmes valeurs que UPanMapSubsystem). */
	constexpr GameTimeMs kReadPeriodMs = 333;
	constexpr GameTimeMs kSendPeriodMs = 1500;
	constexpr GameTimeMs kTruthPeriodMs = 500;
	constexpr double kReadRadiusM = 160.0;
	constexpr size_t kMaxDeltaBytes = 6 * 1024;  // par envoi (1,5 s) : 4 Kio/s au plus

	/** Marche en rangs (aller vers le nord, retour vers le sud) dans un carré. */
	struct Mower
	{
		double EastM = 0.0;
		double NorthM = 0.0;
		int64_t SpeedMmPerS = 1200;
		int64_t RowMm = 20000;
		int64_t GapMm = 1500;
		GameTimeMs StartMs = 0;

		/** Position et sens au temps Now (entiers puis un seul produit : même résultat en fast-math). */
		Vec3d At(GameTimeMs Now, double& OutNorthSign) const
		{
			const int64_t D = std::max<int64_t>(0, Now - StartMs) * SpeedMmPerS / 1000;
			const int64_t Row = D / RowMm;
			const int64_t In = D % RowMm;
			const bool bUp = (Row % 2) == 0;
			OutNorthSign = bUp ? 1.0 : -1.0;
			const int64_t NorthMm = bUp ? In : RowMm - In;
			return CoopScenario::Ground(EastM + double(Row * GapMm) * 0.001, NorthM + double(NorthMm) * 0.001);
		}
	};

	/** Carte d'une machine : couverture, minuteries, mesures. */
	struct MapSide
	{
		MapCoverage Map;
		GameTimeMs NextRead = 0;
		GameTimeMs NextSend = 0;
		uint64_t Messages = 0;
		uint64_t Bytes = 0;
		size_t LargestDelta = 0;
	};

	/** Relecture du masque à 3 Hz (hôte : autour de tous ses joueurs, la carte de l'équipe ;
	 *  joueur : autour de lui, en aperçu local seulement). */
	void ReadMask(MapSide& S, const Pan::Cleanliness::CleanlinessAuthority& Mask, const std::vector<Vec3d>& Focus, GameTimeMs Now,
		Pan::Map::MaskRead Mode)
	{
		if (Now < S.NextRead) return;
		S.NextRead = Now + kReadPeriodMs;
		S.Map.UpdateFromMask(Mask, Focus, kReadRadiusM, &Mask, Mode);
	}

	/** Pixels changés pour une sortie, toutes les 1,5 s ; vide sinon. */
	bool TakeDue(MapSide& S, size_t Outlet, GameTimeMs Now, std::vector<uint8_t>& Out)
	{
		Out.clear();
		if (Now < S.NextSend) return false;
		S.NextSend = Now + kSendPeriodMs;
		S.Map.TakeDelta(Out, Outlet, kMaxDeltaBytes);
		if (Out.empty()) return false;
		++S.Messages;
		S.Bytes += Out.size();
		S.LargestDelta = std::max(S.LargestDelta, Out.size());
		return true;
	}

	/** Une partie coop vue par la carte : un World (E0-10) plus une carte par machine. */
	struct Team
	{
		std::unique_ptr<World> W;
		MapSide Host;
		std::vector<std::unique_ptr<MapSide>> Players;  // même ordre que W->Clients
		std::vector<Mower> Paths;                       // [0] : joueur de l'hôte, puis les clients
		std::vector<bool> Cleaning;
		size_t TruthOutlet = Pan::Map::kNoOutlet;       // multi-hôte : sortie vers la Vérité

		Team(const Balance& B, const NetParams& Net, uint64_t Seed)
		{
			W = std::make_unique<World>(B, Net, Seed);
			W->MapExport = [this](std::vector<uint8_t>& Out)
			{
				Host.Map.ExportAll(Out);
				return true;
			};
		}

		Client& AddClient(uint64_t Key, const Mower& Path)
		{
			Players.push_back(std::make_unique<MapSide>());
			MapSide* Side = Players.back().get();
			double Sign = 1.0;
			Client& C = W->AddClient(Key, Path.At(W->Now, Sign));
			C.OnMap = [Side](const std::vector<uint8_t>& Payload)
			{
				if (!Side->Map.Import(Payload)) ++GFailures, std::printf("ECHEC : carte reçue illisible\n");
			};
			Paths.push_back(Path);
			Cleaning.push_back(false);
			return C;
		}

		MapSide& SideOf(const Client& C)
		{
			for (size_t I = 0; I < W->Clients.size(); ++I)
			{
				if (W->Clients[I].get() == &C) return *Players[I];
			}
			return Host;
		}

		/** Avance les marcheurs, la coop, puis les cartes. */
		void Step()
		{
			World& Wd = *W;
			double Sign = 1.0;
			if (Wd.LocalId != kNoPlayer && !Paths.empty() && Cleaning[0])
			{
				Wd.LocalFeet = Paths[0].At(Wd.Now, Sign);
				Wd.LocalDo.bClean = true;
				Wd.LocalDo.FacingEast = 0.0;
				Wd.LocalDo.FacingNorth = Sign;
			}
			else if (Wd.LocalId != kNoPlayer)
			{
				Wd.LocalDo.bClean = false;
			}
			for (size_t I = 0; I < Wd.Clients.size(); ++I)
			{
				Client& C = *Wd.Clients[I];
				const size_t K = I + 1;
				C.Do.bClean = Cleaning[K];
				if (!Cleaning[K]) continue;
				C.Feet = Paths[K].At(Wd.Now, Sign);
				C.Do.FacingEast = 0.0;
				C.Do.FacingNorth = Sign;
			}
			Wd.Step();

			// Hôte : relit autour de tous ses joueurs, envoie les pixels changés à ses joueurs.
			std::vector<Vec3d> Focus;
			if (Wd.LocalId != kNoPlayer) Focus.push_back(Wd.LocalFeet);
			for (const auto& C : Wd.Clients)
			{
				if (C->bConnected) Focus.push_back(C->Feet);
			}
			ReadMask(Host, Wd.HostMask, Focus, Wd.Now, Pan::Map::MaskRead::Team);
			std::vector<uint8_t> Delta;
			if (TakeDue(Host, Pan::Map::kPlayersOutlet, Wd.Now, Delta)) Wd.Host->BroadcastMapCoverage(Delta);

			// Joueurs : relisent aussi leur propre masque (leur travail s'affiche sans attendre l'hôte).
			for (size_t I = 0; I < Wd.Clients.size(); ++I)
			{
				Client& C = *Wd.Clients[I];
				if (!C.bConnected || !C.Session->IsReady()) continue;
				ReadMask(*Players[I], C.Mask, std::vector<Vec3d>{ C.Feet }, Wd.Now, Pan::Map::MaskRead::Preview);
			}
		}

		void SetAll(bool bClean)
		{
			for (size_t I = 0; I < Cleaning.size(); ++I) Cleaning[I] = bClean;
		}

		/** Joueurs dont la carte diffère de celle de l'hôte. */
		size_t Mismatches() const
		{
			size_t Bad = 0;
			for (size_t I = 0; I < Players.size(); ++I)
			{
				if (W->Clients[I]->bConnected && Players[I]->Map.StateHash() != Host.Map.StateHash()) ++Bad;
			}
			return Bad;
		}

		uint64_t MapBytesReceived() const
		{
			uint64_t N = 0;
			for (const auto& C : W->Clients) N += C->Session->Stats().MapBytes;
			return N;
		}
	};

	/** L'équipe achète toute la Matrice (vente faite par l'hôte) : tout le monde finit à
	 *  l'aspirateur dorsal élargi (1,56 m), le pire cas de la carte en ère 0. */
	void BuyEverything(World& W)
	{
		W.Economy.SubmitAsHost(TxKind::Sale, uint32_t(ProductId::RawDust), 1000000000, W.Now);
		W.Economy.SubmitAsHost(TxKind::Certification, 0, 1000000000, W.Now);
		W.Economy.SubmitAsHost(TxKind::Scan, KeyToId("objet_test"), 1, W.Now);
		std::vector<MatrixNodeView> Nodes;
		W.Economy.GetMatrix(Nodes);
		uint32_t Seq = W.Host->NextTxSeq(W.LocalId);
		for (int Pass = 0; Pass < 8; ++Pass)
		{
			for (const MatrixNodeView& N : Nodes)
			{
				if (W.Economy.IsNodePurchased(N.Node)) continue;
				TxRequest R;
				R.Id = CommandId{ W.LocalId, Seq++ };
				R.Kind = TxKind::Purchase;
				R.Target = N.Node;
				R.Quantity = 1;
				R.TimeMs = W.Now;
				W.Host->SubmitLocalTx(R, W.Now);
			}
		}
		if (W.LocalTools) W.LocalTools->SyncEconomy(&W.Economy, W.Now, nullptr);
	}

	/** Tuiles du masque autour de Where (tant qu'elles sont chargées chez l'hôte). */
	void NoteTiles(const Pan::Cleanliness::CleanlinessAuthority& Mask, const Vec3d& Where, std::vector<MaskTileId>& Io)
	{
		if (!Io.empty()) return;
		Mask.TilesNear(Where, 1.0, Io);
	}

	/** Vrai si la carte montre un pixel non nul dans l'une de ces tuiles. */
	bool ShowsTiles(const MapCoverage& Map, const std::vector<MaskTileId>& Tiles)
	{
		for (const MaskTileId T : Tiles)
		{
			const Pan::Map::TileThumb* Thumb = Map.Find(T);
			if (!Thumb) continue;
			for (int I = 0; I < Pan::Map::kThumbPixels; ++I)
			{
				if (Thumb->Px[I] != 0) return true;
			}
		}
		return false;
	}

	struct Report
	{
		uint64_t Hash = 0;
		double MapKiBPerS = 0.0;      // carte reçue par joueur, moyenne, 8 joueurs qui nettoient
		double MapMaxKiBPerS = 0.0;
		double DownKiBPerS = 0.0;     // tout le canal, pour comparer
		size_t LargestDelta = 0;
		uint64_t FullBytes = 0;       // état complet reçu par le joueur arrivé à la fin
		Latency Other;                // nouveau chantier visible chez les autres
		Latency Own;                  // son propre chantier sur sa carte (relecture locale)
	};

	Report OneHostEight(const Balance& B, const NetParams& Net)
	{
		Report Rep;
		Team T(B, Net, 20261215);
		World& W = *T.W;
		// Huit carrés côte à côte, 12 m d'écart (sur 2 à 3 tuiles de 30,72 m chacun).
		Mower P0;
		P0.EastM = -42.0;
		T.Paths.push_back(P0);
		T.Cleaning.push_back(false);
		double Sign0 = 1.0;
		W.AddLocalPlayer(1000, P0.At(0, Sign0));
		for (int I = 1; I < 8; ++I)
		{
			Mower P;
			P.EastM = -42.0 + 12.0 * I;
			P.NorthM = (I % 2) ? 3.0 : -3.0;
			T.AddClient(4000 + uint64_t(I), P);
		}
		while (W.Now < 1500) T.Step();
		Check(T.Mismatches() == 0, "8 joueurs : cartes vides identiques à l'arrivée");
		BuyEverything(W);
		while (W.Now < 2500) T.Step();
		bool bVacuum = W.LocalTools && W.LocalTools->Equipped() == ToolId::BackpackVacuum;
		for (const auto& C : W.Clients) bVacuum = bVacuum && C->Tools && C->Tools->Equipped() == ToolId::BackpackVacuum;
		Check(bVacuum, "8 joueurs : tous à l'aspirateur dorsal");

		// Tout le monde nettoie en marchant (fenêtre de mesure de 20 s).
		for (Mower& P : T.Paths) P.StartMs = W.Now;
		T.SetAll(true);
		while (W.Now < 5000) T.Step();
		const GameTimeMs M0 = W.Now;
		const uint64_t Map0 = T.MapBytesReceived();
		std::vector<uint64_t> PerMap0, PerDown0;
		for (const auto& C : W.Clients)
		{
			PerMap0.push_back(C->Session->Stats().MapBytes);
			PerDown0.push_back(C->Down.Bytes);
		}
		while (W.Now < 25000) T.Step();
		const double Window = double(W.Now - M0) * 0.001;
		Rep.MapKiBPerS = double(T.MapBytesReceived() - Map0) / double(W.Clients.size()) / 1024.0 / Window;
		uint64_t Down = 0;
		for (size_t I = 0; I < W.Clients.size(); ++I)
		{
			const auto& C = W.Clients[I];
			Rep.MapMaxKiBPerS = std::max(Rep.MapMaxKiBPerS, double(C->Session->Stats().MapBytes - PerMap0[I]) / 1024.0 / Window);
			Down += C->Down.Bytes - PerDown0[I];
		}
		Rep.DownKiBPerS = double(Down) / double(W.Clients.size()) / 1024.0 / Window;

		// Nouveau chantier : le joueur 7 part nettoyer à 850 m. Délai jusqu'à sa carte et celles des autres.
		Client& Far = *W.Clients[6];
		Mower FarPath;
		FarPath.EastM = 800.0;
		FarPath.NorthM = 300.0;
		FarPath.StartMs = W.Now;
		T.Paths[7] = FarPath;
		double Sign = 1.0;
		const Vec3d FarSpot = FarPath.At(W.Now, Sign);
		Far.Feet = FarSpot;
		const GameTimeMs FarStart = W.Now;
		std::vector<bool> Seen(W.Clients.size(), false);
		std::vector<MaskTileId> FarTiles;
		while (W.Now < FarStart + 8000)
		{
			T.Step();
			NoteTiles(W.HostMask, FarSpot, FarTiles);
			for (size_t I = 0; I < W.Clients.size(); ++I)
			{
				if (Seen[I] || !ShowsTiles(T.Players[I]->Map, FarTiles)) continue;
				Seen[I] = true;
				if (W.Clients[I].get() == &Far) Rep.Own.Samples.push_back(W.Now - FarStart);
				else Rep.Other.Samples.push_back(W.Now - FarStart);
			}
		}
		Check(Rep.Other.Samples.size() == W.Clients.size() - 1, "chantier lointain : visible sur la carte de chaque coéquipier");
		Check(Rep.Own.Samples.size() == 1, "chantier lointain : visible sur la carte de celui qui nettoie");

		// Il revient ; les autres ne sont jamais allés là-bas mais doivent voir ses bandes.
		T.Paths[7] = T.Paths[6];
		T.Paths[7].EastM += 6.0;
		while (W.Now < FarStart + 14000) T.Step();

		// Arrivée d'un neuvième joueur (Hello en cours de partie) : état complet de la carte.
		Mower Late;
		Late.EastM = 0.0;
		Late.NorthM = -20.0;
		Client& L = T.AddClient(4999, Late);
		while (W.Now < FarStart + 17000) T.Step();
		Rep.FullBytes = L.Session->Stats().MapBytes;
		Check(L.Session->Stats().MapMessages >= 1, "joueur arrivé : état complet de la carte reçu");

		// Fin : on s'arrête, les dernières relectures et les derniers deltas passent.
		T.SetAll(false);
		while (W.Now < FarStart + 24000) T.Step();
		const size_t Bad = T.Mismatches();
		std::printf("1 hôte, 9 joueurs : %zu carte(s) différente(s) de l'hôte ; carte de l'hôte : %zu vignettes, %.1f m² estimés (masque : %.1f m²)\n",
			Bad, T.Host.Map.Stats().Tiles, double(T.Host.Map.EstimatedCleanCm2()) / double(kCm2PerM2),
			double(W.HostMask.TeamCleanedCm2()) / double(kCm2PerM2));
		Check(Bad == 0, "1 hôte : chaque carte identique à celle de l'hôte (pixel par pixel)");
		// Ce qu'un joueur voit en plus (aperçu de son masque) : rien une fois tout réparé par l'hôte,
		// et plus rien du chantier lointain qu'il a quitté.
		size_t Ahead = 0;
		uint64_t Refused = 0;
		for (const auto& P : T.Players) Ahead += P->Map.PreviewAheadPixels();
		for (const auto& C : W.Clients) Refused += C->OutOfReach;
		std::printf("1 hôte : %" PRIu64 " passages refusés hors de portée ; aperçus locaux en fin de partie : %zu pixels plus propres que l'équipe\n",
			Refused, Ahead);
		Check(Ahead == 0, "1 hôte : aucun aperçu local plus propre que la carte de l'équipe");
		Check(ShowsTiles(T.Players[0]->Map, FarTiles), "1 hôte : le joueur 1 voit le chantier lointain sans y être allé");
		Check(T.Host.Map.EstimatedCleanCm2() > W.HostMask.TeamCleanedCm2() * 85 / 100, "1 hôte : la carte couvre l'aire nettoyée");
		Check(W.Host->Stats().BadMessages == 0, "1 hôte : aucun message illisible chez l'hôte");
		for (const auto& C : W.Clients) Check(C->Session->Stats().BadMessages == 0, "1 hôte : aucun message illisible chez un joueur");
		Rep.LargestDelta = T.Host.LargestDelta;
		Rep.Hash = T.Host.Map.StateHash();
		return Rep;
	}

	/** Lien entre machines (fiable, ordonné) qui porte des octets de carte bruts. */
	struct MapLink
	{
		Link L;
		uint64_t Messages = 0;
	};

	struct TwoHostReport
	{
		uint64_t Hash = 0;
		double MapKiBPerS = 0.0;
		double UpKiBPerS = 0.0;     // hôte B -> Vérité
		double DownKiBPerS = 0.0;   // Vérité -> hôte B
		Latency Cross;              // chantier de B visible chez les joueurs de A
	};

	TwoHostReport TwoHostsEight(const Balance& B, const NetParams& Net)
	{
		TwoHostReport Rep;
		// Hôte A (créateur : la Vérité tourne chez lui, lien local) et hôte B (lien réseau).
		Team A(B, Net, 7001), Bt(B, Net, 7002);
		MapSide Truth;
		const size_t TruthFromA = Pan::Map::kPlayersOutlet;  // sortie 0 de la Vérité : l'hôte A
		const size_t TruthFromB = Truth.Map.AddOutlet();
		A.TruthOutlet = A.Host.Map.AddOutlet();
		Bt.TruthOutlet = Bt.Host.Map.AddOutlet();
		NetParams Local;
		Local.OneWayMs = 0;
		Local.JitterMs = 0;
		NetParams Wan;
		Wan.OneWayMs = 40;
		Wan.JitterMs = 10;
		Wan.LossPermil = 10;
		Rng R(77);
		MapLink AUp, ADown, BUp, BDown;

		// A : carrés à l'ouest ; B : carrés à l'est. Les deux du milieu partagent des tuiles.
		auto Setup = [](Team& T, double East0, uint64_t Key0)
		{
			Mower P0;
			P0.EastM = East0;
			T.Paths.push_back(P0);
			T.Cleaning.push_back(false);
			double S = 1.0;
			T.W->AddLocalPlayer(Key0, P0.At(0, S));
			for (int I = 1; I < 4; ++I)
			{
				Mower P;
				P.EastM = East0 + 9.0 * I;
				P.NorthM = 2.0 * I;
				T.AddClient(Key0 + uint64_t(I), P);
			}
		};
		Setup(A, -36.0, 5000);
		Setup(Bt, 0.0, 6000);

		GameTimeMs NextTruth = 0;
		GameTimeMs NextUp = 0;
		auto StepAll = [&]()
		{
			A.Step();
			Bt.Step();
			const GameTimeMs Now = A.W->Now;
			// Hôtes -> Vérité, toutes les 1,5 s (GDD §4.1 : 1 à 5 s) : leurs propres relectures
			// seulement (sortie « Vérité » : ce qui vient de la Vérité n'y repart pas).
			if (Now >= NextUp)
			{
				NextUp = Now + kSendPeriodMs;
				std::vector<uint8_t> Up;
				A.Host.Map.TakeDelta(Up, A.TruthOutlet, kMaxDeltaBytes);
				if (!Up.empty()) { AUp.L.Send(std::move(Up), Now, Local, R); ++AUp.Messages; }
				std::vector<uint8_t> UpB;
				Bt.Host.Map.TakeDelta(UpB, Bt.TruthOutlet, kMaxDeltaBytes);
				if (!UpB.empty()) { BUp.L.Send(std::move(UpB), Now, Wan, R); ++BUp.Messages; }
			}
			// Vérité : fusionne et renvoie à l'autre hôte ce qu'il n'a pas.
			AUp.L.Deliver(Now, [&](const std::vector<uint8_t>& P) { Check(Truth.Map.ImportAndRelay(P, TruthFromA), "Vérité : carte de A lisible"); });
			BUp.L.Deliver(Now, [&](const std::vector<uint8_t>& P) { Check(Truth.Map.ImportAndRelay(P, TruthFromB), "Vérité : carte de B lisible"); });
			if (Now >= NextTruth)
			{
				NextTruth = Now + kTruthPeriodMs;
				std::vector<uint8_t> ToA, ToB;
				Truth.Map.TakeDelta(ToA, TruthFromA, kMaxDeltaBytes);
				Truth.Map.TakeDelta(ToB, TruthFromB, kMaxDeltaBytes);
				if (!ToA.empty()) { ADown.L.Send(std::move(ToA), Now, Local, R); ++ADown.Messages; }
				if (!ToB.empty()) { BDown.L.Send(std::move(ToB), Now, Wan, R); ++BDown.Messages; }
			}
			// Hôtes : ce qui vient de la Vérité repart vers leurs joueurs (pas vers la Vérité).
			ADown.L.Deliver(Now, [&](const std::vector<uint8_t>& P) { Check(A.Host.Map.ImportAndRelay(P, A.TruthOutlet), "hôte A : carte de la Vérité lisible"); });
			BDown.L.Deliver(Now, [&](const std::vector<uint8_t>& P) { Check(Bt.Host.Map.ImportAndRelay(P, Bt.TruthOutlet), "hôte B : carte de la Vérité lisible"); });
		};

		while (A.W->Now < 1500) StepAll();
		BuyEverything(*A.W);
		BuyEverything(*Bt.W);  // économie de chaque hôte à part ici : la Vérité de la PR 20 la partage
		while (A.W->Now < 2500) StepAll();
		for (Mower& P : A.Paths) P.StartMs = A.W->Now;
		for (Mower& P : Bt.Paths) P.StartMs = Bt.W->Now;
		A.SetAll(true);
		Bt.SetAll(true);
		while (A.W->Now < 5000) StepAll();

		const GameTimeMs M0 = A.W->Now;
		const uint64_t MapA0 = A.MapBytesReceived(), MapB0 = Bt.MapBytesReceived();
		const uint64_t Up0 = BUp.L.Bytes, Down0 = BDown.L.Bytes;
		while (A.W->Now < 25000) StepAll();
		const double Window = double(A.W->Now - M0) * 0.001;
		Rep.MapKiBPerS = double(A.MapBytesReceived() - MapA0 + Bt.MapBytesReceived() - MapB0) / 6.0 / 1024.0 / Window;
		Rep.UpKiBPerS = double(BUp.L.Bytes - Up0) / 1024.0 / Window;
		Rep.DownKiBPerS = double(BDown.L.Bytes - Down0) / 1024.0 / Window;

		// Un joueur de B ouvre un chantier neuf : délai jusqu'aux cartes des joueurs de A.
		Mower Fresh;
		Fresh.EastM = 0.0;
		Fresh.NorthM = 400.0;
		Fresh.StartMs = Bt.W->Now;
		Bt.Paths[2] = Fresh;
		double S = 1.0;
		const Vec3d Spot = Fresh.At(Bt.W->Now, S);
		const GameTimeMs Start = A.W->Now;
		std::vector<bool> Seen(A.Players.size(), false);
		std::vector<MaskTileId> SpotTiles;
		while (A.W->Now < Start + 10000)
		{
			StepAll();
			NoteTiles(Bt.W->HostMask, Spot, SpotTiles);
			for (size_t I = 0; I < A.Players.size(); ++I)
			{
				if (Seen[I] || !ShowsTiles(A.Players[I]->Map, SpotTiles)) continue;
				Seen[I] = true;
				Rep.Cross.Samples.push_back(A.W->Now - Start);
			}
		}
		Check(Rep.Cross.Samples.size() == A.Players.size(), "2 hôtes : le chantier d'un joueur de B s'affiche chez chaque joueur de A");

		A.SetAll(false);
		Bt.SetAll(false);
		while (A.W->Now < Start + 18000) StepAll();

		const uint64_t H = Truth.Map.StateHash();
		size_t Bad = 0;
		Bad += A.Host.Map.StateHash() != H;
		Bad += Bt.Host.Map.StateHash() != H;
		for (const auto& P : A.Players) Bad += P->Map.StateHash() != H;
		for (const auto& P : Bt.Players) Bad += P->Map.StateHash() != H;
		// Tuiles nettoyées des deux côtés : la carte prend le plus propre des deux.
		std::vector<const Pan::Map::TileThumb*> All;
		Truth.Map.AllTiles(All);
		auto Cleaned = [](const Pan::Cleanliness::CleanlinessAuthority& Mask, MaskTileId Tile)
		{
			if (!Mask.IsTileLoaded(Tile)) return false;
			std::vector<uint8_t> Texels(static_cast<size_t>(Pan::Cleanliness::kTileBytes));
			Mask.CopyTexels(Tile, 0, 0, Pan::Cleanliness::kTexelsPerSide, Pan::Cleanliness::kTexelsPerSide, Texels.data());
			for (const uint8_t V : Texels)
			{
				if (V >= Pan::Map::kMinTexelCoverage) return true;
			}
			return false;
		};
		size_t Shared = 0;
		for (const Pan::Map::TileThumb* Th : All)
		{
			Shared += Cleaned(A.W->HostMask, Th->Tile) && Cleaned(Bt.W->HostMask, Th->Tile) ? 1u : 0u;
		}
		std::printf("2 hôtes, 8 joueurs : %zu carte(s) différente(s) de la Vérité (sur 10), %zu vignettes dont %zu nettoyées des deux côtés ; %.1f + %.1f m² nettoyés, %.1f m² estimés\n",
			Bad, All.size(), Shared, double(A.W->HostMask.TeamCleanedCm2()) / double(kCm2PerM2),
			double(Bt.W->HostMask.TeamCleanedCm2()) / double(kCm2PerM2), double(Truth.Map.EstimatedCleanCm2()) / double(kCm2PerM2));
		Check(Bad == 0, "2 hôtes : toutes les cartes identiques à celle de la Vérité");
		Check(Shared > 0, "2 hôtes : des tuiles nettoyées des deux côtés (fusion exercée)");
		Check(ShowsTiles(A.Players[0]->Map, SpotTiles), "2 hôtes : un joueur de A voit le chantier de B");
		Rep.Hash = H;
		return Rep;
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

	const Report One = OneHostEight(B, Net);
	std::printf("1 hôte, 8 joueurs qui nettoient : carte reçue %.2f Kio/s par joueur en moyenne, %.2f au plus (canal entier : %.2f Kio/s) ; plus gros delta %zu octets\n",
		One.MapKiBPerS, One.MapMaxKiBPerS, One.DownKiBPerS, One.LargestDelta);
	std::printf("1 hôte : nouveau chantier sur la carte des autres en %" PRId64 " ms (médiane), %" PRId64 " ms (max) ; sur la sienne en %" PRId64 " ms ; état complet à l'arrivée %" PRIu64 " octets\n",
		One.Other.Percentile(50), One.Other.Percentile(100), One.Own.Percentile(100), One.FullBytes);
	Check(One.MapMaxKiBPerS < 1.0, "carte : moins de 1 Kio/s reçu par joueur à 8 qui nettoient");
	Check(One.Other.Percentile(100) < 3000, "carte : chantier visible chez les autres en moins de 3 s");

	const TwoHostReport Two = TwoHostsEight(B, Net);
	std::printf("2 hôtes : carte reçue %.2f Kio/s par joueur ; hôte B -> Vérité %.2f Kio/s, Vérité -> hôte B %.2f Kio/s ; chantier de B chez A en %" PRId64 " ms (médiane), %" PRId64 " ms (max)\n",
		Two.MapKiBPerS, Two.UpKiBPerS, Two.DownKiBPerS, Two.Cross.Percentile(50), Two.Cross.Percentile(100));
	Check(Two.Cross.Percentile(100) < 5000, "2 hôtes : chantier de l'autre zone visible en moins de 5 s");

	uint64_t H = kFnvOffset;
	H = HashU64(H, One.Hash);
	H = HashU64(H, Two.Hash);
	std::printf("EMPREINTE coop_carte=%016" PRIx64 "\n", H);
#ifndef PAN_SKIP_REFERENCE_HASH
	// Référence : g++ 13 (C++17), clang 18 (C++20) et clang 18 en fast-math (15 décembre 2026).
	Check(H == 0xb1da43ca587142a4ull, "empreinte de référence");
#endif

	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
