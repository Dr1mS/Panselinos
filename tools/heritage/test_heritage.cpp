// Pansélinos - test du lot E0-8 (Base Tranquillité), hors moteur.
// Vérifie les critères de la fiche du lot :
//  - étage de descente à ±10 m des coordonnées publiées (gate T1 du GDD), et à
//    moins de 0,5 m de la mesure LROC 2016 ; contrôles croisés des autres sources ;
//  - chaque position cite une source ; « position estimée » au-delà de 3 m ;
//  - périmètre : tous les objets dedans, hauteur ignorée, bord à 75 m ;
//  - scan : portée, idempotence, un seul événement, certification unique du site ;
//  - proximité : entrée et sortie du rayon calme avec hystérésis ;
//  - aucun cratère ni bloc procédural sous un objet, sur de vrais patchs du lot B,
//    alors que sans protection il y en a.
// Sortie : « OK » et l'empreinte du catalogue, à comparer entre compilateurs.
#include "Heritage/PanHeritageCatalog.h"
#include "Heritage/PanHeritageGround.h"
#include "Heritage/PanHeritageScan.h"

#include "GroundPatch/PanDetMath.h"
#include "GroundPatch/PanGroundPatch.h"
#include "SyntheticSampler.h"

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::Heritage;

namespace
{
	int GFailures = 0;

	void Check(bool bOk, const char* What, int Line)
	{
		if (!bOk)
		{
			++GFailures;
			std::printf("ECHEC ligne %d : %s\n", Line, What);
		}
	}
#define CHECK(Cond) Check((Cond), #Cond, __LINE__)

	constexpr double kMetersPerDegAtSite = (kMoonRadiusM - 1926.0) * 3.14159265358979323846 / 180.0;

	/** Distance horizontale entre deux points lat/lon (m), au rayon du site. */
	double GroundDistanceM(double LatA, double LonA, double LatB, double LonB)
	{
		const Vec3d A = FromLatLonHeight(LatA, LonA, -1926.0);
		const Vec3d B = FromLatLonHeight(LatB, LonB, -1926.0);
		return DistanceM(A, B);
	}

	Vec3d Offset(const Vec3d& Origin, double EastM, double NorthM, double UpM = 0.0)
	{
		Vec3d E, N, U;
		LocalFrameAt(Origin, E, N, U);
		return Vec3d{ Origin.X + E.X * EastM + N.X * NorthM + U.X * UpM,
			Origin.Y + E.Y * EastM + N.Y * NorthM + U.Y * UpM,
			Origin.Z + E.Z * EastM + N.Z * NorthM + U.Z * UpM };
	}

	LocalXY Rel(const HeritageCatalog& C, const char* From, const char* To)
	{
		return ToLocalXY(C.FindObject(From)->Base.Where, C.FindObject(To)->Base.Where);
	}

	// --------------------------------------------------------------------
	// Faux minimaux.
	// --------------------------------------------------------------------

	class FakeEconomy final : public IEconomyAuthority
	{
	public:
		int Submits = 0;
		std::map<uint64_t, TxRecord> Seen;
		std::set<uint32_t> Scanned;
		uint64_t Ledger = 0;
		CurrencyAmounts Balance;

		TxRecord Submit(const TxRequest& R) override
		{
			++Submits;
			auto It = Seen.find(R.Id.Key());
			if (It != Seen.end()) return It->second;
			TxRecord Rec;
			Rec.Request = R;
			if (R.Kind == TxKind::Scan)
			{
				if (Scanned.count(R.Target)) Rec.Status = TxStatus::AlreadyScanned;
				else { Scanned.insert(R.Target); Rec.Delta[Currency::Heritage] = 1; }
			}
			else if (R.Kind == TxKind::Certification)
			{
				Rec.Delta[Currency::Certification] = R.Quantity / 1000000; // 100 m² par point (factice)
			}
			else
			{
				Rec.Status = TxStatus::UnknownTarget;
			}
			if (Rec.IsAccepted())
			{
				Rec.LedgerIndex = ++Ledger;
				for (int K = 0; K < kNumCurrencies; ++K) Balance.Values[K] += Rec.Delta.Values[K];
				Seen.emplace(R.Id.Key(), Rec);
			}
			return Rec;
		}
		WalletView GetWallet() const override { WalletView W; W.Balances = Balance; W.LedgerSize = Ledger; return W; }
		void GetMatrix(std::vector<MatrixNodeView>& Out) const override { Out.clear(); }
		ToolModifiers GetToolModifiers(ToolId) const override { return ToolModifiers{}; }
		bool IsToolUnlocked(ToolId) const override { return true; }
		bool IsMachineUnlocked(MachineId) const override { return false; }
		uint64_t StateHash() const override { return Ledger; }
	};

