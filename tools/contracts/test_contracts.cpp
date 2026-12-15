// Pansélinos - test des contrats de l'ère 0 (lot E0-0)
// Instancie chaque type, implémente chaque interface par un faux minimal, et
// vérifie les fonctions partagées (entiers, géométrie déterministe).
// Sortie : « OK » et l'empreinte de la géométrie, à comparer entre compilateurs
// (g++, clang, MSVC, avec et sans fast-math : elle doit être la même).
#include "Contracts/PanContracts.h"
#include "GroundPatch/PanCubeSphere.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <map>
#include <set>
#include <string>

using namespace Pan::Contracts;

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

	bool Near(double A, double B, double Tol) { return std::fabs(A - B) <= Tol; }

	uint64_t HashDouble(uint64_t H, double V)
	{
		uint64_t Bits = 0;
		std::memcpy(&Bits, &V, sizeof(Bits));
		return HashU64(H, Bits);
	}

	// --------------------------------------------------------------------
	// Faux minimaux : prouvent que chaque interface s'implémente, et montrent
	// la sémantique attendue (idempotence des transactions, etc.).
	// --------------------------------------------------------------------

	class FakeCleanAuthority final : public ICleanAuthority
	{
	public:
		CleanResult ApplyStroke(const CleanStroke& Stroke, const StrokeLimits& Limits) override
		{
			CleanResult R;
			R.Stroke = Stroke.Id;
			if (Seen.count(Stroke.Id.Key())) { R.Refusal = CleanRefusal::Duplicate; return R; }
			if (Stroke.DurationMs == 0) { R.Refusal = CleanRefusal::Malformed; return R; }
			if (Stroke.WidthMm > Limits.MaxWidthMm) { R.Refusal = CleanRefusal::TooWide; return R; }
			if (Limits.MaxDustG <= 0) { R.Refusal = CleanRefusal::ReserveFull; return R; }
			Seen.insert(Stroke.Id.Key());
			for (const ForbiddenZone& Z : Zones)
			{
				if (ZoneContains(Z, Stroke.From) && ZoneContains(Z, Stroke.To)) { R.Refusal = CleanRefusal::ForbiddenZone; return R; }
			}
			const double LenMm = DistanceM(Stroke.From, Stroke.To) * 1000.0;
			R.CleanedCm2 = static_cast<AreaCm2>(LenMm * double(Stroke.WidthMm) / 100.0);
			R.DustG = R.CleanedCm2 / 100 < Limits.MaxDustG ? R.CleanedCm2 / 100 : Limits.MaxDustG;
			R.NumTouchedCells = 1;
			R.TouchedCells[0] = CellIdAt(Stroke.To);
			Total += R.CleanedCm2;
			return R;
		}
		uint8_t CellCleanliness(CellId) const override { return 0; }
		bool GetCellView(CellId Cell, CellView& Out) const override
		{
			Out = CellView{};
			Out.Cell = Cell;
			Out.CleanedCm2 = Total;
			return true;
		}
		void SetForbiddenZones(const std::vector<ForbiddenZone>& InZones) override { Zones = InZones; }
		uint64_t StateHash() const override { return HashU64(kFnvOffset, uint64_t(Total)); }

	private:
		std::set<uint64_t> Seen;
		std::vector<ForbiddenZone> Zones;
		AreaCm2 Total = 0;
	};

	class FakeMaskTiles final : public IMaskTiles
	{
	public:
		void TilesNear(const Vec3d&, double, std::vector<MaskTileId>& Out) const override { Out.assign(1, 7); }
		bool GetTileFrame(MaskTileId Tile, MaskTileFrame& Out) const override
		{
			Out = MaskTileFrame{};
			Out.Tile = Tile;
			Out.TexelSizeM = 0.04;
			Out.TexelsPerSide = 800;
			return true;
		}
		uint32_t TileRevision(MaskTileId) const override { return 1; }
		bool CopyTexels(MaskTileId, uint32_t, uint32_t, uint32_t W, uint32_t H, uint8_t* Out) const override
		{
			std::memset(Out, 255, size_t(W) * size_t(H));
			return true;
		}
		bool ExportTile(MaskTileId, std::vector<uint8_t>& Out) const override { Out.assign(4, 0); return true; }
		bool ImportTile(const std::vector<uint8_t>& Data) override { return !Data.empty(); }
	};

	class FakeEconomy final : public IEconomyAuthority
	{
	public:
		TxRecord Submit(const TxRequest& Request) override
		{
			auto Found = Done.find(Request.Id.Key());
			if (Found != Done.end()) return Found->second; // idempotence : même réponse, rien ne change
			TxRecord Rec;
			Rec.Request = Request;
			if (Request.Kind == TxKind::Sale)
			{
				if (Request.Quantity <= 0) { Rec.Status = TxStatus::InvalidQuantity; return Rec; }
				Rec.Delta[Currency::Credits] = Request.Quantity / 1000; // faux prix : 1 CA par kg
			}
			else if (Request.Kind == TxKind::Purchase)
			{
				if (Wallet.Balances[Currency::Credits] < 10) { Rec.Status = TxStatus::InsufficientFunds; return Rec; }
				Rec.Delta[Currency::Credits] = -10;
			}
			for (int C = 0; C < kNumCurrencies; ++C) Wallet.Balances.Values[C] += Rec.Delta.Values[C];
			Rec.LedgerIndex = ++Wallet.LedgerSize;
			Done[Request.Id.Key()] = Rec;
			return Rec;
		}
		WalletView GetWallet() const override { return Wallet; }
		void GetMatrix(std::vector<MatrixNodeView>& Out) const override
		{
			MatrixNodeView N;
			N.Node = KeyToId("balayette");
			N.Key = "balayette";
			N.Cost[Currency::Credits] = 10;
			N.Effects.push_back(MatrixEffect{ MatrixEffectKind::UnlockTool, ToolId::HandBroom, ToolStat::Width, kPermilOne, MachineId::None });
			Out.assign(1, N);
		}
		ToolModifiers GetToolModifiers(ToolId) const override { return ToolModifiers{}; }
		bool IsToolUnlocked(ToolId Tool) const override { return Tool == ToolId::Toothbrush; }
		bool IsMachineUnlocked(MachineId) const override { return false; }
		uint64_t StateHash() const override
		{
			uint64_t H = kFnvOffset;
			for (Amount A : Wallet.Balances.Values) H = HashU64(H, uint64_t(A));
			return HashU64(H, Wallet.LedgerSize);
		}

	private:
		WalletView Wallet;
		std::map<uint64_t, TxRecord> Done;
	};

	class FakeHeritage final : public IHeritageQuery
	{
	public:
		void GetSites(std::vector<HeritageSite>& Out) const override
		{
			HeritageSite S;
			S.Site = KeyToId("base_tranquillite");
			S.Key = "base_tranquillite";
			S.Center = FromLatLonHeight(0.67416, 23.47314, 0.0);
			Out.assign(1, S);
		}
		void GetObjects(std::vector<HeritageObject>& Out) const override
		{
			HeritageObject O;
			O.Object = KeyToId("etage_descente_lm5");
			O.Site = KeyToId("base_tranquillite");
			O.Key = "etage_descente_lm5";
			Out.assign(1, O);
		}
		void GetForbiddenZones(std::vector<ForbiddenZone>& Out) const override { Out.clear(); }
		SiteId QuietSiteAt(const Vec3d& Where) const override
		{
			std::vector<HeritageSite> Sites;
			GetSites(Sites);
			for (const HeritageSite& S : Sites)
			{
				if (DistanceM(S.Center, Where) <= S.QuietRadiusM) return S.Site;
			}
			return 0;
		}
	};

	class FakeNarrative final : public INarrativeView
	{
	public:
		bool GetCurrentObjective(ObjectiveView& Out) const override
		{
			Out = ObjectiveView{};
			Out.Objective = KeyToId("obj_premier_m2");
			Out.TitleKey = "obj_premier_m2";
			Out.Target = kCm2PerM2;
			return true;
		}
		bool GetActiveLine(PenelopeLineView& Out) const override { Out = PenelopeLineView{}; return false; }
	};

	class CountingSink final : public IGameEventSink
	{
	public:
		explicit CountingSink(GameEventBus* InBus = nullptr) : Bus(InBus) {}
		void OnGameEvent(const GameEvent& Event) override
		{
			++Count;
			Last = Event.Type;
			if (Bus && Event.Type == GameEventType::DepotUnloaded)
			{
				GameEvent Sale;
				Sale.Type = GameEventType::SaleCompleted;
				Bus->Publish(Sale); // publication imbriquée autorisée
			}
		}
		int Count = 0;
		GameEventType Last = GameEventType::None;

	private:
		GameEventBus* Bus;
	};

	// --------------------------------------------------------------------

	void TestCore()
	{
		CHECK(kVersion == 2);
		static_assert(MulPermil(1000, 1500) == 1500, "MulPermil");
		static_assert(MulPermil(7, 1000) == 7, "MulPermil identité");
		static_assert(MulPermil(int64_t(4000000000000000000), 2000) == int64_t(8000000000000000000), "MulPermil sans débordement");
		static_assert(ComposePermil(1500, 2000) == 3000, "ComposePermil");
		static_assert(ComposePermil(1150, 1150) == 1322, "ComposePermil arrondi vers zéro");
		CHECK(MulPermil(999, 1001) == 999);

		static_assert(KeyToId("a") == 0xE40C292Cu, "FNV-1a 32 de « a »");
		CHECK(KeyToId("balayette") != KeyToId("balai_brosse"));
		CHECK(KeyToId("") != 0);

		CommandId A{ 1, 5 }, B{ 1, 6 }, C{ 2, 1 };
		CHECK(A < B && B < C && A != B && A == (CommandId{ 1, 5 }));
		CHECK(!CommandId{}.IsValid() && A.IsValid());
		CHECK(C.Key() == ((uint64_t(2) << 32) | 1u));

		// v1.1 : canaux des machines de l'hôte, hors des joueurs et de l'hôte.
		static_assert(MachineChannel(0) == kFirstMachineChannel && IsMachineChannel(MachineChannel(5)), "canal machine");
		CHECK(!IsMachineChannel(kNoPlayer) && !IsMachineChannel(1) && !IsMachineChannel(0x00FFFFFFu));
		CHECK(MachineChannel(0x01000003u) == MachineChannel(3));

		// v1.2 : achats répétables du hub (TxKind::Build), clés stables, sans collision.
		static_assert(static_cast<int>(TxKind::Build) == 5, "TxKind::Build");
		CHECK(kNumEra0Builds == 2);
		CHECK(std::string(kEra0BuildKeys[0]) == "depot_avance" && std::string(kEra0BuildKeys[1]) == "vestiaire");
		CHECK(KeyToId(kEra0BuildKeys[0]) != KeyToId(kEra0BuildKeys[1]));

		const char Text[] = "Pansélinos";
		CHECK(HashBytes(Text, sizeof(Text) - 1) == HashBytes(Text, sizeof(Text) - 1));
		CHECK(HashU64(kFnvOffset, 1) != HashU64(kFnvOffset, 2));
	}

	void TestTools()
	{
		std::set<std::string> Keys;
		for (int I = 0; I < kNumEra0Tools; ++I)
		{
			const GddToolReference& Ref = kGddEra0Tools[I];
			CHECK(Ref.Tool == kEra0Tools[I]);
			CHECK(int64_t(Ref.WidthMm) * Ref.HeadSpeedMmPerS == Ref.ThroughputMm2PerS);
			CHECK(ToolKey(Ref.Tool) != nullptr);
			if (ToolKey(Ref.Tool)) Keys.insert(ToolKey(Ref.Tool));
			ToolSpec S{ Ref.Tool, Ref.WidthMm, Ref.HeadSpeedMmPerS, 5000 };
			CHECK(S.ThroughputMm2PerS() == Ref.ThroughputMm2PerS);
		}
		CHECK(Keys.size() == size_t(kNumEra0Tools));
		CHECK(ToolKey(ToolId::None) == nullptr);
		// v1.1 : clés des machines (effet « unlock_machine » de Data/Balance/).
		std::set<std::string> MachineKeys;
		for (MachineId Machine : kAllMachines)
		{
			CHECK(MachineKey(Machine) != nullptr);
			if (MachineKey(Machine)) MachineKeys.insert(MachineKey(Machine));
		}
		CHECK(MachineKeys.size() == sizeof(kAllMachines) / sizeof(kAllMachines[0]) && MachineKey(MachineId::None) == nullptr);
		CHECK(std::string(MachineKey(MachineId::RideOnScrubber)) == "autolaveuse");
		// GDD §3.4.1 : 0,002 / 0,05 / 0,3 / 0,8 m²/s ; 4 aspirateurs = 3,2 m²/s.
		CHECK(kGddEra0Tools[0].ThroughputMm2PerS == 2000 && kGddEra0Tools[3].ThroughputMm2PerS == 800000);

		ToolModifiers M;
		M.Compose(ToolStat::Width, 1500);
		M.Compose(ToolStat::Width, 2000);
		M.Compose(ToolStat::ReserveCapacity, 3000);
		CHECK(M.Get(ToolStat::Width) == 3000 && M.Get(ToolStat::HeadSpeed) == kPermilOne);
		const ToolSpec Base{ ToolId::BackpackVacuum, 1000, 800, 20000 };
		const ToolSpec Eff = ApplyModifiers(Base, M);
		CHECK(Eff.WidthMm == 3000 && Eff.HeadSpeedMmPerS == 800 && Eff.ReserveCapacityG == 60000);
		CHECK(Eff.Tool == ToolId::BackpackVacuum);
	}

	void TestEvents()
	{
		std::set<uint16_t> Types;
		std::set<std::string> Names;
		for (const GameEventInfo& Info : kGameEventInfos)
		{
			Types.insert(static_cast<uint16_t>(Info.Type));
			Names.insert(Info.Name);
			bool bAscii = Info.Name[0] != 0;
			for (const char* P = Info.Name; *P; ++P)
			{
				bAscii = bAscii && ((*P >= 'a' && *P <= 'z') || (*P >= '0' && *P <= '9') || *P == '_');
			}
			CHECK(bAscii);
			CHECK(FindGameEventInfo(Info.Type) == &Info);
			CHECK(FindGameEventInfo(Info.Name) == &Info);
			CHECK(Info.Emitter && Info.Value && Info.Ref);
		}
		CHECK(Types.size() == kNumGameEventTypes && Names.size() == kNumGameEventTypes);
		CHECK(Types.count(0) == 0);
		CHECK(FindGameEventInfo(GameEventType::None) == nullptr);
		CHECK(FindGameEventInfo("inconnu") == nullptr);
		CHECK(kNumGameEventTypes == 39);
		// v1.2 (lot E0-22) : les 11 événements du QG, 90..100, de portée hôte, émis par E0-18.
		for (uint16_t V = 90; V <= 100; ++V)
		{
			const GameEventInfo* Hq = FindGameEventInfo(static_cast<GameEventType>(V));
			CHECK(Hq != nullptr && Hq->Scope == EventScope::Host && std::string(Hq->Emitter) == "E0-18");
		}
		CHECK(std::string(FindGameEventInfo(GameEventType::CapsuleDescending)->Name) == "capsule_descend");
		CHECK(std::string(FindGameEventInfo(GameEventType::ModuleBuilt)->Name) == "module_construit");
		CHECK(FindGameEventInfo(static_cast<GameEventType>(101)) == nullptr);

		GameEventBus Bus;
		CountingSink First(&Bus), Second;
		Bus.Subscribe(&First);
		Bus.Subscribe(&Second);
		Bus.Subscribe(&Second); // pas de doublon
		CHECK(Bus.NumSinks() == 2);
		GameEvent E;
		E.Type = GameEventType::DepotUnloaded;
		E.Player = 3;
		E.Value = 1200;
		Bus.Publish(E);
		CHECK(First.Count == 2 && Second.Count == 2);       // dépôt + vente imbriquée
		CHECK(Second.Last == GameEventType::DepotUnloaded);  // la vente imbriquée arrive avant la fin du dépôt
		Bus.Unsubscribe(&First);
		Bus.Publish(E);
		CHECK(First.Count == 2 && Second.Count == 3);
	}

	void TestGeometry(uint64_t& Hash)
	{
		// Apollo 11 (coordonnées du POC, FPanMoon).
		const Vec3d A11 = FromLatLonHeight(0.67416, 23.47314, 0.0);
		double Lat = 0, Lon = 0, H = 0;
		ToLatLonHeight(A11, Lat, Lon, H);
		CHECK(Near(Lat, 0.67416, 1e-9) && Near(Lon, 23.47314, 1e-9) && Near(H, 0.0, 1e-6));

		Vec3d E, N, U;
		LocalFrameAt(A11, E, N, U);
		const double Dots[] = { E.X * N.X + E.Y * N.Y + E.Z * N.Z, E.X * U.X + E.Y * U.Y + E.Z * U.Z, N.X * U.X + N.Y * U.Y + N.Z * U.Z };
		for (double D : Dots) CHECK(Near(D, 0.0, 1e-12));
		CHECK(N.Z > 0.99); // nord vers le pôle
		CHECK(E.Y > 0.9);  // à lon 23°, l'est est surtout +Y

		const Vec3d TenEast{ A11.X + 10 * E.X, A11.Y + 10 * E.Y, A11.Z + 10 * E.Z };
		const LocalXY P = ToLocalXY(A11, TenEast);
		CHECK(Near(P.EastM, 10.0, 1e-9) && Near(P.NorthM, 0.0, 1e-9));
		CHECK(Near(DistanceM(A11, TenEast), 10.0, 1e-9));

		// Pôle Nord : repère défini quand même.
		LocalFrameAt(Vec3d{ 0, 0, kMoonRadiusM }, E, N, U);
		CHECK(Near(E.Y, 1.0, 1e-12) && Near(N.X, -1.0, 1e-12) && Near(U.Z, 1.0, 1e-12));

		// Zone circulaire de 50 m autour d'Apollo 11.
		ForbiddenZone Circle;
		Circle.Zone = KeyToId("zone_lm5");
		Circle.Site = KeyToId("base_tranquillite");
		Circle.Center = A11;
		Circle.RadiusM = 50.0;
		LocalFrameAt(A11, E, N, U);
		auto At = [&](double EastM, double NorthM, double UpM) {
			return Vec3d{ A11.X + EastM * E.X + NorthM * N.X + UpM * U.X,
				A11.Y + EastM * E.Y + NorthM * N.Y + UpM * U.Y,
				A11.Z + EastM * E.Z + NorthM * N.Z + UpM * U.Z };
		};
		CHECK(ZoneContains(Circle, At(49.0, 0.0, 0.0)));
		CHECK(!ZoneContains(Circle, At(0.0, 51.0, 0.0)));
		CHECK(ZoneContains(Circle, At(30.0, 30.0, 1.8)));  // la hauteur ne change rien
		CHECK(!ZoneContains(Circle, Vec3d{ -A11.X, -A11.Y, -A11.Z }));  // antipodes

		// Polygone en L (20 × 20 m moins le quart nord-est).
		ForbiddenZone L = Circle;
		L.Shape = ZoneShape::Polygon;
		L.RadiusM = 30.0;
		const LocalXY Verts[] = { { -10, -10 }, { 10, -10 }, { 10, 0 }, { 0, 0 }, { 0, 10 }, { -10, 10 } };
		L.NumVertices = 6;
		for (int I = 0; I < 6; ++I) L.Vertices[I] = Verts[I];
		CHECK(ZoneContains(L, At(-5, -5, 0)) && ZoneContains(L, At(5, -5, 0)) && ZoneContains(L, At(-5, 5, 0)));
		CHECK(!ZoneContains(L, At(5, 5, 0)) && !ZoneContains(L, At(15, 0, 0)));

		// Cellules de propreté.
		const CellId Cell = CellIdAt(A11);
		int Face = -1, Level = -1;
		uint32_t I = 0, J = 0;
		PanGround::CubeSphere::DecodeCellId(Cell, Face, Level, I, J);
		CHECK(Level == kCleanlinessCellLevel && Face == 0);
		CHECK(CellIdAt(At(1.0, 1.0, 0.0)) == Cell);

		// Empreinte : grille de 101 × 101 tests sur les deux zones + repères en
		// plusieurs lieux. Doit être identique sur toute machine et tout compilateur.
		Hash = kFnvOffset;
		for (int Y = -50; Y <= 50; ++Y)
		{
			for (int X = -50; X <= 50; ++X)
			{
				const Vec3d Q = At(X * 0.6037, Y * 0.6037, (X * Y) % 7 * 0.25);
				Hash = HashU64(Hash, (ZoneContains(Circle, Q) ? 1u : 0u) | (ZoneContains(L, Q) ? 2u : 0u));
			}
		}
		const double Places[][2] = { { 0.67416, 23.47314 }, { -89.9, 0.0 }, { 45.0, -170.0 }, { 3.0128, -23.4219 }, { 26.13, 3.63 } };
		for (const auto& Pl : Places)
		{
			const Vec3d V = FromLatLonHeight(Pl[0], Pl[1], 123.25);
			LocalFrameAt(V, E, N, U);
			for (double C : { V.X, V.Y, V.Z, E.X, E.Y, E.Z, N.X, N.Y, N.Z, U.X, U.Y, U.Z }) Hash = HashDouble(Hash, C);
			Hash = HashU64(Hash, CellIdAt(V));
			const LocalXY Loc = ToLocalXY(A11, V);
			Hash = HashDouble(HashDouble(Hash, Loc.EastM), Loc.NorthM);
		}
	}

	void TestInterfaces()
	{
		const Vec3d A11 = FromLatLonHeight(0.67416, 23.47314, 0.0);
		Vec3d E, N, U;
		LocalFrameAt(A11, E, N, U);

		FakeCleanAuthority Clean;
		ICleanAuthority& Auth = Clean;
		CleanStroke S;
		S.Id = CommandId{ 1, 1 };
		S.Tool = ToolId::Toothbrush;
		S.From = A11;
		S.To = Vec3d{ A11.X + 0.1 * E.X, A11.Y + 0.1 * E.Y, A11.Z + 0.1 * E.Z };
		S.Up = U;
		S.WidthMm = 20;
		S.TimeMs = 1000;
		S.DurationMs = 1000;
		const StrokeLimits Lim{ 1000, 20, 100 };
		const CleanResult R = Auth.ApplyStroke(S, Lim);
		CHECK(R.IsAccepted() && R.CleanedCm2 == 20 && R.Stroke == S.Id);
		CHECK(Auth.ApplyStroke(S, Lim).Refusal == CleanRefusal::Duplicate);
		ReplicatedStroke Rep{ 1, S, Lim };
		CHECK(Rep.Stroke.Id == S.Id);
		CellView CV;
		CHECK(Auth.GetCellView(R.TouchedCells[0], CV) && CV.CleanedCm2 == 20);

		FakeHeritage Her;
		std::vector<ForbiddenZone> Zones(1);
		Zones[0].Center = A11;
		Zones[0].RadiusM = 50.0;
		Auth.SetForbiddenZones(Zones);
		S.Id.Seq = 2;
		CHECK(Auth.ApplyStroke(S, Lim).Refusal == CleanRefusal::ForbiddenZone);
		CHECK(Her.QuietSiteAt(A11) == KeyToId("base_tranquillite"));
		std::vector<HeritageObject> Objs;
		Her.GetObjects(Objs);
		CHECK(Objs.size() == 1 && !Objs[0].bEstimatedPosition);

		FakeMaskTiles Tiles;
		std::vector<MaskTileId> Ids;
		Tiles.TilesNear(A11, 10.0, Ids);
		MaskTileFrame F;
		uint8_t Buf[4] = {};
		CHECK(Ids.size() == 1 && Tiles.GetTileFrame(Ids[0], F) && F.TexelsPerSide == 800);
		CHECK(Tiles.CopyTexels(Ids[0], 0, 0, 2, 2, Buf) && Buf[3] == 255);

		FakeEconomy Eco;
		IEconomyAuthority& Econ = Eco;
		TxRequest Sale{ CommandId{ 2, 1 }, TxKind::Sale, static_cast<uint32_t>(ProductId::RawDust), 25000, 5000 };
		const TxRecord First = Econ.Submit(Sale);
		const TxRecord Again = Econ.Submit(Sale);
		CHECK(First.IsAccepted() && First.LedgerIndex == 1 && First.Delta[Currency::Credits] == 25);
		CHECK(Again.LedgerIndex == First.LedgerIndex && Econ.GetWallet().Balances[Currency::Credits] == 25);
		const uint64_t HashBefore = Econ.StateHash();
		TxRequest Bad{ CommandId{ 2, 2 }, TxKind::Sale, 1, -5, 6000 };
		CHECK(Econ.Submit(Bad).Status == TxStatus::InvalidQuantity && Econ.StateHash() == HashBefore);
		std::vector<MatrixNodeView> Matrix;
		Econ.GetMatrix(Matrix);
		CHECK(Matrix.size() == 1 && Matrix[0].Node == KeyToId(Matrix[0].Key.c_str()));
		CHECK(Econ.IsToolUnlocked(ToolId::Toothbrush) && !Econ.IsMachineUnlocked(MachineId::RideOnScrubber));

		FakeNarrative Nar;
		ObjectiveView Obj;
		PenelopeLineView Line;
		CHECK(Nar.GetCurrentObjective(Obj) && Obj.Target == kCm2PerM2 && !Nar.GetActiveLine(Line));
		PlayerToolView PT;
		CHECK(PT.Equipped == ToolId::None && PT.ReserveG == 0);
	}
}

int main()
{
	uint64_t GeometryHash = 0;
	TestCore();
	TestTools();
	TestEvents();
	TestGeometry(GeometryHash);
	TestInterfaces();

	// Empreinte de référence : g++ 13 et clang 18 sans fast-math, clang 18 en
	// -ffast-math (les pragmas de PanFloatModel.h protègent la géométrie).
	// g++ n'a pas de pragma équivalent : g++ en -ffast-math n'est pas une
	// configuration prise en charge (Unreal compile avec MSVC sous Windows et
	// clang sous Linux). MSVC /fp:fast : tools/contracts/check_msvc.ps1.
	std::printf("contrats v%u, %d en-têtes, empreinte géométrie %016llx\n", kVersion, PAN_CONTRACT_HEADER_COUNT,
		static_cast<unsigned long long>(GeometryHash));
#if !defined(PAN_SKIP_REFERENCE_HASH)
	if (GeometryHash != 0xcee10ebd9036a0cbull)
	{
		std::printf("ECHEC : empreinte attendue cee10ebd9036a0cb\n");
		++GFailures;
	}
#endif
	if (GFailures == 0) std::printf("OK\n");
	else std::printf("%d ECHEC(S)\n", GFailures);
	return GFailures == 0 ? 0 : 1;
}
