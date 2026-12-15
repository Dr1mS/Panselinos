// Pansélinos - Carte et globe (lot E0-19) : tests du cœur.
//
// Branché sur le vrai masque de propreté (E0-1) : des passages de balai près
// d'Apollo 11 doivent apparaître en blanc sur la carte, à toutes les échelles,
// chez l'hôte comme chez un joueur qui reçoit les deltas.
#include "Cleanliness/PanCleanliness.h"
#include "Map/PanMapModel.h"
#include "map_scenario_support.h"

#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
	using namespace Pan::Map;
	using Pan::Cleanliness::CleanlinessAuthority;

	int Failures = 0;
	int Checks = 0;

#define CHECK(Cond) \
	do { ++Checks; if (!(Cond)) { ++Failures; std::printf("ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #Cond); } } while (0)

	/** Remplace les espaces par des espaces insécables (attendus lisibles). */
	std::string Nb(const char* S)
	{
		std::string Out;
		for (const char* P = S; *P; ++P)
		{
			if (*P == ' ') Out += kNbsp;
			else Out += *P;
		}
		return Out;
	}

	void CheckEq(const std::string& Got, const std::string& Want, int Line)
	{
		++Checks;
		if (Got != Want)
		{
			++Failures;
			std::printf("ÉCHEC ligne %d : « %s » au lieu de « %s »\n", Line, Got.c_str(), Want.c_str());
		}
	}
#define CHECK_STR(Got, Want) CheckEq(Got, Want, __LINE__)

	// ------------------------------------------------------------------------

	void TestTexts()
	{
		const AreaCm2 M2 = Pan::Contracts::kCm2PerM2;
		CHECK_STR(FormatMoonPercent(0), Nb("0,000 000 000 000 %"));
		CHECK_STR(FormatMoonPercent(1 * M2), Nb("0,000 000 000 002 %"));
		CHECK_STR(FormatMoonPercent(10000 * M2), Nb("0,000 000 026 362 %"));  // fin de l'ère 0 (plan du hub)
		CHECK_STR(FormatMoonPercent(100000000 * M2), Nb("0,000 263 627 372 %"));
		CHECK_STR(FormatMoonPercent(300000000000000000LL), Nb("79,088 211 831 875 %"));
		CHECK_STR(FormatMoonPercent(kMoonAreaCm2 - 1), Nb("99,999 999 999 999 %"));  // jamais 100 % avant l'heure
		CHECK_STR(FormatMoonPercent(kMoonAreaCm2), Nb("100,000 000 000 000 %"));
		CHECK_STR(FormatMoonPercent(kMoonAreaCm2 * 2), Nb("100,000 000 000 000 %"));
		CHECK_STR(FormatMoonPercent(-5), Nb("0,000 000 000 000 %"));
		CHECK_STR(FormatMoonPercent(10000 * M2, 9), Nb("0,000 000 026 %"));  // l'exemple du plan

		// Le pourcentage ne recule jamais quand la surface augmente.
		std::string Prev = FormatMoonPercent(0);
		bool bMonotonic = true;
		for (AreaCm2 A = 0; A < 200 * M2; A += 3797)
		{
			const std::string S = FormatMoonPercent(A);
			if (S < Prev) bMonotonic = false;  // même longueur : ordre des chaînes = ordre des nombres
			Prev = S;
		}
		CHECK(bMonotonic);

		CHECK_STR(FormatArea(0), Nb("0,0 m\xC2\xB2"));
		CHECK_STR(FormatArea(34999), Nb("3,4 m\xC2\xB2"));
		CHECK_STR(FormatArea(99999), Nb("9,9 m\xC2\xB2"));
		CHECK_STR(FormatArea(10 * M2), Nb("10 m\xC2\xB2"));
		CHECK_STR(FormatArea(12345 * M2 + 9999), Nb("12 345 m\xC2\xB2"));
		CHECK_STR(FormatArea(AreaCm2(15) * 1000000 * M2), Nb("15 km\xC2\xB2"));
		CHECK_STR(FormatDistance(850.4), Nb("850 m"));
		CHECK_STR(FormatDistance(3240.0), Nb("3,2 km"));
		CHECK_STR(FormatDistance(1250000.0), Nb("1 250 km"));
		CHECK_STR(GroupThousands(-1234567), Nb("-1 234 567"));
	}

	// ------------------------------------------------------------------------

	/** Relit le masque jusqu'à ce qu'il ne reste rien en attente (budget de lecture). */
	size_t UpdateAll(MapCoverage& Map, const CleanlinessAuthority& Host, const std::vector<Vec3d>& Focus, bool bRects)
	{
		size_t Changed = Map.UpdateFromMask(Host, Focus, 160.0, bRects ? &Host : nullptr);
		while (Map.PendingReads() > 0) Changed += Map.UpdateFromMask(Host, Focus, 160.0, bRects ? &Host : nullptr);
		return Changed;
	}

	struct Site
	{
		MapTest::Plane L;
		uint32_t Seq = 0;
		int64_t TimeMs = 0;
	};

	/** Trois carrés nettoyés au balai et une allée, à l'est d'Apollo 11. */
	AreaCm2 CleanSite(CleanlinessAuthority& Auth, Site& S)
	{
		AreaCm2 A = 0;
		A += MapTest::SweepRect(Auth, S.L, 200.0, -20.0, 30.0, 30.0, 600, S.Seq, S.TimeMs);
		A += MapTest::SweepRect(Auth, S.L, 260.0, 40.0, 12.0, 20.0, 600, S.Seq, S.TimeMs);
		A += MapTest::Sweep(Auth, S.L, 215.0, 10.0, 215.0, 120.0, 600, S.Seq, S.TimeMs);
		return A;
	}

	void TestCoverage()
	{
		Site S;
		S.L = MapTest::MakePlane(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg);
		CleanlinessAuthority Host;
		MapCoverage HostMap;
		MapCoverage FullMap;  // même chose, relue en entier à chaque fois
		const std::vector<Vec3d> Focus = { MapTest::At(S.L, 230.0, 40.0) };
		Host.UpdateResidency(Focus);

		// Rien de nettoyé : la carte est vide.
		CHECK(UpdateAll(HostMap, Host, Focus, true) == 0);
		UpdateAll(FullMap, Host, Focus, false);
		CHECK(HostMap.Stats().Tiles == 0);

		// Première moitié, relecture, seconde moitié, relecture : le journal des
		// changements d'E0-1 suffit (rectangles), et donne la même carte qu'une relecture entière.
		AreaCm2 Cleaned = MapTest::SweepRect(Host, S.L, 200.0, -20.0, 30.0, 30.0, 600, S.Seq, S.TimeMs);
		UpdateAll(HostMap, Host, Focus, true);
		UpdateAll(FullMap, Host, Focus, false);
		std::vector<uint8_t> Delta1;
		HostMap.TakeDelta(Delta1);
		CHECK(!Delta1.empty());
		const size_t ReadBefore = HostMap.Stats().ReadTexels;
		Cleaned += MapTest::SweepRect(Host, S.L, 260.0, 40.0, 12.0, 20.0, 600, S.Seq, S.TimeMs);
		Cleaned += MapTest::Sweep(Host, S.L, 215.0, 10.0, 215.0, 120.0, 600, S.Seq, S.TimeMs);
		const size_t FullBefore = FullMap.Stats().ReadTexels;
		const size_t Changed = UpdateAll(HostMap, Host, Focus, true);
		UpdateAll(FullMap, Host, Focus, false);
		CHECK(Changed > 0);
		CHECK(HostMap.StateHash() == FullMap.StateHash());
		const size_t ReadPartial = HostMap.Stats().ReadTexels - ReadBefore;
		const size_t ReadFull = FullMap.Stats().ReadTexels - FullBefore;
		std::printf("carte : %zu tuiles, 2e lot : %zu texels relus par rectangles contre %zu en relisant tout\n",
			HostMap.Stats().Tiles, ReadPartial, ReadFull);
		CHECK(ReadPartial < ReadFull);

		// L'aire vue par la carte suit l'aire exacte de la propreté (à 10 % près au balai).
		const AreaCm2 Exact = Host.TeamCleanedCm2();
		const AreaCm2 Est = HostMap.EstimatedCleanCm2();
		std::printf("carte : aire exacte %" PRId64 " cm², estimée par la carte %" PRId64 " cm²\n", Exact, Est);
		CHECK(Exact == Cleaned);
		CHECK(Est > Exact * 90 / 100 && Est < Exact * 110 / 100);

		// Un joueur qui reçoit les deltas a la même carte ; un joueur qui arrive aussi.
		std::vector<uint8_t> Delta2;
		HostMap.TakeDelta(Delta2);
		MapCoverage Client;
		CHECK(Client.Import(Delta1));
		CHECK(Client.Import(Delta2));
		CHECK(Client.StateHash() == HostMap.StateHash());
		std::vector<uint8_t> Full;
		HostMap.ExportAll(Full);
		MapCoverage Late;
		CHECK(Late.Import(Full));
		CHECK(Late.StateHash() == HostMap.StateHash());
		std::printf("carte : delta %zu + %zu octets, état complet %zu octets\n", Delta1.size(), Delta2.size(), Full.size());
		std::vector<uint8_t> Nothing;
		HostMap.TakeDelta(Nothing);
		CHECK(Nothing.empty());

		// Octets invalides : refusés, état inchangé.
		std::vector<uint8_t> Cut(Full.begin(), Full.begin() + long(Full.size() / 2));
		const uint64_t Before = Late.StateHash();
		CHECK(!Late.Import(Cut));
		std::vector<uint8_t> Bad = Full;
		Bad[0] = 99;
		CHECK(!Late.Import(Bad));
		CHECK(Late.StateHash() == Before);

		// Budget dépassé : les vignettes anciennes se replient dans leur cellule
		// sans perdre d'aire ; une vignette qui revient reprend son aire.
		CoverageConfig Small;
		Small.MaxTiles = 2;
		MapCoverage Tiny(Small);
		CHECK(Tiny.Import(Full));
		CHECK(Tiny.Stats().Tiles == 2);
		CHECK(!Tiny.FoldedCells().empty());
		CHECK(Tiny.EstimatedCleanCm2() == HostMap.EstimatedCleanCm2());

		// Déterminisme : l'empreinte ne dépend que du masque d'E0-1 et de la géométrie stricte.
		// La CI la compare à tools/map/empreintes_reference.json.
		std::printf("EMPREINTE carte=%016" PRIx64 "\n", HostMap.StateHash());
	}

	// ------------------------------------------------------------------------

	/** Partage en coop (format 2) : niveaux, fusion au maximum, sorties, débit borné. */
	void TestCoverageMerge()
	{
		Site S;
		S.L = MapTest::MakePlane(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg);
		CleanlinessAuthority A, B;
		const std::vector<Vec3d> Focus = { MapTest::At(S.L, 230.0, 40.0) };
		A.UpdateResidency(Focus);
		B.UpdateResidency(Focus);
		// Deux masques qui se recouvrent en partie (deux hôtes de zone, Proposition PR 20).
		Site SB = S;
		MapTest::SweepRect(A, S.L, 200.0, -20.0, 30.0, 30.0, 600, S.Seq, S.TimeMs);
		MapTest::SweepRect(B, SB.L, 215.0, -10.0, 30.0, 12.0, 600, SB.Seq, SB.TimeMs);
		MapTest::Sweep(B, SB.L, 215.0, 10.0, 215.0, 120.0, 20, SB.Seq, SB.TimeMs);  // un trait de brosse

		MapCoverage MapA, MapB;
		UpdateAll(MapA, A, Focus, true);
		UpdateAll(MapB, B, Focus, true);

		// Pixels : 16 niveaux seulement (multiples de 17), et le trait de brosse reste visible.
		bool bLevels = true;
		std::vector<const TileThumb*> Tiles;
		MapB.AllTiles(Tiles);
		size_t Faint = 0;
		for (const TileThumb* T : Tiles)
		{
			for (int I = 0; I < kThumbPixels; ++I)
			{
				bLevels = bLevels && T->Px[I] % kLevelStep == 0;
				Faint += (T->Px[I] > 0 && T->Px[I] < 255) ? 1u : 0u;
			}
		}
		CHECK(bLevels);
		CHECK(Faint > 0);

		// Fusion au maximum : A puis B = B puis A = deux fois chaque = états complets croisés.
		std::vector<uint8_t> FullA, FullB, DeltaA, DeltaB;
		MapA.ExportAll(FullA);
		MapB.ExportAll(FullB);
		MapA.TakeDelta(DeltaA);
		MapB.TakeDelta(DeltaB);
		MapCoverage AB, BA, Twice;
		CHECK(AB.Import(DeltaA) && AB.Import(DeltaB));
		CHECK(BA.Import(FullB) && BA.Import(FullA));
		CHECK(Twice.Import(DeltaB) && Twice.Import(DeltaA) && Twice.Import(DeltaA) && Twice.Import(FullB));
		CHECK(AB.StateHash() == BA.StateHash());
		CHECK(AB.StateHash() == Twice.StateHash());
		CHECK(AB.StateHash() != MapA.StateHash());
		// Rien n'est perdu : chaque pixel est au moins celui de chaque source.
		bool bDominates = true;
		std::vector<const TileThumb*> FromA;
		MapA.AllTiles(FromA);
		for (const TileThumb* T : FromA)
		{
			const TileThumb* M = AB.Find(T->Tile);
			for (int I = 0; M && I < kThumbPixels; ++I) bDominates = bDominates && M->Px[I] >= T->Px[I];
			bDominates = bDominates && M;
		}
		CHECK(bDominates);
		// Un joueur ne réexpédie rien de ce qu'il reçoit.
		std::vector<uint8_t> Echo;
		AB.TakeDelta(Echo);
		CHECK(Echo.empty());

		// Hôte de zone (sorties : 0 joueurs, 1 Vérité) et Vérité (une sortie par hôte).
		MapCoverage HostA, HostB, Truth;
		const size_t AToTruth = HostA.AddOutlet();
		const size_t BToTruth = HostB.AddOutlet();
		const size_t TruthB = Truth.AddOutlet();  // sortie 0 : hôte A
		CHECK(HostA.NumOutlets() == 2 && Truth.NumOutlets() == 2);
		UpdateAll(HostA, A, Focus, true);
		UpdateAll(HostB, B, Focus, true);
		std::vector<uint8_t> UpA, UpB, ToA, ToB, BackToA;
		HostA.TakeDelta(UpA, AToTruth);
		HostB.TakeDelta(UpB, BToTruth);
		CHECK(Truth.ImportAndRelay(UpA, kPlayersOutlet) && Truth.ImportAndRelay(UpB, TruthB));
		Truth.TakeDelta(ToA, kPlayersOutlet);
		Truth.TakeDelta(ToB, TruthB);
		CHECK(!ToA.empty() && !ToB.empty());
		CHECK(ToA.size() < UpB.size() + 8);  // A ne reçoit que ce qui vient de B (rien de A en écho)
		CHECK(HostA.ImportAndRelay(ToA, AToTruth) && HostB.ImportAndRelay(ToB, BToTruth));
		HostA.TakeDelta(BackToA, AToTruth);
		CHECK(BackToA.empty());  // ce qui vient de la Vérité n'y repart pas
		CHECK(HostA.PendingDeltaTiles(kPlayersOutlet) > 0);  // mais part vers les joueurs de A
		CHECK(HostA.StateHash() == AB.StateHash() && HostB.StateHash() == AB.StateHash() && Truth.StateHash() == AB.StateHash());

		// Débit borné : par petits morceaux, le joueur finit avec la même carte.
		MapCoverage Small, Player;
		UpdateAll(Small, A, Focus, true);
		size_t Parts = 0, Largest = 0;
		for (;;)
		{
			std::vector<uint8_t> Part;
			Small.TakeDelta(Part, kPlayersOutlet, 64);
			if (Part.empty()) break;
			++Parts;
			Largest = std::max(Largest, Part.size());
			CHECK(Player.Import(Part));
		}
		std::printf("carte : delta borné à 64 octets : %zu morceaux, le plus gros %zu octets\n", Parts, Largest);
		CHECK(Parts > 1);
		CHECK(Player.StateHash() == Small.StateHash());

		// Un pixel ne redescend pas : une relecture d'un masque moins propre ne retire rien.
		CleanlinessAuthority Fresh;
		Fresh.UpdateResidency(Focus);
		const uint64_t Before = AB.StateHash();
		UpdateAll(AB, Fresh, Focus, false);
		CHECK(AB.StateHash() == Before);

		// Octets invalides : pas une tuile, même tuile deux fois, segment qui déborde, tronqué ;
		// état inchangé.
		std::vector<uint8_t> NotTile = { uint8_t(kMapVersion), 0, 1, 1, 1, 0, 0x1F };  // tuile 1 : pas une tuile
		CHECK(!Player.Import(NotTile));
		const MaskTileId T0 = Tiles.front()->Tile;
		std::vector<uint8_t> Twice2 = { uint8_t(kMapVersion), 0, 2 };
		for (uint64_t V = T0; ; V >>= 7) { Twice2.push_back(uint8_t((V & 0x7Fu) | (V >= 0x80u ? 0x80u : 0u))); if (V < 0x80u) break; }
		std::vector<uint8_t> Seg = { 1, 0, 0x1F };  // un segment : écart 0, 2 pixels au niveau 15
		Twice2.insert(Twice2.end(), Seg.begin(), Seg.end());
		Twice2.push_back(0);  // écart 0 : la même tuile
		Twice2.insert(Twice2.end(), Seg.begin(), Seg.end());
		CHECK(!Player.Import(Twice2));
		std::vector<uint8_t> Over = { uint8_t(kMapVersion), 0, 1 };
		for (uint64_t V = T0; ; V >>= 7) { Over.push_back(uint8_t((V & 0x7Fu) | (V >= 0x80u ? 0x80u : 0u))); if (V < 0x80u) break; }
		const std::vector<uint8_t> Big = { 1, 0x80, 0x07, 0xFF, 0x3F };  // écart 896, 512 pixels : hors vignette
		Over.insert(Over.end(), Big.begin(), Big.end());
		CHECK(!Player.Import(Over));
		std::vector<uint8_t> Empty = { uint8_t(kMapVersion), 0, 0 };
		CHECK(Player.Import(Empty));  // delta vide : accepté, sans effet
		std::vector<uint8_t> Cut(DeltaA.begin(), DeltaA.end() - 1);
		CHECK(!Player.Import(Cut));
		CHECK(Player.StateHash() == Small.StateHash());
	}

	/** Aperçu local d'un joueur (MaskRead::Preview) : affiché, jamais partagé ni compté,
	 *  remplacé à chaque relecture, oublié hors du rayon. Dernière relecture de l'hôte
	 *  quand une tuile sort de son rayon. */
	void TestCoveragePreview()
	{
		Site S;
		S.L = MapTest::MakePlane(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg);
		const std::vector<Vec3d> Focus = { MapTest::At(S.L, 230.0, 40.0) };
		const std::vector<Vec3d> Away = { MapTest::At(S.L, 9000.0, 9000.0) };
		CleanlinessAuthority Host, Mine;
		Host.UpdateResidency(Focus);
		Mine.UpdateResidency(Focus);
		Site SM = S;
		MapTest::SweepRect(Host, S.L, 200.0, -20.0, 30.0, 30.0, 600, S.Seq, S.TimeMs);
		MapTest::SweepRect(Mine, SM.L, 200.0, -20.0, 30.0, 30.0, 600, SM.Seq, SM.TimeMs);
		// La copie du joueur est en avance (passage que l'hôte refusera, ou pas encore rejoué).
		MapTest::SweepRect(Mine, SM.L, 240.0, -20.0, 10.0, 10.0, 600, SM.Seq, SM.TimeMs);

		MapCoverage HostMap, Player;
		UpdateAll(HostMap, Host, Focus, true);
		std::vector<uint8_t> Full;
		HostMap.ExportAll(Full);
		CHECK(Player.Import(Full));
		Player.UpdateFromMask(Mine, Focus, 160.0, &Mine, MaskRead::Preview);
		while (Player.PendingReads() > 0) Player.UpdateFromMask(Mine, Focus, 160.0, &Mine, MaskRead::Preview);
		const size_t Ahead = Player.PreviewAheadPixels();
		std::printf("carte : aperçu local en avance de %zu pixels sur %zu vignettes\n", Ahead, Player.PreviewTiles());
		CHECK(Ahead > 0);
		// Affiché, mais ni compté, ni dans l'empreinte, ni réexpédié, ni dans l'état complet.
		CHECK(Player.StateHash() == HostMap.StateHash());
		CHECK(Player.EstimatedCleanCm2() == HostMap.EstimatedCleanCm2());
		std::vector<uint8_t> Echo, Again;
		Player.TakeDelta(Echo);
		CHECK(Echo.empty());
		Player.ExportAll(Again);
		MapCoverage Late;
		CHECK(Late.Import(Again));
		CHECK(Late.StateHash() == HostMap.StateHash());
		std::vector<const TileThumb*> Shown;
		Player.AllTiles(Shown);
		size_t Brighter = 0;
		bool bOver = true;
		for (const TileThumb* T : Shown)
		{
			const TileThumb* H = HostMap.Find(T->Tile);
			for (int I = 0; I < kThumbPixels; ++I)
			{
				const uint8_t Team = H ? H->Px[I] : 0;
				bOver = bOver && T->Px[I] >= Team;
				Brighter += T->Px[I] > Team ? 1u : 0u;
			}
		}
		CHECK(bOver);
		CHECK(Brighter == Ahead);

		// Le delta de l'hôte arrive : l'aperçu reste par-dessus, l'équipe monte en dessous.
		MapTest::SweepRect(Host, S.L, 200.0, 20.0, 10.0, 10.0, 600, S.Seq, S.TimeMs);
		UpdateAll(HostMap, Host, Focus, true);
		std::vector<uint8_t> Delta;
		HostMap.TakeDelta(Delta);
		CHECK(Player.Import(Delta));
		CHECK(Player.StateHash() == HostMap.StateHash());
		CHECK(Player.PreviewAheadPixels() == Ahead);

		// Hors du rayon : l'aperçu est oublié, il ne reste que la carte de l'équipe.
		Player.UpdateFromMask(Mine, Away, 160.0, &Mine, MaskRead::Preview);
		CHECK(Player.PreviewTiles() == 0);
		CHECK(Player.PreviewAheadPixels() == 0);
		Shown.clear();
		Player.AllTiles(Shown);
		bool bSame = Shown.size() == HostMap.Stats().Tiles;
		for (const TileThumb* T : Shown)
		{
			const TileThumb* H = HostMap.Find(T->Tile);
			bSame = bSame && H && std::memcmp(T->Px, H->Px, kThumbPixels) == 0;
		}
		CHECK(bSame);

		// Relu d'une copie qui a rejoint l'hôte : l'aperçu est remplacé, pas cumulé.
		Player.UpdateFromMask(Host, Focus, 160.0, &Host, MaskRead::Preview);
		while (Player.PendingReads() > 0) Player.UpdateFromMask(Host, Focus, 160.0, &Host, MaskRead::Preview);
		CHECK(Player.PreviewAheadPixels() == 0);
		CHECK(Player.StateHash() == HostMap.StateHash());

		// Hôte : une tuile qui sort du rayon (téléportation) est relue une dernière fois
		// tant qu'elle est chargée ; les derniers passages ne manquent pas à la carte.
		MapTest::SweepRect(Host, S.L, 215.0, 30.0, 8.0, 8.0, 600, S.Seq, S.TimeMs);
		HostMap.UpdateFromMask(Host, Away, 160.0, &Host, MaskRead::Team);
		MapCoverage Fresh;
		UpdateAll(Fresh, Host, Focus, true);
		CHECK(HostMap.StateHash() == Fresh.StateHash());
	}

	void TestProjection()
	{
		const MapTest::Plane L = MapTest::MakePlane(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg);
		MapViewParams V;
		V.Center = L.Origin;
		V.WidthM = 3000.0;
		V.WidthPx = 600;
		V.HeightPx = 400;
		const MapProjector P(V);
		CHECK(std::fabs(P.MetersPerPixel() - 5.0) < 1e-9);
		double X, Y;
		CHECK(P.Project(L.Origin, X, Y));
		CHECK(std::fabs(X - 300.0) < 1e-6 && std::fabs(Y - 200.0) < 1e-6);
		// Nord en haut, est à droite : 100 m au nord = 20 pixels plus haut.
		CHECK(P.Project(MapTest::At(L, 0.0, 100.0), X, Y));
		CHECK(std::fabs(X - 300.0) < 0.01 && std::fabs(Y - 180.0) < 0.01);
		CHECK(P.Project(MapTest::At(L, 250.0, 0.0), X, Y));
		CHECK(std::fabs(X - 350.0) < 0.01);
		// Aller-retour pixel -> sol -> pixel.
		Vec3d G;
		CHECK(P.Unproject(123.25, 45.5, G));
		CHECK(P.Project(G, X, Y));
		CHECK(std::fabs(X - 123.25) < 1e-4 && std::fabs(Y - 45.5) < 1e-4);
		// La face opposée n'est pas visible.
		const Vec3d Anti{ -L.Origin.X, -L.Origin.Y, -L.Origin.Z };
		CHECK(!P.Project(Anti, X, Y));
		// Tournée (cap 90° en haut) : l'est passe en haut.
		MapViewParams VR = V;
		VR.RotationRad = 3.14159265358979323846 / 2.0;
		const MapProjector PR(VR);
		CHECK(PR.Project(MapTest::At(L, 250.0, 0.0), X, Y));
		CHECK(std::fabs(X - 300.0) < 0.01 && std::fabs(Y - 150.0) < 0.01);
		// Lune entière : le disque tient dans l'image.
		MapViewParams VW = V;
		VW.WidthM = 3700000.0;
		VW.WidthPx = VW.HeightPx = 370;
		const MapProjector PW(VW);
		CHECK(PW.Unproject(185.0, 185.0 - 173.0, G));
		CHECK(!PW.Unproject(185.0, 185.0 - 175.0, G));
		CHECK(PW.ViewCosine(185.0, 185.0) > 0.999);

		const ScaleBar S = MakeScaleBar(5.0, 150.f);  // 750 m au plus
		CHECK(std::fabs(S.LengthM - 500.0) < 1e-9 && std::fabs(S.LengthPx - 100.f) < 1e-3f);
		CHECK_STR(S.Label, Nb("500 m"));

		std::vector<std::vector<float>> Lines;
		BuildGraticule(PW, 15.0, Lines);
		CHECK(Lines.size() > 10);
	}

	// ------------------------------------------------------------------------

	void TestRaster()
	{
		Site S;
		S.L = MapTest::MakePlane(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg);
		CleanlinessAuthority Host;
		const std::vector<Vec3d> Focus = { MapTest::At(S.L, 230.0, 40.0) };
		Host.UpdateResidency(Focus);
		CleanSite(Host, S);
		MapCoverage Map;
		UpdateAll(Map, Host, Focus, true);

		// Carte de 3 km sur 600 px (5 m par pixel), centrée sur Apollo 11.
		MapViewParams V;
		V.Center = S.L.Origin;
		V.WidthM = 3000.0;
		V.WidthPx = V.HeightPx = 600;
		const MapProjector P(V);
		std::vector<uint8_t> Img;
		RasterCoverage(Map, P, Img);
		double X, Y;
		P.Project(MapTest::At(S.L, 215.0, -5.0), X, Y);  // milieu du grand carré
		const uint8_t Inside = Img[size_t(Y) * 600 + size_t(X)];
		P.Project(MapTest::At(S.L, -300.0, 300.0), X, Y);  // loin de tout
		const uint8_t Outside = Img[size_t(Y) * 600 + size_t(X)];
		std::printf("carte 3 km : %u dans le carré nettoyé, %u ailleurs\n", unsigned(Inside), unsigned(Outside));
		CHECK(Inside >= 240);
		CHECK(Outside == 0);
		size_t Lit = 0;
		for (uint8_t B : Img) Lit += B > 0 ? 1u : 0u;
		// ~1 500 m² nettoyés sur des pixels de 25 m² : de l'ordre de 60 à 150 pixels allumés.
		std::printf("carte 3 km : %zu pixels allumés\n", Lit);
		CHECK(Lit > 40 && Lit < 250);

		// Un seul trait de brosse à dents (2 cm) se voit sur la carte de 3 km.
		MapTest::Sweep(Host, S.L, 100.0, 100.0, 103.0, 100.0, 20, S.Seq, S.TimeMs);
		UpdateAll(Map, Host, { MapTest::At(S.L, 100.0, 100.0) }, true);
		RasterCoverage(Map, P, Img);
		P.Project(MapTest::At(S.L, 101.5, 100.0), X, Y);
		uint8_t Brush = 0;
		for (int DY = -1; DY <= 1; ++DY)
			for (int DX = -1; DX <= 1; ++DX)
			{
				const uint8_t B = Img[size_t(int(Y) + DY) * 600 + size_t(int(X) + DX)];
				Brush = B > Brush ? B : Brush;
			}
		std::printf("carte 3 km : trait de brosse de 3 m vu à %u\n", unsigned(Brush));
		CHECK(Brush >= uint8_t(0.35 * 255));

		// Lune entière : le site tient dans un pixel ou deux, mais reste visible.
		MapViewParams VW = V;
		VW.WidthM = 3700000.0;
		VW.WidthPx = VW.HeightPx = 512;
		const MapProjector PW(VW);
		RasterCoverage(Map, PW, Img);
		uint8_t Max = 0;
		size_t LitW = 0;
		for (uint8_t B : Img) { Max = B > Max ? B : Max; LitW += B > 0 ? 1u : 0u; }
		std::printf("Lune entière : %zu pixels allumés, maximum %u\n", LitW, unsigned(Max));
		CHECK(LitW >= 1 && LitW <= 4);
		CHECK(Max >= uint8_t(0.35 * 255));

		// Texture équirectangulaire du globe 3D : même chose, au bon endroit.
		RasterCoverageEquirect(Map, 720, 360, Img);
		size_t LitE = 0;
		size_t Col = 0, Row = 0;
		for (size_t I = 0; I < Img.size(); ++I)
		{
			if (Img[I] > 0) { ++LitE; Col = I % 720; Row = I / 720; }
		}
		CHECK(LitE >= 1 && LitE <= 4);
		CHECK(Col == size_t((MapTest::kApollo11LonDeg + 180.0) / 360.0 * 720.0 - 0.5)
			|| Col == size_t((MapTest::kApollo11LonDeg + 180.0) / 360.0 * 720.0 + 0.5));
		CHECK(Row == 178 || Row == 179);

		// Relief : sans données, un disque gris ombré ; avec un relief, les pentes se lisent.
		struct Bumps final : IReliefSampler
		{
			bool HeightM(double LatDeg, double LonDeg, double& OutM) const override
			{
				OutM = 200.0 * std::sin(LatDeg * 300.0) * std::cos(LonDeg * 300.0);
				return true;
			}
		} Relief;
		std::vector<uint8_t> Flat, Shaded;
		RasterRelief(PW, nullptr, Vec3d{}, Flat);
		CHECK(Flat[0] == 0);                     // coin : hors du disque
		CHECK(Flat[256 * 512 + 256] > 0);        // centre : sur la Lune
		MapViewParams VL = V;
		VL.WidthPx = VL.HeightPx = 64;
		RasterRelief(MapProjector(VL), &Relief, Vec3d{}, Shaded);
		uint8_t Lo = 255, Hi = 0;
		for (uint8_t B : Shaded) { Lo = B < Lo ? B : Lo; Hi = B > Hi ? B : Hi; }
		CHECK(Hi > Lo + 20);
	}

	// ------------------------------------------------------------------------

	void TestMarkers()
	{
		const MapTest::Plane L = MapTest::MakePlane(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg);
		MapViewParams V;
		V.Center = L.Origin;
		V.WidthM = 3000.0;
		V.WidthPx = V.HeightPx = 600;
		const MapProjector P(V);
		std::vector<MapMarker> M(5);
		M[0].Kind = MarkerKind::Self;
		M[0].Where = L.Origin;
		M[0].HeadingRad = 1.0;
		M[1].Kind = MarkerKind::Hq;
		M[1].Where = MapTest::At(L, 0.0, 5000.0);          // 5 km au nord : hors de la carte
		M[2].Kind = MarkerKind::Heritage;
		M[2].Where = MapTest::At(L, 6000.0, 0.0);          // hors de la carte : pas de flèche
		M[3].Kind = MarkerKind::Teammate;
		M[3].Where = MapTest::At(L, 4.0, 3.0);             // 5 m : se fond dans « vous »
		M[4].Kind = MarkerKind::Depot;
		M[4].Where = MapTest::At(L, 400.0, 0.0);
		std::vector<PlacedMarker> Out;
		PlaceMarkers(P, M, &L.Origin, Out);
		CHECK(Out.size() == 3);
		CHECK(Out[0].Marker.Kind == MarkerKind::Self && Out[0].GroupCount == 2);
		CHECK(std::fabs(Out[0].ScreenAngleRad - 1.0f) < 1e-6f);
		bool bHqOnTopEdge = false, bDepot = false;
		for (const PlacedMarker& PM : Out)
		{
			if (PM.Marker.Kind == MarkerKind::Hq)
			{
				bHqOnTopEdge = PM.bOnEdge && std::fabs(PM.X - 300.f) < 0.5f && std::fabs(PM.Y - 14.f) < 0.5f
					&& std::fabs(PM.ScreenAngleRad) < 1e-4f && std::fabs(PM.DistanceM - 5000.0) < 5.0;
			}
			if (PM.Marker.Kind == MarkerKind::Depot) bDepot = !PM.bOnEdge && std::fabs(PM.X - 380.f) < 0.5f;
		}
		CHECK(bHqOnTopEdge);
		CHECK(bDepot);
		CHECK(KeepsEdgePointer(MarkerKind::Teammate) && !KeepsEdgePointer(MarkerKind::Rocket));
	}

	// ------------------------------------------------------------------------

	void TestPocketMap()
	{
		const MapTest::Plane L = MapTest::MakePlane(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg);
		PocketMap Map;
		MapInputs In;
		In.SelfPos = L.Origin;
		In.TeamCleanedCm2 = 10000 * Pan::Contracts::kCm2PerM2;
		In.SelfCleanedCm2 = 2500 * Pan::Contracts::kCm2PerM2;
		Map.Update(In, 0.016);
		CHECK(!Map.IsOpen() && !Map.Frame().bOpen && Map.Frame().Opacity == 0.f);

		Map.Apply(MapAction::ZoomOut);  // fermée : la molette ne fait rien
		Map.Apply(MapAction::Toggle);   // M ou « , »
		Map.Update(In, 0.016);
		CHECK(Map.IsOpen() && Map.Frame().bImageDirty);
		CHECK(std::fabs(Map.Frame().View.WidthM - 3000.0) < 1e-9);  // s'ouvre à 3 km
		CHECK(Map.Frame().Lines.size() == 3);
		CHECK_STR(Map.Frame().Lines[0].Value, Nb("10 000 m\xC2\xB2"));
		CHECK_STR(Map.Frame().Lines[1].Value, Nb("0,000 000 026 362 %"));
		CHECK(!Map.Frame().Markers.empty() && Map.Frame().Markers[0].Marker.Kind == MarkerKind::Self);
		Map.Update(In, 0.016);
		CHECK(!Map.Frame().bImageDirty);  // rien n'a bougé : pas d'image à refaire

		// On marche 20 m (4 pixels) : l'image suit.
		In.SelfPos = MapTest::At(L, 20.0, 0.0);
		Map.Update(In, 0.016);
		CHECK(Map.Frame().bImageDirty);
		// La couverture change : image refaite, mais au plus 2 fois par seconde.
		In.CoverageRevision = 7;
		Map.Update(In, 0.1);
		CHECK(!Map.Frame().bImageDirty);
		Map.Update(In, 0.5);
		CHECK(Map.Frame().bImageDirty);

		// Dix crans vers l'arrière : la Lune entière.
		for (int K = 0; K < 15; ++K) Map.Apply(MapAction::ZoomOut);
		for (int K = 0; K < 60; ++K) Map.Update(In, 0.016);
		CHECK(Map.Frame().bWholeMoon && Map.Frame().bGraticule);
		CHECK(Map.Frame().ZoomStep == Map.Frame().NumZoomSteps - 1);
		// Fermer puis rouvrir : retour à 3 km.
		Map.Apply(MapAction::Toggle);
		for (int K = 0; K < 20; ++K) Map.Update(In, 0.016);
		CHECK(!Map.IsOpen() && Map.Frame().Opacity == 0.f);
		Map.Apply(MapAction::Toggle);
		Map.Update(In, 0.016);
		CHECK(std::fabs(Map.Frame().View.WidthM - 3000.0) < 1e-9);
		Map.Apply(MapAction::Close);
		CHECK(!Map.IsOpen());
	}

	void TestGlobe()
	{
		const Vec3d Hq = Pan::Contracts::FromLatLonHeight(MapTest::kApollo11LatDeg, MapTest::kApollo11LonDeg, 0.0);
		HqGlobe Globe(Hq);
		MapInputs In;
		MapMarker HqMarker;
		HqMarker.Kind = MarkerKind::Hq;
		HqMarker.Where = Hq;
		In.Markers.push_back(HqMarker);
		Globe.Update(In, 0.016);
		CHECK(Globe.ShowAs3DGlobe() && Globe.Frame().bWholeMoon);
		CHECK(std::fabs(Globe.CenterLonDeg() - MapTest::kApollo11LonDeg) < 1e-6);
		// Au repos, il tourne tout seul ; un geste l'arrête, F le ramène au QG.
		for (int K = 0; K < 100; ++K) Globe.Update(In, 0.2);
		CHECK(std::fabs(Globe.CenterLonDeg() - MapTest::kApollo11LonDeg) > 20.0);
		Globe.Drag(40.0, 0.0);
		const double Lon = Globe.CenterLonDeg();
		Globe.Update(In, 1.0);
		CHECK(std::fabs(Globe.CenterLonDeg() - Lon) < 1e-9);
		Globe.Apply(MapAction::Recenter);
		Globe.Update(In, 0.016);
		CHECK(std::fabs(Globe.CenterLonDeg() - MapTest::kApollo11LonDeg) < 1e-6);
		// Zoom jusqu'à la carte locale : le globe 3D laisse place à la carte à plat.
		for (int K = 0; K < 15; ++K) Globe.Apply(MapAction::ZoomIn);
		for (int K = 0; K < 80; ++K) Globe.Update(In, 0.016);
		CHECK(!Globe.ShowAs3DGlobe());
		CHECK(std::fabs(Globe.Frame().View.WidthM - 3000.0) < 1e-6);
	}
}

int main()
{
	TestTexts();
	TestCoverage();
	TestCoverageMerge();
	TestCoveragePreview();
	TestProjection();
	TestRaster();
	TestMarkers();
	TestPocketMap();
	TestGlobe();
	std::printf("%d vérifications, %d échecs\n", Checks, Failures);
	if (Failures == 0) std::printf("OK\n");
	return Failures == 0 ? 0 : 1;
}