	struct RecordingSink final : public IGameEventSink
	{
		std::vector<GameEvent> Events;
		void OnGameEvent(const GameEvent& E) override { Events.push_back(E); }
		int Count(GameEventType T) const
		{
			int N = 0;
			for (const GameEvent& E : Events) N += (E.Type == T) ? 1 : 0;
			return N;
		}
	};

	PanGround::PanParallelFor MakePool()
	{
		unsigned HW = std::thread::hardware_concurrency();
		const int Threads = HW == 0 ? 2 : int(HW > 8 ? 8 : HW);
		return [Threads](int NumTasks, const std::function<void(int)>& Task)
		{
			std::atomic<int> Next(0);
			auto Worker = [&]() { for (int T = Next++; T < NumTasks; T = Next++) Task(T); };
			std::vector<std::thread> Pool;
			for (int K = 1; K < Threads; ++K) Pool.emplace_back(Worker);
			Worker();
			for (auto& Th : Pool) Th.join();
		};
	}

	// --------------------------------------------------------------------

	void TestCatalog(const HeritageCatalog& C)
	{
		CHECK(C.IsValid());
		if (!C.IsValid()) std::printf("  erreur : %s\n", C.GetError().c_str());
		CHECK(C.Sites().size() == 1);
		CHECK(C.Objects().size() >= 7);
		CHECK(C.Zones().size() == 1);

		// Règle 5 : identifiants = KeyToId(clé), uniques.
		std::set<uint32_t> Ids;
		for (const ObjectInfo& O : C.Objects())
		{
			CHECK(O.Base.Object == KeyToId(O.Base.Key.c_str()));
			CHECK(Ids.insert(O.Base.Object).second);
			// Chaque position cite au moins une source connue.
			CHECK(!O.Sources.empty());
			for (const std::string& S : O.Sources) CHECK(C.FindSource(S) != nullptr);
			// « Position estimée » au-delà de 3 m d'incertitude.
			if (O.UncertaintyM > kEstimatedAboveM) CHECK(O.Base.bEstimatedPosition);
			CHECK(O.FootprintRadiusM > 0.0);
			CHECK(O.NameKey == "patrimoine." + O.Base.Key + ".nom");
		}
		for (const SourceInfo& S : C.Sources()) CHECK(!S.Citation.empty() && !S.Url.empty());

		// Objets que le GDD §2.3 demande de placer.
		for (const char* Key : { "etage_descente", "drapeau", "sismometre", "retroreflecteur", "disque_commemoratif", "sacs_largues", "traces_little_west" })
		{
			CHECK(C.FindObject(Key) != nullptr);
		}

		// Interface du contrat 7.
		std::vector<HeritageSite> Sites;
		std::vector<HeritageObject> Objects;
		std::vector<ForbiddenZone> Zones;
		C.GetSites(Sites);
		C.GetObjects(Objects);
		C.GetForbiddenZones(Zones);
		CHECK(Sites.size() == C.Sites().size() && Objects.size() == C.Objects().size() && Zones.size() == C.Zones().size());
		CHECK(Sites[0].Key == "base_tranquillite" && Sites[0].Site == KeyToId("base_tranquillite"));
	}

