// Pansélinos - test du lot E0-1 (propreté)
// Vérifie les critères du découpage : aire ±1 % sur 1 000 passages de 2 cm à
// 1 m, repasse = 0, zones interdites, refus, rejeu hôte / client, instantanés,
// sauvegarde, poussière, événements, et l'empreinte de référence (même hash
// avec g++, clang, et MSVC sur le PC).
#include "Cleanliness/PanCleanliness.h"
#include "PanCleanlinessDetail.h"
#include "scenario.h"

#include "GroundPatch/PanCubeSphere.h"

#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <utility>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::Cleanliness;
using PanTest::LocalPlane;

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

	// Apollo 11 (Base Tranquillité) et un coin du cube (cellules les plus déformées).
	constexpr double kApolloLat = 0.67408;
	constexpr double kApolloLon = 23.47297;
	constexpr double kCornerLat = 35.26439;
	constexpr double kCornerLon = 45.0;

	StrokeLimits OpenLimits()
	{
		StrokeLimits L;
		L.MaxDustG = int64_t(1) << 40;
		L.MaxWidthMm = kMaxStrokeWidthMm;
		L.MaxHeadSpeedMmPerS = 1000000;
		return L;
	}

	CleanStroke Prepare(CleanStroke S, PlayerId Player, uint32_t Seq, ToolId Tool = ToolId::BackpackVacuum)
	{
		S.Id.Player = Player;
		S.Id.Seq = Seq;
		S.Tool = Tool;
		S.DurationMs = 1000;
		S.TimeMs = int64_t(Seq) * 16;
		return S;
	}

	struct EventLog final : public IGameEventSink
	{
		std::vector<GameEvent> Events;
		void OnGameEvent(const GameEvent& E) override { Events.push_back(E); }
		int Count(GameEventType T) const
		{
			int N = 0;
			for (const GameEvent& E : Events) N += E.Type == T ? 1 : 0;
			return N;
		}
	};

	double RelErr(double Got, double Want) { return Want == 0.0 ? 0.0 : (Got - Want) / Want; }
	double Abs(double V) { return V < 0.0 ? -V : V; }

	// ------------------------------------------------------------------------

	void TestTileGeometry()
	{
		using namespace Pan::Cleanliness::Detail;
		PanGround::PanRng Rng(7);
		const uint32_t Count = uint32_t(1) << kTileLevel;
		int Checked = 0;
		for (int N = 0; N < 3000; ++N)
		{
			const int Face = int(Rng.Next() % 6);
			uint32_t I = uint32_t(Rng.Next() % Count);
			uint32_t J = uint32_t(Rng.Next() % Count);
			if (N % 3 == 0) { I = (N % 2) ? 0 : Count - 1; }
			if (N % 5 == 0) { J = (N % 2) ? Count - 1 : 0; }
			const MaskTileId Id = PanGround::CubeSphere::MakeCellId(Face, kTileLevel, I, J);
			TileGeom G;
			if (!BuildTileGeom(Id, G)) { CHECK(false); continue; }
			++Checked;
			// La cellule tient dans le carré de la tuile, avec la marge.
			int64_t Area2 = 0;
			for (int K = 0; K < 4; ++K)
			{
				const IPoint& A = G.Quad[K];
				const IPoint& B = G.Quad[(K + 1) & 3];
				CHECK(A.X > 0 && A.Y > 0 && A.X < kTileUnits && A.Y < kTileUnits);
				Area2 += A.X * B.Y - B.X * A.Y;
			}
			CHECK(Area2 > 0);  // sens direct
			// Le centre de la tuile appartient à sa cellule propriétaire, et à sa cellule de propreté.
			IPoint C;
			CHECK(ProjectToTile(G, G.CenterM, C));
			CHECK(QuadRowRange(G.Quad, C.Y).Contains(C.X));
			CHECK(CleanlinessAuthority::TileIdAt(G.CenterM) == Id);
			CHECK(Pan::Contracts::CellIdAt(G.CenterM) == G.Cell);
			CHECK(CleanlinessAuthority::CellOfTile(Id) == G.Cell);
			// Repère orthonormé.
			const double D1 = G.Frame.East.X * G.Frame.North.X + G.Frame.East.Y * G.Frame.North.Y + G.Frame.East.Z * G.Frame.North.Z;
			CHECK(Abs(D1) < 1e-12);
			// WorldToTexel : le centre est au milieu de la tuile.
			double TX = 0.0, TY = 0.0;
			CHECK(CleanlinessAuthority::WorldToTexel(G.Frame, G.CenterM, TX, TY));
			CHECK(Abs(TX - double(kTexelsPerSide) / 2.0) < 1e-6 && Abs(TY - double(kTexelsPerSide) / 2.0) < 1e-6);
		}
		CHECK(Checked == 3000);
		// Identifiants invalides.
		TileGeom G;
		CHECK(!BuildTileGeom(PanGround::CubeSphere::MakeCellId(0, 11, 5, 5), G));
		CHECK(!BuildTileGeom(PanGround::CubeSphere::MakeCellId(6, kTileLevel, 5, 5), G));
	}

	void TestIntegerHelpers()
	{
		using namespace Pan::Cleanliness::Detail;
		CHECK(FloorDiv(-7, 2) == -4 && CeilDiv(-7, 2) == -3 && FloorDiv(7, 2) == 3 && CeilDiv(7, 2) == 4);
		CHECK(FloorDiv(7, -2) == -4 && CeilDiv(7, -2) == -3 && FloorDiv(-8, 2) == -4);
		CHECK(ISqrt(0) == 0 && ISqrt(1) == 1 && ISqrt(15) == 3 && ISqrt(16) == 4 && ISqrt(uint64_t(4294967295u) * 4294967295u) == 4294967295u);
		// Empreinte entière = test direct point par point.
		PanGround::PanRng Rng(11);
		for (int N = 0; N < 200; ++N)
		{
			IPoint P0{ PanTest::RandRange(Rng, -5000, 5000), PanTest::RandRange(Rng, -5000, 5000) };
			IPoint P1{ P0.X + PanTest::RandRange(Rng, -3000, 3000), P0.Y + PanTest::RandRange(Rng, -3000, 3000) };
			const int64_t Ux = PanTest::RandRange(Rng, -kDirScale, kDirScale);
			const int64_t Uy = PanTest::RandRange(Rng, -kDirScale, kDirScale);
			Footprint F;
			if (!MakeFootprint(P0, P1, Ux, Uy, PanTest::RandRange(Rng, 1, 2000), F)) continue;
			for (int K = 0; K < 50; ++K)
			{
				const int64_t Y = PanTest::RandRange(Rng, -8000, 8000);
				const IRange R = FootprintRowRange(F, Y);
				const int64_t X = PanTest::RandRange(Rng, -8000, 8000);
				const int64_t QX = X - P0.X, QY = Y - P0.Y;
				const int64_t Along = QX * Ux + QY * Uy;
				const int64_t Perp = QX * Uy - QY * Ux;
				const bool bIn = Along >= 0 && Along < F.AlongEnd && Perp >= -F.PerpMax && Perp <= F.PerpMax;
				CHECK(R.Contains(X) == bIn);
			}
		}
	}

	struct AreaRun
	{
		double Want = 0.0;
		int64_t Got = 0;
	};

	AreaRun RunArea(CleanlinessAuthority& A, const LocalPlane& L, uint64_t Seed, int Count, LengthMm MinW, LengthMm MaxW, uint32_t& Seq, std::vector<CleanStroke>* Keep)
	{
		AreaRun Run;
		PanGround::PanRng Rng(Seed);
		const int Side = 32;
		for (int N = 0; N < Count; ++N)
		{
			// Une case de 3 m par passage : les passages ne se recouvrent pas.
			const double CX = 3.0 * double(N % Side) - 48.0;
			const double CY = 3.0 * double(N / Side) - 48.0;
			const LengthMm W = static_cast<LengthMm>(PanTest::RandRange(Rng, MinW, MaxW));
			const int64_t Len = PanTest::RandRange(Rng, 20, 2000);
			CleanStroke S;
			Run.Want += PanTest::RandomStroke(Rng, L, CX, CY, Len, W, S);
			S = Prepare(S, 1, ++Seq);
			const CleanResult R = A.ApplyStroke(S, OpenLimits());
			CHECK(R.IsAccepted());
			Run.Got += R.CleanedCm2;
			if (Keep) Keep->push_back(S);
		}
		return Run;
	}

	void TestAreaAccuracy()
	{
		struct Site { const char* Name; double Lat; double Lon; double H; };
		const Site Sites[] = {
			{ "Apollo 11, h = 0", kApolloLat, kApolloLon, 0.0 },
			{ "Apollo 11, h = -1 900 m", kApolloLat, kApolloLon, -1900.0 },
			{ "coin du cube", kCornerLat, kCornerLon, 0.0 },
		};
		for (const Site& S : Sites)
		{
			CleanlinessAuthority A;
			const LocalPlane L = PanTest::MakePlane(S.Lat, S.Lon, S.H);
			uint32_t Seq = 0;
			std::vector<CleanStroke> Strokes;
			const AreaRun Run = RunArea(A, L, 1234, 1000, 20, 1000, Seq, &Strokes);
			const double E = RelErr(double(Run.Got), Run.Want);
			std::printf("aire, %s : %.1f m² mesurés pour %.1f m² théoriques (écart %+.3f %%)\n",
				S.Name, double(Run.Got) / 1e4, Run.Want / 1e4, 100.0 * E);
			CHECK(Abs(E) <= 0.01);
			CHECK(A.TeamCleanedCm2() == Run.Got);

			// Repasser sur du propre rapporte 0.
			int64_t Again = 0;
			bool bAllClean = true;
			for (const CleanStroke& Old : Strokes)
			{
				const CleanResult R = A.ApplyStroke(Prepare(Old, 1, ++Seq), OpenLimits());
				CHECK(R.IsAccepted());
				Again += R.CleanedCm2;
				bAllClean = bAllClean && (R.Flags & CleanFlag_AlreadyClean) != 0 && R.DustG == 0;
			}
			CHECK(Again == 0);
			CHECK(bAllClean);
		}

		// Brosse à dents seule (2 cm) : la trace la plus fine.
		{
			CleanlinessAuthority A;
			const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
			uint32_t Seq = 0;
			const AreaRun Run = RunArea(A, L, 99, 1000, 20, 20, Seq, nullptr);
			const double E = RelErr(double(Run.Got), Run.Want);
			std::printf("aire, brosse à dents seule : %.2f m² pour %.2f m² (écart %+.3f %%)\n", double(Run.Got) / 1e4, Run.Want / 1e4, 100.0 * E);
			CHECK(Abs(E) <= 0.01);
		}

		// Passages enchaînés à 60 Hz (brosse à dents, 10 cm/s) : bande continue.
		{
			CleanlinessAuthority A;
			const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
			int64_t Got = 0;
			uint32_t Seq = 0;
			const int64_t StepMm = 2;  // 2 mm toutes les 20 ms : 10 cm/s (GDD §3.4.1)
			for (int64_t X = 0; X < 3000; X += StepMm)
			{
				CleanStroke S;
				// Légère pente (3 mm par mètre) : la trace ne suit pas les lignes de texels.
				S.From = PanTest::At(L, double(X) / 1000.0, (10.0 + 0.003 * double(X)) / 1000.0);
				S.To = PanTest::At(L, double(X + StepMm) / 1000.0, (10.0 + 0.003 * double(X + StepMm)) / 1000.0);
				S.Up = L.Up;
				S.WidthMm = 20;
				S = Prepare(S, 1, ++Seq, ToolId::Toothbrush);
				S.DurationMs = 20;
				StrokeLimits Lim = OpenLimits();
				Lim.MaxWidthMm = 20;
				Lim.MaxHeadSpeedMmPerS = 100;
				const CleanResult R = A.ApplyStroke(S, Lim);
				CHECK(R.IsAccepted());
				Got += R.CleanedCm2;
			}
			const double Want = 300.0 * 2.0;  // 3 m × 2 cm
			const double E = RelErr(double(Got), Want);
			std::printf("aire, trait continu de brosse à dents (3 m, %u passages) : %" PRId64 " cm² pour %.0f cm² (écart %+.2f %%)\n", Seq, Got, Want, 100.0 * E);
			CHECK(Abs(E) <= 0.03);
		}
	}

	void TestZones()
	{
		CleanlinessAuthority A;
		EventLog Log;
		A.SetEventSink(&Log);
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, -1900.0);

		ForbiddenZone Circle;
		Circle.Zone = KeyToId("zone_test_cercle");
		Circle.Site = KeyToId("base_tranquillite");
		Circle.Shape = ZoneShape::Circle;
		Circle.Center = PanTest::At(L, 10.0, 10.0);
		Circle.RadiusM = 1.0;

		ForbiddenZone Square;
		Square.Zone = KeyToId("zone_test_carre");
		Square.Shape = ZoneShape::Polygon;
		Square.Center = PanTest::At(L, -20.0, 5.0);
		Square.RadiusM = 1.0;
		Square.NumVertices = 4;
		Square.Vertices[0] = LocalXY{ -0.5, -0.5 };
		Square.Vertices[1] = LocalXY{ 0.5, -0.5 };
		Square.Vertices[2] = LocalXY{ 0.5, 0.5 };
		Square.Vertices[3] = LocalXY{ -0.5, 0.5 };
		A.SetForbiddenZones({ Circle, Square });

		uint32_t Seq = 0;
		// Entièrement dans le cercle : refusé, rien ne change.
		CleanStroke In;
		PanTest::StrokeMm(L, 9800, 10000, 10200, 10000, 250, In);
		const uint64_t Before = A.StateHash();
		CleanResult R = A.ApplyStroke(Prepare(In, 1, ++Seq), OpenLimits());
		CHECK(R.Refusal == CleanRefusal::ForbiddenZone);
		CHECK(A.StateHash() == Before);
		CHECK(Log.Count(GameEventType::StrokeRefused) == 1);

		// Entièrement dans le carré.
		CleanStroke InSq;
		PanTest::StrokeMm(L, -20300, 5000, -19700, 5000, 100, InSq);
		R = A.ApplyStroke(Prepare(InSq, 1, ++Seq), OpenLimits());
		CHECK(R.Refusal == CleanRefusal::ForbiddenZone);

		// Traverse le cercle : rogné. Bande de 25 cm sur 3,9 m, dont ~2 m × 25 cm dans le cercle.
		CleanStroke Across;
		PanTest::StrokeMm(L, 8050, 10000, 11950, 10000, 250, Across);
		R = A.ApplyStroke(Prepare(Across, 1, ++Seq), OpenLimits());
		CHECK(R.IsAccepted());
		CHECK((R.Flags & CleanFlag_ClippedByZone) != 0);
		const double Full = 390.0 * 25.0;
		const double Expected = Full - 25.0 * 2.0 * 99.6;  // corde moyenne d'une bande de 25 cm au centre d'un cercle de 1 m
		std::printf("zone : passage rogné %" PRId64 " cm² (attendu ~%.0f, sans zone %.0f)\n", R.CleanedCm2, Expected, Full);
		CHECK(Abs(RelErr(double(R.CleanedCm2), Expected)) < 0.02);

		// Traverse le carré : rogné de 1 m × 10 cm.
		CleanStroke AcrossSq;
		PanTest::StrokeMm(L, -21950, 5000, -18050, 5000, 100, AcrossSq);
		R = A.ApplyStroke(Prepare(AcrossSq, 1, ++Seq), OpenLimits());
		CHECK(R.IsAccepted() && (R.Flags & CleanFlag_ClippedByZone) != 0);
		CHECK(Abs(RelErr(double(R.CleanedCm2), 390.0 * 10.0 - 100.0 * 10.0)) < 0.02);

		// Le centre du cercle reste sale dans le masque (texel = 0).
		const MaskTileId Tile = CleanlinessAuthority::TileIdAt(Circle.Center);
		MaskTileFrame Frame;
		CHECK(A.GetTileFrame(Tile, Frame));
		double TX = 0.0, TY = 0.0;
		CHECK(CleanlinessAuthority::WorldToTexel(Frame, Circle.Center, TX, TY));
		uint8_t Texel = 77;
		CHECK(A.CopyTexels(Tile, uint32_t(TX), uint32_t(TY), 1, 1, &Texel));
		CHECK(Texel == 0);
		// Et un texel nettoyé hors zone vaut 255.
		const Vec3d Clean = PanTest::At(L, 8.5, 10.0);
		const MaskTileId Tile2 = CleanlinessAuthority::TileIdAt(Clean);
		CHECK(A.GetTileFrame(Tile2, Frame));
		CHECK(CleanlinessAuthority::WorldToTexel(Frame, Clean, TX, TY));
		CHECK(A.CopyTexels(Tile2, uint32_t(TX), uint32_t(TY), 1, 1, &Texel));
		CHECK(Texel == 255);
	}

	void TestRefusals()
	{
		CleanlinessAuthority A;
		EventLog Log;
		A.SetEventSink(&Log);
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		CleanStroke Base;
		PanTest::StrokeMm(L, 0, 0, 500, 0, 250, Base);
		StrokeLimits Lim = OpenLimits();
		Lim.MaxWidthMm = 250;
		Lim.MaxHeadSpeedMmPerS = 200;
		Lim.MaxDustG = 1000;

		const uint64_t H0 = A.StateHash();
		auto Expect = [&](CleanStroke S, const StrokeLimits& Li, CleanRefusal Want) {
			const CleanResult R = A.ApplyStroke(S, Li);
			CHECK(R.Refusal == Want);
			CHECK(R.CleanedCm2 == 0 && R.DustG == 0);
			CHECK(A.StateHash() == H0);
		};
		CleanStroke S = Prepare(Base, 3, 1, ToolId::HandBroom);
		S.DurationMs = 2500;  // 0,5 m en 2,5 s = 0,2 m/s
		CleanStroke T = S; T.Id.Seq = 0; Expect(T, Lim, CleanRefusal::Malformed);
		T = S; T.DurationMs = 0; Expect(T, Lim, CleanRefusal::Malformed);
		T = S; T.From.X = std::numeric_limits<double>::quiet_NaN(); Expect(T, Lim, CleanRefusal::Malformed);
		T = S; T.WidthMm = 0; Expect(T, Lim, CleanRefusal::Malformed);
		T = S; PanTest::StrokeMm(L, 0, 0, 4500, 0, 250, T); T = Prepare(T, 3, 1, ToolId::HandBroom); T.DurationMs = 100000; Expect(T, Lim, CleanRefusal::Malformed);  // 4,5 m
		T = S; T.Up = Vec3d{ -L.Up.X, -L.Up.Y, -L.Up.Z }; Expect(T, Lim, CleanRefusal::Malformed);
		T = S; T.Tool = ToolId::None; Expect(T, Lim, CleanRefusal::UnknownTool);
		T = S; T.Tool = static_cast<ToolId>(9); Expect(T, Lim, CleanRefusal::UnknownTool);
		T = S; T.WidthMm = 251; Expect(T, Lim, CleanRefusal::TooWide);
		T = S; T.DurationMs = 1000; Expect(T, Lim, CleanRefusal::TooFast);  // 0,5 m/s > 0,2 × 1,25
		StrokeLimits Full = Lim; Full.MaxDustG = 0; Expect(S, Full, CleanRefusal::ReserveFull);
		CHECK(Log.Count(GameEventType::StrokeRefused) == 11);

		// Accepté, puis doublon (sans événement).
		CleanResult R = A.ApplyStroke(S, Lim);
		CHECK(R.IsAccepted() && R.CleanedCm2 > 0);
		const uint64_t H1 = A.StateHash();
		R = A.ApplyStroke(S, Lim);
		CHECK(R.Refusal == CleanRefusal::Duplicate);
		T = S; T.Id.Seq = 1; T.TimeMs += 100; R = A.ApplyStroke(T, Lim);
		CHECK(R.Refusal == CleanRefusal::Duplicate);
		CHECK(A.StateHash() == H1);
		CHECK(Log.Count(GameEventType::StrokeRefused) == 11);
		// Un autre joueur a sa propre séquence.
		T = S; T.Id.Player = 4; R = A.ApplyStroke(T, Lim);
		CHECK(R.IsAccepted() && (R.Flags & CleanFlag_AlreadyClean) != 0);

		// Client sans tuile : NotLoaded.
		CleanlinessConfig ClientCfg;
		ClientCfg.bAuthority = false;
		CleanlinessAuthority Client(ClientCfg);
		R = Client.ApplyStroke(S, Lim);
		CHECK(R.Refusal == CleanRefusal::NotLoaded);
	}

	void TestDustAndEvents()
	{
		CleanlinessConfig Cfg;
		Cfg.DustDensityGPerM2 = 50;
		CleanlinessAuthority A(Cfg);
		EventLog Log;
		A.SetEventSink(&Log);
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		uint32_t Seq = 0;
		int64_t Dust = 0;
		int64_t Area = 0;
		// Balayette 25 cm, 48 bandes parallèles de 4 m : 48 m² au total.
		for (int Row = 0; Row < 12 * 4; ++Row)
		{
			for (int Seg = 0; Seg < 10; ++Seg)
			{
				CleanStroke S;
				PanTest::StrokeMm(L, Seg * 400, Row * 250, (Seg + 1) * 400, Row * 250, 250, S);
				const CleanResult R = A.ApplyStroke(Prepare(S, 2, ++Seq, ToolId::HandBroom), OpenLimits());
				CHECK(R.IsAccepted());
				Dust += R.DustG;
				Area += R.CleanedCm2;
			}
		}
		std::printf("poussière : %" PRId64 " g pour %.2f m² à 50 g/m²\n", Dust, double(Area) / 1e4);
		CHECK(Dust == Area * 50 / 10000);
		CHECK(A.PlayerCleanedCm2(2) == Area);
		CHECK(Abs(RelErr(double(Area), 4.0 * 12.0 * 1e4)) < 0.01);

		// Événements : premier m² une fois, palier de 10 m² une fois.
		CHECK(Log.Count(GameEventType::FirstSquareMeter) == 1);
		CHECK(Log.Count(GameEventType::CleanedAreaMilestone) == 1);
		for (const GameEvent& E : Log.Events)
		{
			if (E.Type == GameEventType::FirstSquareMeter) CHECK(E.Value >= 10000 && E.Player == kNoPlayer);
			if (E.Type == GameEventType::CleanedAreaMilestone) CHECK(E.Ref == 10 && E.Value >= 100000);
		}

		// Réserve presque pleine : le passage nettoie, la poussière est plafonnée.
		CleanStroke S;
		PanTest::StrokeMm(L, 0, 20000, 2000, 20000, 1000, S);
		StrokeLimits Lim = OpenLimits();
		Lim.MaxDustG = 3;
		const CleanResult R = A.ApplyStroke(Prepare(S, 2, ++Seq), Lim);
		CHECK(R.IsAccepted() && R.DustG == 3 && (R.Flags & CleanFlag_ClippedByReserve) != 0 && R.CleanedCm2 > 15000);

		// Cellule : cumul exact, octet à 0 (constat E0-0), deltas.
		CHECK(R.NumTouchedCells == 1);
		CellView V;
		CHECK(A.GetCellView(R.TouchedCells[0], V));
		CHECK(V.CleanedCm2 == A.TeamCleanedCm2());
		CHECK(V.Cleanliness == 0);
		CHECK(V.TotalCm2 > int64_t(1.0e6 * 1e4) && V.TotalCm2 < int64_t(2.5e6 * 1e4));
		std::printf("cellule de propreté : %.3f km², %.2f m² nettoyés, octet %u\n", double(V.TotalCm2) / 1e10, double(V.CleanedCm2) / 1e4, unsigned(V.Cleanliness));
		std::vector<CellDelta> Deltas;
		A.TakeCellDeltas(Deltas);
		CHECK(Deltas.size() == 1 && Deltas[0].DeltaCm2 == A.TeamCleanedCm2() && Deltas[0].CleanedCm2 == A.TeamCleanedCm2());
		A.TakeCellDeltas(Deltas);
		CHECK(Deltas.empty());
		CHECK(!A.GetCellView(CleanlinessAuthority::TileIdAt(S.From), V));  // une tuile n'est pas une cellule de propreté

		// Client : aucun événement d'hôte, cumul reçu par SetCellCleaned.
		CleanlinessConfig ClientCfg;
		ClientCfg.bAuthority = false;
		CleanlinessAuthority Client(ClientCfg);
		EventLog ClientLog;
		Client.SetEventSink(&ClientLog);
		Client.LoadTile(CleanlinessAuthority::TileIdAt(S.From));
		CleanStroke S2 = Prepare(S, 2, 1);
		CHECK(Client.ApplyStroke(S2, OpenLimits()).IsAccepted());
		CHECK(ClientLog.Events.empty());
		Client.SetCellCleaned(R.TouchedCells[0], 123456);
		CHECK(Client.GetCellView(R.TouchedCells[0], V) && V.CleanedCm2 == 123456);

		// Entrée dans une cellule.
		CellEntryTracker Tracker;
		EventLog Cells;
		Tracker.Update(1, S.From, 10, A, &Cells);
		Tracker.Update(1, S.To, 20, A, &Cells);
		CHECK(Cells.Count(GameEventType::CellEntered) == 1);
		Tracker.Update(1, PanTest::At(L, 3000.0, 0.0), 30, A, &Cells);  // 3 km plus loin
		CHECK(Cells.Count(GameEventType::CellEntered) == 2);
	}

	void TestReplayExportSave()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, -1900.0);
		const std::vector<Vec3d> Focus = { PanTest::At(L, 0.0, 0.0), PanTest::At(L, 400.0, 0.0) };
		CleanlinessAuthority Host;
		CleanlinessConfig ClientCfg;
		ClientCfg.bAuthority = false;
		CleanlinessAuthority Client(ClientCfg);
		Host.UpdateResidency(Focus);
		Client.UpdateResidency(Focus);
		const MaskMemoryStats S0 = Host.GetMemoryStats();
		std::printf("résidence : %zu tuiles chargées pour 2 joueurs, %zu avec texels\n", S0.LoadedTiles, S0.RawTiles);
		CHECK(S0.LoadedTiles > 100 && S0.RawTiles == 0);

		ForbiddenZone Z;
		Z.Zone = KeyToId("zone_rejeu");
		Z.Shape = ZoneShape::Circle;
		Z.Center = PanTest::At(L, 5.0, 5.0);
		Z.RadiusM = 2.0;
		Host.SetForbiddenZones({ Z });
		Client.SetForbiddenZones({ Z });

		// Deux joueurs, outils variés ; l'hôte diffuse les passages acceptés.
		PanGround::PanRng Rng(4242);
		std::vector<ReplicatedStroke> Feed;
		uint32_t Seqs[3] = { 0, 0, 0 };
		uint64_t Order = 0;
		for (int N = 0; N < 1500; ++N)
		{
			const PlayerId Player = PlayerId(1 + N % 2);
			const double CX = (Player == 1 ? 0.0 : 400.0) + double(PanTest::RandRange(Rng, -30000, 30000)) / 1000.0;
			const double CY = double(PanTest::RandRange(Rng, -30000, 30000)) / 1000.0;
			const ToolId Tool = static_cast<ToolId>(1 + Rng.Next() % 4);
			const LengthMm W = kGddEra0Tools[int(Tool) - 1].WidthMm;
			CleanStroke S;
			PanTest::RandomStroke(Rng, L, CX, CY, PanTest::RandRange(Rng, 10, 800), W, S);
			S = Prepare(S, Player, ++Seqs[Player], Tool);
			const CleanResult R = Host.ApplyStroke(S, OpenLimits());
			if (R.IsAccepted())
			{
				ReplicatedStroke RS;
				RS.HostOrder = ++Order;
				RS.Stroke = S;
				RS.Limits = OpenLimits();
				Feed.push_back(RS);
			}
		}
		CHECK(Feed.size() > 1400);
		for (const ReplicatedStroke& RS : Feed) CHECK(Client.ApplyStroke(RS.Stroke, RS.Limits).IsAccepted());
		std::printf("rejeu : empreinte hôte %016" PRIx64 ", client %016" PRIx64 "\n", Host.MaskHash(), Client.MaskHash());
		CHECK(Host.MaskHash() == Client.MaskHash());
		CHECK(Host.TeamCleanedCm2() == Client.TeamCleanedCm2());

		// Un joueur qui arrive : instantanés des tuiles proches.
		CleanlinessAuthority Late(ClientCfg);
		std::vector<MaskTileId> Near;
		Host.TilesNear(Focus[0], 50.0, Near);
		CHECK(!Near.empty());
		size_t Bytes = 0;
		for (const MaskTileId Id : Near)
		{
			std::vector<uint8_t> Blob;
			CHECK(Host.ExportTile(Id, Blob));
			Bytes += Blob.size();
			CHECK(Late.ImportTile(Blob));
			CHECK(Late.TileHash(Id) == Host.TileHash(Id));
			uint8_t A[64 * 64], B[64 * 64];
			CHECK(Late.CopyTexels(Id, 352, 352, 64, 64, A) && Host.CopyTexels(Id, 352, 352, 64, 64, B));
			bool bSame = true;
			for (int I = 0; I < 64 * 64; ++I) bSame = bSame && A[I] == B[I];
			CHECK(bSame);
		}
		std::printf("instantanés : %zu tuiles à moins de 50 m, %zu octets compressés (%.1f %% du brut)\n",
			Near.size(), Bytes, 100.0 * double(Bytes) / double(Near.size() * kTileBytes));
		std::vector<uint8_t> Bad;
		Host.ExportTile(Near[0], Bad);
		Bad[Bad.size() / 2] ^= 0x5Au;
		CHECK(!Late.ImportTile(Bad));

		// Sauvegarde : relire puis réécrire donne les mêmes octets ; le masque revient à l'identique.
		std::vector<uint8_t> Save1, Save2;
		Host.SaveState(Save1);
		CleanlinessAuthority Reloaded;
		CHECK(Reloaded.LoadState(Save1));
		Reloaded.SaveState(Save2);
		CHECK(Save1 == Save2);
		Reloaded.UpdateResidency(Focus);
		Host.UpdateResidency(Focus);
		CHECK(Reloaded.MaskHash() == Host.MaskHash());
		CHECK(Reloaded.TeamCleanedCm2() == Host.TeamCleanedCm2());
		std::printf("sauvegarde : %zu octets\n", Save1.size());
		Save1[10] ^= 1u;
		CHECK(!Reloaded.LoadState(Save1));

		// Les joueurs partent : les tuiles se mettent au repos chez l'hôte, disparaissent chez le client.
		const std::vector<Vec3d> Away = { PanTest::At(L, 5000.0, 0.0) };
		Host.UpdateResidency(Away);
		Client.UpdateResidency(Away);
		const MaskMemoryStats SH = Host.GetMemoryStats();
		const MaskMemoryStats SC = Client.GetMemoryStats();
		std::printf("au repos : %zu tuiles, %zu octets ; client : %zu au repos\n", SH.DormantTiles, SH.DormantBytes, SC.DormantTiles);
		CHECK(SH.DormantTiles > 0 && SH.RawTiles == 0 && SC.DormantTiles == 0);
		Host.UpdateResidency(Focus);
		Client.UpdateResidency(Focus);
		CHECK(Host.MaskHash() == Reloaded.MaskHash());

		// Budget de repos minuscule : les tuiles se fondent dans la cellule, le cumul reste.
		CleanlinessConfig Tiny;
		Tiny.DormantBudgetBytes = 1;
		CleanlinessAuthority Small(Tiny);
		std::vector<uint8_t> Save3;
		Host.SaveState(Save3);
		CHECK(Small.LoadState(Save3));
		Small.UpdateResidency(Focus);
		Small.UpdateResidency(Away);
		CHECK(Small.GetMemoryStats().DormantTiles == 0);
		CHECK(Small.TeamCleanedCm2() == Host.TeamCleanedCm2());
	}

	/** Somme des couvertures (0..255) des texels d'une tuile chargée, et nombre de texels non nuls. */
	uint64_t TileCoverageSum(const CleanlinessAuthority& A, MaskTileId Tile, size_t* OutNonZero = nullptr)
	{
		std::vector<uint8_t> Texels(kTileBytes);
		if (!A.CopyTexels(Tile, 0, 0, kTexelsPerSide, kTexelsPerSide, Texels.data())) return ~uint64_t(0);
		uint64_t Sum = 0;
		size_t NonZero = 0;
		for (const uint8_t T : Texels)
		{
			Sum += T;
			NonZero += T != 0 ? 1u : 0u;
		}
		if (OutNonZero) *OutNonZero = NonZero;
		return Sum;
	}

	/** Pas de propre fantôme (constat du lot E0-19, corrigé le 15 décembre 2026) :
	 *  une tuile jamais nettoyée se charge sale, même quand sa cellule de
	 *  propreté a déjà des milliers de m² nettoyés ailleurs. Une tuile fondue
	 *  (budget de repos dépassé) revient avec sa propre part de propre. */
	void TestNoGhostClean()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, -1900.0);

		// Un carré de 900 m tout entier dans une cellule de propreté (~1,2 km de côté).
		int64_t OX = 0, OY = 0;
		bool bFound = false;
		for (int64_t GX = -15; GX <= 15 && !bFound; ++GX)
		{
			for (int64_t GY = -15; GY <= 15 && !bFound; ++GY)
			{
				const CellId C0 = CleanlinessAuthority::CellOfTile(CleanlinessAuthority::TileIdAt(PanTest::At(L, double(GX * 100), double(GY * 100))));
				bool bSame = true;
				for (int64_t DX = -400; DX <= 500 && bSame; DX += 100)
				{
					for (int64_t DY = -400; DY <= 500 && bSame; DY += 100)
					{
						bSame = CleanlinessAuthority::CellOfTile(CleanlinessAuthority::TileIdAt(PanTest::At(L, double(GX * 100 + DX), double(GY * 100 + DY)))) == C0;
					}
				}
				if (bSame) { OX = GX * 100; OY = GY * 100; bFound = true; }
			}
		}
		CHECK(bFound);
		const auto Pt = [&](double X, double Y) { return PanTest::At(L, double(OX) + X, double(OY) + Y); };
		const auto Mm = [&](int64_t X, int64_t Y, int64_t X2, int64_t Y2, LengthMm W, CleanStroke& S)
		{
			PanTest::StrokeMm(L, OX * 1000 + X, OY * 1000 + Y, OX * 1000 + X2, OY * 1000 + Y2, W, S);
		};

		// 1. Vrai nettoyage : ~101 m × 80 m à l'aspirateur large (10 m), assez pour
		//    que l'octet de la cellule passe à 1 (≈ 5 900 m²).
		CleanlinessAuthority A;
		uint32_t Seq = 0;
		for (int Row = 0; Row < 8; ++Row)
		{
			for (int Seg = 0; Seg < 26; ++Seg)
			{
				CleanStroke S;
				Mm(Seg * 3900, 5000 + Row * 10000, (Seg + 1) * 3900, 5000 + Row * 10000, kMaxStrokeWidthMm, S);
				CHECK(A.ApplyStroke(Prepare(S, 1, ++Seq), OpenLimits()).IsAccepted());
			}
		}
		const CellId Cell = CleanlinessAuthority::CellOfTile(CleanlinessAuthority::TileIdAt(Pt(50.0, 40.0)));
		CellView V;
		CHECK(A.GetCellView(Cell, V));
		std::printf("propre fantôme : %.0f m² nettoyés dans la cellule, octet %u\n", double(V.CleanedCm2) / 1e4, unsigned(V.Cleanliness));
		CHECK(V.Cleanliness >= 1);

		// Des tuiles neuves de la même cellule, loin du nettoyage : toutes sales.
		const double Probes[][2] = { { 400.0, 40.0 }, { -300.0, 40.0 }, { 50.0, 400.0 }, { 50.0, -300.0 } };
		for (const auto& Pr : Probes)
		{
			const MaskTileId Tile = CleanlinessAuthority::TileIdAt(Pt(Pr[0], Pr[1]));
			CHECK(CleanlinessAuthority::CellOfTile(Tile) == Cell && !A.IsTileLoaded(Tile));
			CHECK(A.LoadTile(Tile));
			size_t NonZero = 0;
			CHECK(TileCoverageSum(A, Tile, &NonZero) == 0);
			if (NonZero != 0) std::printf("ECHEC : tuile neuve %016" PRIx64 " avec %zu texels propres\n", Tile, NonZero);
			CleanlinessAuthority Fresh;
			CHECK(Fresh.LoadTile(Tile));
			CHECK(A.TileHash(Tile) == Fresh.TileHash(Tile));
		}

		// 2. Cumul imposé (Vérité, client) : la moitié de la cellule propre ne
		//    rend pas propre une tuile dont on ne sait rien, ni chez l'hôte ni chez un client.
		for (const bool bAuthority : { true, false })
		{
			CleanlinessConfig Cfg;
			Cfg.bAuthority = bAuthority;
			CleanlinessAuthority B(Cfg);
			B.SetCellCleaned(Cell, V.TotalCm2 / 2);
			CellView VB;
			CHECK(B.GetCellView(Cell, VB) && VB.Cleanliness == 127);
			const MaskTileId Tile = CleanlinessAuthority::TileIdAt(Pt(50.0, 40.0));
			CHECK(B.LoadTile(Tile));
			CHECK(TileCoverageSum(B, Tile) == 0);
			CHECK(B.GetMemoryStats().RawTiles == 0);
		}

		// 3. Tuile fondue : son dessin est perdu, sa part de propre revient, pas
		//    celle de la cellule ; ses voisines jamais nettoyées restent sales.
		CleanlinessConfig Tiny;
		Tiny.DormantBudgetBytes = 1;
		CleanlinessAuthority Small(Tiny);
		const Vec3d Here = Pt(50.0, 40.0);
		const MaskTileId Cleaned = CleanlinessAuthority::TileIdAt(Here);
		const std::vector<Vec3d> Focus = { Here };
		const std::vector<Vec3d> Away = { Pt(5000.0, 0.0) };
		Small.UpdateResidency(Focus);
		Small.SetCellCleaned(Cell, V.CleanedCm2);  // la cellule a déjà son octet à 1
		CleanStroke S;
		Mm(48500, 40000, 51500, 40000, 1000, S);  // 3 m², au centre de la tuile
		const CleanResult R = Small.ApplyStroke(Prepare(S, 1, 1), OpenLimits());
		CHECK(R.IsAccepted() && R.CleanedCm2 > 29000 && R.CleanedCm2 < 31000);
		const uint64_t SumBefore = TileCoverageSum(Small, Cleaned);
		const AreaCm2 TeamBefore = Small.TeamCleanedCm2();
		Small.UpdateResidency(Away);
		const MaskMemoryStats SA = Small.GetMemoryStats();
		std::printf("tuile fondue : %zu tuiles fondues (marges comprises)\n", SA.MeltedTiles);
		CHECK(SA.DormantTiles == 0 && SA.MeltedTiles >= 1 && !Small.IsTileLoaded(Cleaned));

		// La part fondue passe par la sauvegarde, à l'octet près.
		std::vector<uint8_t> Save1, Save2;
		Small.SaveState(Save1);
		CleanlinessAuthority Reloaded(Tiny);
		CHECK(Reloaded.LoadState(Save1));
		Reloaded.SaveState(Save2);
		CHECK(Save1 == Save2);
		CHECK(Reloaded.StateHash() == Small.StateHash());
		CHECK(Reloaded.GetMemoryStats().MeltedTiles == SA.MeltedTiles);

		Small.UpdateResidency(Focus);
		Reloaded.UpdateResidency(Focus);
		CHECK(Small.TeamCleanedCm2() == TeamBefore);
		CHECK(Small.GetMemoryStats().MeltedTiles == 0);  // la tuile rechargée porte l'information
		CHECK(Small.TileHash(Cleaned) == Reloaded.TileHash(Cleaned));
		const uint64_t SumAfter = TileCoverageSum(Small, Cleaned);
		std::printf("tuile fondue : couverture %" PRIu64 " avant, %" PRIu64 " après rematérialisation\n", SumBefore, SumAfter);
		CHECK(SumAfter > SumBefore * 9 / 10 && SumAfter < SumBefore * 11 / 10);
		int Neighbors = 0;
		for (const auto& Pr : { std::make_pair(80.0, 40.0), std::make_pair(20.0, 40.0), std::make_pair(50.0, 70.0), std::make_pair(50.0, 10.0) })
		{
			const MaskTileId Tile = CleanlinessAuthority::TileIdAt(Pt(Pr.first, Pr.second));
			if (Tile == Cleaned) continue;
			CHECK(Small.IsTileLoaded(Tile));
			CHECK(TileCoverageSum(Small, Tile) == 0);
			++Neighbors;
		}
		CHECK(Neighbors >= 3);
	}

	/** Scénario de référence : son empreinte doit être la même partout. */
	uint64_t ReferenceScenario()
	{
		CleanlinessConfig Cfg;
		Cfg.DustDensityGPerM2 = 100;  // fixé ici : l'empreinte ne dépend pas de la valeur par défaut
		CleanlinessAuthority A(Cfg);
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, -1900.0);
		const LocalPlane C = PanTest::MakePlane(kCornerLat, kCornerLon, 120.0);
		ForbiddenZone Z;
		Z.Zone = KeyToId("zone_reference");
		Z.Shape = ZoneShape::Circle;
		Z.Center = PanTest::At(L, 3.0, -2.0);
		Z.RadiusM = 1.5;
		A.SetForbiddenZones({ Z });
		PanGround::PanRng Rng(20261205);
		uint32_t Seq = 0;
		for (int N = 0; N < 3000; ++N)
		{
			const LocalPlane& P = (N % 4 == 3) ? C : L;
			const double CX = double(PanTest::RandRange(Rng, -40000, 40000)) / 1000.0;
			const double CY = double(PanTest::RandRange(Rng, -40000, 40000)) / 1000.0;
			const ToolId Tool = static_cast<ToolId>(1 + Rng.Next() % 4);
			CleanStroke S;
			PanTest::RandomStroke(Rng, P, CX, CY, PanTest::RandRange(Rng, 5, 1500), kGddEra0Tools[int(Tool) - 1].WidthMm, S);
			A.ApplyStroke(Prepare(S, PlayerId(N % 3), ++Seq, Tool), OpenLimits());
		}
		return A.StateHash();
	}
}

int main()
{
	TestIntegerHelpers();
	TestTileGeometry();
	TestAreaAccuracy();
	TestZones();
	TestRefusals();
	TestDustAndEvents();
	TestReplayExportSave();
	TestNoGhostClean();

	const uint64_t Hash = ReferenceScenario();
	std::printf("empreinte propreté %016" PRIx64 "\n", Hash);
	std::printf("EMPREINTE masque=%016" PRIx64 "\n", Hash);
#ifndef PAN_SKIP_REFERENCE_HASH
	// Référence : g++ 13 et clang 18 (avec et sans fast-math) ; MSVC à vérifier sur le PC.
	constexpr uint64_t kReferenceHash = 0x0614e9f316d6e76cull;
	CHECK(Hash == kReferenceHash);
#endif

	if (GFailures != 0)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