	void TestPositions(const HeritageCatalog& C)
	{
		const ObjectInfo* LM = C.FindObject("etage_descente");
		CHECK(LM && !LM->Base.bEstimatedPosition);
		if (!LM) return;
		// Gate T1 du GDD : étage d'Apollo 11 à ±10 m des coordonnées publiées.
		const double ToLroc = GroundDistanceM(LM->LatDeg, LM->LonDeg, 0.67416, 23.47314);
		const double ToDavies = GroundDistanceM(LM->LatDeg, LM->LonDeg, 0.67409, 23.47298);
		std::printf("  LM : %.6f N %.6f E ; écart LROC 2016 %.3f m, Davies 1987 %.2f m\n", LM->LatDeg, LM->LonDeg, ToLroc, ToDavies);
		CHECK(ToLroc < 0.5);       // objectif ±2 m (Proposition), mesure LROC ±0,3 m
		CHECK(ToDavies < 10.0);    // gate T1
		CHECK(std::fabs(LM->HeightM - (-1926.0)) < 0.01);
		// Le POC place le site aux mêmes coordonnées (FPanMoon::Apollo11Lat/Lon).
		CHECK(GroundDistanceM(LM->LatDeg, LM->LonDeg, 0.67416, 23.47314) < 0.01);

		// Sismomètre : mesure LROC directe, ~28,5 m au sud.
		const ObjectInfo* PSE = C.FindObject("sismometre");
		CHECK(PSE && GroundDistanceM(PSE->LatDeg, PSE->LonDeg, 0.67322, 23.47315) < 0.01);
		const LocalXY Pse = Rel(C, "etage_descente", "sismometre");
		CHECK(Pse.NorthM < -27.5 && Pse.NorthM > -29.5 && std::fabs(Pse.EastM) < 1.0);

		// Rétroréflecteur : écart Davies (LRRR - LM) ; contrôles ALSJ (18 m du patin sud) et ILRS.
		const ObjectInfo* LR = C.FindObject("retroreflecteur");
		const LocalXY Lrrr = Rel(C, "etage_descente", "retroreflecteur");
		const double LrrrFromCenter = std::sqrt(Lrrr.EastM * Lrrr.EastM + Lrrr.NorthM * Lrrr.NorthM);
		std::printf("  LRRR : %.2f m est, %.2f m nord du LM ; ALSJ « 18 m du patin sud » => %.1f m\n", Lrrr.EastM, Lrrr.NorthM, 4.7 + 18.0);
		CHECK(std::fabs(LrrrFromCenter - (4.7 + 18.0)) < 2.5);
		CHECK(LR && GroundDistanceM(LR->LatDeg, LR->LonDeg, 0.6734, 23.4731) < 0.5e-4 * 2.0 * kMetersPerDegAtSite);
		// Le LRRR est au nord du sismomètre (le sismomètre est le plus loin, ALSJ / USGS).
		CHECK(Lrrr.NorthM > Pse.NorthM);

		// Traces de Little West : Pan 5 de l'ALSJ, cohérent avec « ~60 m à l'est » (SP-214)
		// et « ~50 m à l'est » (LROC) pour le bord du cratère.
		const LocalXY Lw = Rel(C, "etage_descente", "traces_little_west");
		CHECK(Lw.EastM > 45.0 && Lw.EastM < 60.0 && Lw.NorthM < 0.0);

		// Caméra TV : ~21 m du LM (bloc f à 31 m du LM et 10 m à l'ouest de la caméra).
		const LocalXY Tv = Rel(C, "etage_descente", "camera_tv");
		const double TvDist = std::sqrt(Tv.EastM * Tv.EastM + Tv.NorthM * Tv.NorthM);
		CHECK(TvDist > 15.0 && TvDist < 27.0 && Tv.EastM < 0.0);

		// Objets estimés : bien signalés.
		for (const char* Key : { "drapeau", "camera_tv", "disque_commemoratif", "sacs_largues" })
		{
			const ObjectInfo* O = C.FindObject(Key);
			CHECK(O && O->Base.bEstimatedPosition);
		}
		for (const char* Key : { "etage_descente", "sismometre", "retroreflecteur" })
		{
			const ObjectInfo* O = C.FindObject(Key);
			CHECK(O && !O->Base.bEstimatedPosition);
		}
		for (const ObjectInfo& O : C.Objects())
		{
			const LocalXY P = ToLocalXY(LM->Base.Where, O.Base.Where);
			std::printf("  %-22s %8.2f E %8.2f N  ±%.1f m %s\n", O.Base.Key.c_str(), P.EastM, P.NorthM, O.UncertaintyM,
				O.Base.bEstimatedPosition ? "(position estimée)" : "");
		}
	}

	void TestZones(const HeritageCatalog& C)
	{
		const SiteInfo& S = C.Sites()[0];
		const ForbiddenZone& Z = C.Zones()[0];
		CHECK(Z.Shape == ZoneShape::Circle && std::fabs(Z.RadiusM - 75.0) < 1e-12);
		CHECK(Z.Site == S.Base.Site);
		CHECK(DistanceM(Z.Center, C.FindObject("etage_descente")->Base.Where) < 1e-9);

		// Tous les objets, emprise comprise, sont dans le périmètre.
		for (const ObjectInfo& O : C.Objects())
		{
			const LocalXY P = ToLocalXY(Z.Center, O.Base.Where);
			CHECK(std::sqrt(P.EastM * P.EastM + P.NorthM * P.NorthM) + O.FootprintRadiusM < Z.RadiusM);
			CHECK(C.IsForbidden(O.Base.Where));
		}

		// Bord à 75 m dans 32 directions, hauteur ignorée (joueur debout, outil au sol).
		int Inside = 0, Outside = 0;
		for (int K = 0; K < 32; ++K)
		{
			const double A = 2.0 * 3.14159265358979323846 * K / 32.0;
			const double CA = std::cos(A), SA = std::sin(A);
			for (double Up : { -3.0, 0.0, 1.8, 40.0 })
			{
				Inside += C.IsForbidden(Offset(Z.Center, 74.9 * CA, 74.9 * SA, Up)) ? 1 : 0;
				Outside += C.IsForbidden(Offset(Z.Center, 75.1 * CA, 75.1 * SA, Up)) ? 0 : 1;
			}
		}
		CHECK(Inside == 128 && Outside == 128);
		CHECK(C.ForbiddenZoneAt(Z.Center) == KeyToId("zone_apollo11_artefacts"));

		// Rayon calme : 50 m au-delà du périmètre (Proposition).
		CHECK(C.QuietSiteAt(Offset(S.Base.Center, 120.0, 0.0)) == S.Base.Site);
		CHECK(C.QuietSiteAt(Offset(S.Base.Center, 0.0, -130.0)) == 0);

		// Aire traitée = pi × 75² m² en cm².
		const double Expected = 3.14159265358979323846 * 75.0 * 75.0 * 1e4;
		CHECK(std::llabs(S.TreatedAreaCm2 - (long long)std::llround(Expected)) == 0);

		// 0 m² nettoyé dans le périmètre : grille de 20 cm sur 160 m de côté ;
		// tout point à moins de 75 m du centre est refusé, tout point au-delà accepté.
		long long Wrong = 0, Forbidden = 0;
		for (int I = -400; I <= 400; ++I)
		{
			for (int J = -400; J <= 400; ++J)
			{
				const double E = 0.2 * I, N = 0.2 * J;
				const double R = std::sqrt(E * E + N * N);
				if (std::fabs(R - 75.0) < 1e-6) continue;
				const bool bF = C.IsForbidden(Offset(Z.Center, E, N));
				Forbidden += bF ? 1 : 0;
				if (bF != (R < 75.0)) ++Wrong;
			}
		}
		const double ForbiddenM2 = double(Forbidden) * 0.04;
		std::printf("  périmètre : %.0f m² refusés sur la grille de 20 cm (attendu %.0f m²), %lld erreurs\n",
			ForbiddenM2, Expected / 1e4, Wrong);
		CHECK(Wrong == 0);
		CHECK(std::fabs(ForbiddenM2 - Expected / 1e4) < 15.0);
	}

	void TestScan(const HeritageCatalog& C)
	{
		FakeEconomy Eco;
		RecordingSink Sink;
		uint32_t HostSeq = 0;
		HeritageScanAuthority Auth(C, Eco, &Sink, [&HostSeq]() { return CommandId{ kNoPlayer, ++HostSeq }; });
		const SiteInfo& S = C.Sites()[0];
		const ObjectInfo* Flag = C.FindObject("drapeau");
		const ObjectInfo* Lm = C.FindObject("etage_descente");

		// Depuis l'extérieur du périmètre, à 100 m du drapeau : accepté.
		ScanRequest R;
		R.Id = CommandId{ 7, 1 };
		R.Object = Flag->Base.Object;
		R.PlayerWhere = Offset(Flag->Base.Where, -100.0, 0.0, 1.8);
		R.TimeMs = 1000;
		ScanOutcome A = Auth.RequestScan(R);
		CHECK(A.IsAccepted());
		CHECK(A.Tx.Delta[Currency::Heritage] == 1);
		CHECK(A.bSiteTreated && A.TreatedAreaCm2 == S.TreatedAreaCm2);
		CHECK(A.CertificationTx.IsAccepted() && A.CertificationTx.Request.Kind == TxKind::Certification);
		CHECK(A.CertificationTx.Request.Quantity == S.TreatedAreaCm2 && A.CertificationTx.Request.Id.Player == kNoPlayer);
		CHECK(Sink.Count(GameEventType::HeritageScanned) == 1);
		CHECK(Sink.Events.back().Ref == Flag->Base.Object && Sink.Events.back().Value == 1 && Sink.Events.back().Player == 7);
		CHECK(Auth.IsSiteTreated(S.Base.Site));

		// Même commande renvoyée (perte réseau) : même issue, rien de neuf.
		const int SubmitsBefore = Eco.Submits;
		ScanOutcome Again = Auth.RequestScan(R);
		CHECK(Again.IsAccepted() && Again.Tx.LedgerIndex == A.Tx.LedgerIndex);
		CHECK(Eco.Submits == SubmitsBefore);
		CHECK(Sink.Count(GameEventType::HeritageScanned) == 1);

		// Un autre joueur rescanne le drapeau : refusé par l'économie (déjà scanné).
		ScanRequest R2 = R;
		R2.Id = CommandId{ 8, 1 };
		ScanOutcome B = Auth.RequestScan(R2);
		CHECK(B.Refusal == ScanRefusal::Economy && B.Tx.Status == TxStatus::AlreadyScanned);
		CHECK(Sink.Count(GameEventType::HeritageScanned) == 1);

		// Trop loin : 160 m.
		ScanRequest R3;
		R3.Id = CommandId{ 8, 2 };
		R3.Object = Lm->Base.Object;
		R3.PlayerWhere = Offset(Lm->Base.Where, 0.0, 160.0, 1.8);
		CHECK(Auth.RequestScan(R3).Refusal == ScanRefusal::OutOfRange);
		// Le même joueur s'approche et renvoie la même commande : acceptée.
		R3.PlayerWhere = Offset(Lm->Base.Where, 0.0, 140.0, 1.8);
		const ScanOutcome Near = Auth.RequestScan(R3);
		CHECK(Near.IsAccepted());
		// Le site n'est certifié qu'une fois.
		CHECK(!Near.bSiteTreated && HostSeq == 1);

		// Objet inconnu, commande invalide.
		ScanRequest R4 = R3;
		R4.Id = CommandId{ 8, 3 };
		R4.Object = KeyToId("objet_inexistant");
		CHECK(Auth.RequestScan(R4).Refusal == ScanRefusal::UnknownObject);
		ScanRequest R5 = R3;
		R5.Id = CommandId{ 8, 0 };
		CHECK(Auth.RequestScan(R5).Refusal == ScanRefusal::Malformed);

		// Tous les objets scannables se scannent depuis n'importe quel point du périmètre.
		const ForbiddenZone& Z = C.Zones()[0];
		double Worst = 0.0;
		for (const ObjectInfo& O : C.Objects())
		{
			for (int K = 0; K < 64; ++K)
			{
				const double An = 2.0 * 3.14159265358979323846 * K / 64.0;
				const LocalXY P = ToLocalXY(O.Base.Where, Offset(Z.Center, 75.5 * std::cos(An), 75.5 * std::sin(An)));
				const double D = std::sqrt(P.EastM * P.EastM + P.NorthM * P.NorthM);
				if (D > Worst) Worst = D;
			}
		}
		std::printf("  scan : objet le plus loin du périmètre à %.0f m (portée %.0f m)\n", Worst, S.ScanRangeM);
		CHECK(Worst < S.ScanRangeM);
	}

	void TestProximity(const HeritageCatalog& C)
	{
		RecordingSink Sink;
		SiteProximityTracker T(C, &Sink, 5.0);
		const SiteInfo& S = C.Sites()[0];
		const double Q = S.Base.QuietRadiusM;
		CHECK(T.Update(3, Offset(S.Base.Center, Q + 20.0, 0.0, 1.8), 0) == 0);
		CHECK(T.Update(3, Offset(S.Base.Center, Q - 1.0, 0.0, 1.8), 100) == S.Base.Site);
		CHECK(Sink.Count(GameEventType::SiteApproached) == 1 && Sink.Events.back().Ref == S.Base.Site);
		// Au bord : pas de clignotement dans la marge d'hystérésis.
		CHECK(T.Update(3, Offset(S.Base.Center, Q + 3.0, 0.0, 1.8), 200) == S.Base.Site);
		CHECK(T.Update(3, Offset(S.Base.Center, Q - 0.5, 0.0, 1.8), 300) == S.Base.Site);
		CHECK(Sink.Count(GameEventType::SiteApproached) == 1 && Sink.Count(GameEventType::SiteLeft) == 0);
		CHECK(T.Update(3, Offset(S.Base.Center, Q + 6.0, 0.0, 1.8), 400) == 0);
		CHECK(Sink.Count(GameEventType::SiteLeft) == 1);
		// Un autre joueur a son propre état.
		CHECK(T.CurrentSite(4) == 0 && T.CurrentSite(3) == 0);
	}

	void TestGround(const HeritageCatalog& C)
	{
		PanGround::PanGroundParams Base;
		const std::vector<SiteClearance> Cl = ComputeClearances(C, Base);
		CHECK(Cl.size() == 1);
		std::printf("  sol : emprise des objets %.1f m, cellule %.1f m (demi-diagonale), zéro cratères %.0f m, zéro blocs %.0f m, rampe %.0f m\n",
			Cl[0].ObjectsExtentM, FeatureCellHalfDiagonalM(C.Sites()[0].Base.Center, Base), Cl[0].CraterZeroM, Cl[0].RockZeroM, Cl[0].RampM);
		CHECK(Cl[0].CraterZeroM > Cl[0].ObjectsExtentM && Cl[0].RockZeroM > Cl[0].ObjectsExtentM);
		// Profil de densité.
		const double LatC = Cl[0].CenterLatDeg, LonC = Cl[0].CenterLonDeg;
		CHECK(HeritageDensityAt(Cl, LatC, LonC, false) == 0.0);
		CHECK(HeritageDensityAt(Cl, LatC, LonC, true) == 0.0);
		CHECK(HeritageDensityAt(Cl, LatC + 0.2, LonC, false) == 1.0);
		const double Mid = HeritageDensityAt(Cl, LatC + (Cl[0].CraterZeroM + 0.5 * Cl[0].RampM) / kMetersPerDegAtSite, LonC, false);
		CHECK(Mid > 0.4 && Mid < 0.6);

		// Empreinte du profil de densité sur une grille de 2 km : doit être la même
		// sur chaque compilateur et en fast-math (le semis en dépend).
		uint64_t DensityHash = kFnvOffset;
		for (int I = -40; I <= 40; ++I)
		{
			for (int J = -40; J <= 40; ++J)
			{
				for (bool bRocks : { false, true })
				{
					const double V = HeritageDensityAt(Cl, LatC + I * 25.0 / kMetersPerDegAtSite, LonC + J * 25.0 / kMetersPerDegAtSite, bRocks);
					uint64_t Bits = 0;
					std::memcpy(&Bits, &V, sizeof(Bits));
					DensityHash = HashU64(DensityHash, Bits);
				}
			}
		}
		std::printf("empreinte densité %016llx\n", (unsigned long long)DensityHash);

		// Densités existantes conservées et multipliées.
		PanGround::PanGroundParams WithAge;
		WithAge.craterDensityAt = [](double, double) { return 0.5; };
		ApplyHeritageDensity(C, WithAge);
		CHECK(WithAge.craterDensityAt(LatC + 0.2, LonC) == 0.5);
		CHECK(WithAge.craterDensityAt(LatC, LonC) == 0.0);
		CHECK(WithAge.rockDensityAt(LatC + 0.2, LonC) == 1.0);

		// Disques d'exclusion fins (proposition au lot B) : un par objet.
		const std::vector<ExclusionDisc> Discs = MakeExclusionDiscs(C);
		CHECK(Discs.size() == C.Objects().size());
		for (size_t K = 0; K < Discs.size(); ++K)
		{
			const ObjectInfo& O = C.Objects()[K];
			CHECK(Discs[K].Object == O.Base.Object && std::fabs(Discs[K].RadiusM - (O.FootprintRadiusM + 0.5)) < 1e-12);
			const double N = std::sqrt(Discs[K].Dir[0] * Discs[K].Dir[0] + Discs[K].Dir[1] * Discs[K].Dir[1] + Discs[K].Dir[2] * Discs[K].Dir[2]);
			CHECK(std::fabs(N - 1.0) < 1e-12);
		}

		// Vrais patchs du lot B (512 m, pas de 0,5 m) centrés sur le LM, plusieurs graines.
		PanBench::SyntheticSampler Sampler;
		Sampler.BuildWindow(LatC, LonC, 0.03);
		const PanGround::PanParallelFor Pool = MakePool();
		PanGround::PanGroundParams Protected;
		ApplyHeritageDensity(C, Protected);
		// Graines choisies parmi d'autres : la première donne des intrusions sans protection.
		const uint64_t Seeds[] = { 42, 1, 2, 3, 5, 8, 13, 21, 34, 55, 89, 144 };
		int RawIntrusions = 0, ProtIntrusions = 0, SeedsWithRaw = 0;
		size_t CratersNear = 0, CratersFar = 0;
		uint64_t ProtectedHash = 0, RawHash = 0;
		for (uint64_t Seed : Seeds)
		{
			PanGround::PanPatchRequest Req;
			Req.latDeg = LatC;
			Req.lonDeg = LonC;
			Req.seed = Seed;
			const PanGround::PanPatchResult Raw = PanGround::BuildGroundPatch(Req, Sampler, Base, Pool);
			const PanGround::PanPatchResult Prot = PanGround::BuildGroundPatch(Req, Sampler, Protected, Pool);
			CHECK(Raw.valid && Prot.valid);
			const std::vector<GroundIntrusion> RawI = FindGroundIntrusions(C, Raw, Base);
			const std::vector<GroundIntrusion> ProtI = FindGroundIntrusions(C, Prot, Protected);
			RawIntrusions += int(RawI.size());
			SeedsWithRaw += RawI.empty() ? 0 : 1;
			ProtIntrusions += int(ProtI.size());
			for (const GroundIntrusion& I : ProtI)
			{
				std::printf("  INTRUSION graine %llu : objet %u, %s, %.1f m\n", (unsigned long long)Seed, I.Object, I.bRock ? "bloc" : "cratère", I.DistanceM);
			}
			for (const PanGround::Crater& Cr : Prot.craters)
			{
				const double D = std::sqrt(double(Cr.pos.x) * Cr.pos.x + double(Cr.pos.y) * Cr.pos.y);
				(D < 200.0 ? CratersNear : CratersFar) += 1;
			}
			if (Seed == 42) { ProtectedHash = Prot.hash; RawHash = Raw.hash; }
		}
		std::printf("  sol : %d intrusions sans protection (%d graines sur %zu), %d avec ; %zu cratères gardés hors du site\n",
			RawIntrusions, SeedsWithRaw, sizeof(Seeds) / sizeof(Seeds[0]), ProtIntrusions, CratersFar);
		std::printf("  sol : hash du patch, graine 42 : sans protection %016llx protégé %016llx\n",
			(unsigned long long)RawHash, (unsigned long long)ProtectedHash);
		CHECK(RawIntrusions > 0);   // le contrôle détecte bien quelque chose sans protection
		CHECK(ProtIntrusions == 0); // critère : aucun bloc ni cratère procédural sous un objet
		CHECK(CratersFar > 0);      // le reste du patch garde ses cratères
	}
}

int main()
{
	const HeritageCatalog C = HeritageCatalog::LoadBuiltIn();
	std::printf("Lot E0-8 : Base Tranquillité (contrats v%u, données v%d)\n", kVersion, kHeritageDataFormat);
	TestCatalog(C);
	if (!C.IsValid()) return 1;
	TestPositions(C);
	TestZones(C);
	TestScan(C);
	TestProximity(C);
	TestGround(C);
	std::printf("empreinte catalogue %016llx\n", (unsigned long long)C.ContentHash());
	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
