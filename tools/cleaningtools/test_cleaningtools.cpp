// Pansélinos - test autonome du lot E0-3 (outils, réserve, dépôt)
//
// Vérifie les critères du lot (découpage de la slice de l'ère 0) :
// - sur 60 s de geste simulé, chaque outil atteint le débit du GDD à ±5 % ;
// - la tête ne dépasse jamais la vitesse de l'outil, et le premier passage
//   part en moins de 0,2 s ;
// - changer d'outil n'ajoute aucune touche, l'ère 0 tient en 8 touches ;
// - réserve pleine : l'outil cesse de ramasser et l'événement part une fois ;
// - une interaction au dépôt vide toute la réserve et crédite exactement
//   prix × quantité ;
// - même empreinte des passages et des états sous g++ et clang.
#include "CleaningTools/PanInputScheme.h"
#include "CleaningTools/PanPlayerTools.h"
#include "CleaningTools/PanToolBalance.h"
#include "Depot/PanDepot.h"
#include "Depot/PanPylon.h"
#include "GroundPatch/PanDetMath.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::CleaningTools;
using Pan::Depot::Depot;
using Pan::Depot::DepotConfig;
using Pan::Depot::UnloadRequest;
using Pan::Depot::UnloadResult;
using Pan::Depot::UnloadStatus;

namespace
{
	int Failures = 0;
	int Checks = 0;

	void Check(bool bOk, const char* What, const std::string& Detail = std::string())
	{
		++Checks;
		if (!bOk)
		{
			++Failures;
			std::printf("ÉCHEC : %s %s\n", What, Detail.c_str());
		}
	}

	std::string ReadFile(const char* Path)
	{
		std::ifstream In(Path, std::ios::binary);
		if (!In) return std::string();
		std::stringstream Ss;
		Ss << In.rdbuf();
		return Ss.str();
	}

	uint64_t HashDouble(uint64_t H, double V)
	{
		uint64_t Bits = 0;
		std::memcpy(&Bits, &V, sizeof(Bits));
		return HashU64(H, Bits);
	}

	uint64_t HashStroke(uint64_t H, const CleanStroke& S)
	{
		H = HashU64(H, S.Id.Key());
		H = HashU64(H, uint64_t(S.Tool));
		H = HashDouble(H, S.From.X); H = HashDouble(H, S.From.Y); H = HashDouble(H, S.From.Z);
		H = HashDouble(H, S.To.X); H = HashDouble(H, S.To.Y); H = HashDouble(H, S.To.Z);
		H = HashDouble(H, S.Up.X); H = HashDouble(H, S.Up.Y); H = HashDouble(H, S.Up.Z);
		H = HashU64(H, uint64_t(S.WidthMm));
		H = HashU64(H, uint64_t(S.TimeMs));
		return HashU64(H, S.DurationMs);
	}

	// Site d'essai : Base Tranquillité (lat 0,67408° N, lon 23,47297° E).
	const Vec3d kOrigin = FromLatLonHeight(0.67408, 23.47297, 0.0);

	Vec3d Offset(const Vec3d& P, const Vec3d& Dir, double M) { return Vec3d{ P.X + Dir.X * M, P.Y + Dir.Y * M, P.Z + Dir.Z * M }; }

	// ------------------------------------------------------------------------
	// Faux E0-1 : masque à 5 mm dans le plan tangent à kOrigin.
	// ------------------------------------------------------------------------
	class FakeMask final : public ICleanAuthority
	{
	public:
		static constexpr double kCellM = 0.005;
		static constexpr int kMinX = -1600, kMaxX = 1600;   // ±8 m
		static constexpr int kMinY = -400, kMaxY = 8000;    // -2 m .. 40 m

		explicit FakeMask(int64_t InDensityGPerM2) : Density(InDensityGPerM2), Cells(size_t(kMaxX - kMinX) * size_t(kMaxY - kMinY), 0) {}

		CleanResult ApplyStroke(const CleanStroke& Stroke, const StrokeLimits& Limits) override
		{
			CleanResult R;
			R.Stroke = Stroke.Id;
			uint32_t& Last = LastSeq[Stroke.Id.Player];
			if (Stroke.Id.Seq <= Last) { R.Refusal = CleanRefusal::Duplicate; return R; }
			if (Stroke.DurationMs == 0) { R.Refusal = CleanRefusal::Malformed; return R; }
			if (Stroke.WidthMm > Limits.MaxWidthMm) { R.Refusal = CleanRefusal::TooWide; return R; }
			const LocalXY A = ToLocalXY(kOrigin, Stroke.From);
			const LocalXY B = ToLocalXY(kOrigin, Stroke.To);
			const double Dx = B.EastM - A.EastM, Dy = B.NorthM - A.NorthM;
			const double Len = std::sqrt(Dx * Dx + Dy * Dy);
			// Débit (E0-1 depuis le 6 décembre 2026) : un trait plus fin peut aller plus vite.
			const double SpeedMmS = Len * 1000.0 / (double(Stroke.DurationMs) * 1e-3) * double(Stroke.WidthMm) / double(Limits.MaxWidthMm);
			MaxSeenSpeedRatio = std::max(MaxSeenSpeedRatio, SpeedMmS / double(Limits.MaxHeadSpeedMmPerS));
			if (SpeedMmS > double(Limits.MaxHeadSpeedMmPerS) * 1.001) { R.Refusal = CleanRefusal::TooFast; return R; }
			if (Limits.MaxDustG <= 0) { R.Refusal = CleanRefusal::ReserveFull; return R; }
			Last = Stroke.Id.Seq;

			// Bande de largeur W le long du segment : [0, Len] × [-W/2, W/2[.
			const double HalfW = double(Stroke.WidthMm) * 0.5e-3;
			const double Ux = Len > 0 ? Dx / Len : 1.0, Uy = Len > 0 ? Dy / Len : 0.0;
			const double MinX = std::min(A.EastM, B.EastM) - HalfW, MaxX = std::max(A.EastM, B.EastM) + HalfW;
			const double MinY = std::min(A.NorthM, B.NorthM) - HalfW, MaxY = std::max(A.NorthM, B.NorthM) + HalfW;
			int64_t NewCells = 0;
			for (int J = int(std::floor(MinY / kCellM)); J <= int(std::floor(MaxY / kCellM)); ++J)
			{
				for (int I = int(std::floor(MinX / kCellM)); I <= int(std::floor(MaxX / kCellM)); ++I)
				{
					if (I < kMinX || I >= kMaxX || J < kMinY || J >= kMaxY) { ++OutOfGrid; continue; }
					const double Cx = (I + 0.5) * kCellM - A.EastM, Cy = (J + 0.5) * kCellM - A.NorthM;
					const double T = Cx * Ux + Cy * Uy;
					const double N = -Cx * Uy + Cy * Ux;
					if (T < 0.0 || T >= Len || N < -HalfW || N >= HalfW) continue;
					uint8_t& C = Cells[size_t(J - kMinY) * size_t(kMaxX - kMinX) + size_t(I - kMinX)];
					if (C == 0) { C = 255; ++NewCells; }
				}
			}
			// 1 cellule = 25 mm². Poussière : report exact du reste par joueur.
			int64_t& Mm2 = PlayerMm2[Stroke.Id.Player];
			int64_t& Given = PlayerDustG[Stroke.Id.Player];
			Mm2 += NewCells * 25;
			TotalMm2 += NewCells * 25;
			const int64_t Owed = Mm2 * Density / 1000000 - Given;
			R.CleanedCm2 = NewCells * 25 / 100;
			R.DustG = Owed;
			if (R.DustG > Limits.MaxDustG)
			{
				R.DustG = Limits.MaxDustG;
				R.Flags |= CleanFlag_ClippedByReserve;
			}
			Given += R.DustG;
			if (NewCells == 0) R.Flags |= CleanFlag_AlreadyClean;
			return R;
		}
		uint8_t CellCleanliness(CellId) const override { return 0; }
		bool GetCellView(CellId, CellView&) const override { return false; }
		void SetForbiddenZones(const std::vector<ForbiddenZone>&) override {}
		uint64_t StateHash() const override { return HashU64(kFnvOffset, uint64_t(TotalMm2)); }

		int64_t Density;
		std::vector<uint8_t> Cells;
		std::map<PlayerId, uint32_t> LastSeq;
		std::map<PlayerId, int64_t> PlayerMm2;
		std::map<PlayerId, int64_t> PlayerDustG;
		int64_t TotalMm2 = 0;
		int64_t OutOfGrid = 0;
		double MaxSeenSpeedRatio = 0.0;
	};

	// ------------------------------------------------------------------------
	// Faux E0-4 : ventes au prix du kg, arrondi vers le bas, reste perdu (le
	// pire cas permis par le schéma), idempotence par CommandId.
	// ------------------------------------------------------------------------
	class FakeEconomy final : public IEconomyAuthority
	{
	public:
		explicit FakeEconomy(Amount InPrice) : Price(InPrice) {}

		TxRecord Submit(const TxRequest& Request) override
		{
			auto It = Done.find(Request.Id.Key());
			if (It != Done.end()) return It->second;
			TxRecord Rec;
			Rec.Request = Request;
			if (bRefuseAll) { Rec.Status = TxStatus::NotAuthority; return Rec; }
			if (Request.Kind != TxKind::Sale || Request.Quantity <= 0) { Rec.Status = TxStatus::InvalidQuantity; return Rec; }
			Rec.Delta[Currency::Credits] = Request.Quantity * Price / 1000;
			Wallet.Balances[Currency::Credits] += Rec.Delta[Currency::Credits];
			Rec.LedgerIndex = ++Wallet.LedgerSize;
			Done[Request.Id.Key()] = Rec;
			++Submits;
			return Rec;
		}
		WalletView GetWallet() const override { return Wallet; }
		void GetMatrix(std::vector<MatrixNodeView>&) const override {}
		ToolModifiers GetToolModifiers(ToolId Tool) const override
		{
			auto It = Mods.find(Tool);
			return It != Mods.end() ? It->second : ToolModifiers{};
		}
		bool IsToolUnlocked(ToolId Tool) const override { return Unlocked.count(Tool) != 0; }
		bool IsMachineUnlocked(MachineId) const override { return false; }
		uint64_t StateHash() const override { return HashU64(kFnvOffset, uint64_t(Wallet.Balances[Currency::Credits])); }

		Amount Price;
		bool bRefuseAll = false;
		WalletView Wallet;
		std::map<uint64_t, TxRecord> Done;
		std::map<ToolId, ToolModifiers> Mods;
		std::map<ToolId, bool> Unlocked;
		int Submits = 0;
	};

	struct EventLog final : public IGameEventSink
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

	ToolBalance GenerousBalance()
	{
		// Réserves immenses pour mesurer le débit sans jamais remplir la réserve.
		ToolBalance B = FromGddReference();
		for (ToolSpec& S : B.BaseSpecs) S.ReserveCapacityG = 1000000000;
		for (bool& U : B.UnlockedAtStart) U = true;
		return B;
	}

	struct GestureStats
	{
		int64_t CleanedCm2 = 0;      // aire fraîche, vue par le faux masque
		int64_t StrokeAreaMm2 = 0;   // somme longueur × largeur des passages
		int Strokes = 0;
		int Refused = 0;
		int AlreadyClean = 0;
		GameTimeMs FirstStrokeMs = -1;
		uint32_t Reanchors = 0;
		uint64_t Hash = kFnvOffset;
	};

	/** Joue DurationMs de geste avec Tool. Le joueur marche vers le nord à
	 *  WalkMmPerS (0 : immobile), regarde vers le nord, trames de FrameMs. */
	GestureStats RunGesture(ToolId Tool, const ToolBalance& Balance, const ToolModifiers& Mods, int64_t WalkMmPerS, uint32_t DurationMs, uint32_t FrameMs, bool bPrecision = false)
	{
		GestureStats St;
		FakeMask Mask(Balance.DustDensityGPerM2);
		PlayerTools Player(7, Balance);
		ToolHost Host(Balance);
		Player.MutableCatalog().SetModifiers(Tool, Mods);
		Host.MutableCatalog().SetModifiers(Tool, Mods);
		Check(Player.Equip(Tool, 0, nullptr), "équiper l'outil");
		Vec3d East, North, Up;
		LocalFrameAt(kOrigin, East, North, Up);
		std::vector<CleanStroke> Out;
		GameTimeMs Now = 0;
		while (Now < GameTimeMs(DurationMs))
		{
			const uint32_t Dt = FrameMs;
			Now += Dt;
			ToolHeadInput In;
			In.bAction = true;
			In.bPrecision = bPrecision;
			In.Feet = Offset(kOrigin, North, double(WalkMmPerS) * 1e-3 * double(Now - GameTimeMs(Dt)) * 1e-3);
			In.Facing = North;
			Out.clear();
			Player.Tick(In, Dt, Now, nullptr, Out);
			for (const CleanStroke& S : Out)
			{
				if (St.FirstStrokeMs < 0) St.FirstStrokeMs = S.TimeMs;
				const LocalXY A = ToLocalXY(kOrigin, S.From), B = ToLocalXY(kOrigin, S.To);
				const double Len = std::sqrt((B.EastM - A.EastM) * (B.EastM - A.EastM) + (B.NorthM - A.NorthM) * (B.NorthM - A.NorthM));
				St.StrokeAreaMm2 += int64_t(std::llround(Len * 1000.0)) * S.WidthMm;
				St.Hash = HashStroke(St.Hash, S);
				const CleanResult R = Host.ProcessStroke(S, Mask);
				Player.OnStrokeResult(R, Now, nullptr);
				++St.Strokes;
				if (!R.IsAccepted()) ++St.Refused;
				if (R.Flags & CleanFlag_AlreadyClean) ++St.AlreadyClean;
			}
		}
		St.CleanedCm2 = Mask.TotalMm2 / 100;
		St.Reanchors = Player.Head().NumReanchors();
		Check(Mask.OutOfGrid == 0, "le geste reste dans la grille du faux masque");
		Check(Mask.MaxSeenSpeedRatio <= 1.0 + 1e-6, "la tête ne dépasse jamais la vitesse de l'outil", std::to_string(Mask.MaxSeenSpeedRatio));
		return St;
	}

	// ------------------------------------------------------------------------

	void TestBalance()
	{
		const std::string Example = ReadFile(PAN_BALANCE_EXAMPLE);
		Check(!Example.empty(), "lecture de l'exemple des contrats", PAN_BALANCE_EXAMPLE);
		ToolBalance B;
		std::string Err;
		Check(LoadToolBalanceJson(Example, B, Err), "l'exemple des contrats se charge", Err);
		const ToolBalance Ref = FromGddReference();
		for (int I = 0; I < kNumEra0Tools; ++I)
		{
			Check(B.BaseSpecs[I].Tool == kEra0Tools[I], "ordre des outils");
			Check(B.BaseSpecs[I].WidthMm == Ref.BaseSpecs[I].WidthMm && B.BaseSpecs[I].HeadSpeedMmPerS == Ref.BaseSpecs[I].HeadSpeedMmPerS, "largeur et vitesse du GDD", ToolKey(kEra0Tools[I]));
			Check(B.BaseSpecs[I].ReserveCapacityG == Ref.BaseSpecs[I].ReserveCapacityG, "réserve de l'exemple");
			Check(B.UnlockedAtStart[I] == (I == 0), "seule la brosse est fournie");
			Check(B.BaseSpecs[I].ThroughputMm2PerS() == kGddEra0Tools[I].ThroughputMm2PerS, "débit du tableau du GDD");
		}
		Check(B.DustDensityGPerM2 == 50 && B.RawDustPricePerKg == 10, "densité et prix de l'exemple");

		// Le vrai fichier, s'il existe déjà (écrit par E0-5).
		const std::string Data = ReadFile(PAN_BALANCE_DATA);
		if (!Data.empty())
		{
			ToolBalance D;
			Check(LoadToolBalanceJson(Data, D, Err), "Data/Balance/ere0.json se charge", Err);
		}

		// Erreurs attendues.
		ToolBalance Bad;
		Check(!LoadToolBalanceJson("{", Bad, Err), "JSON tronqué refusé");
		Check(!LoadToolBalanceJson("{\"contracts_version\": 1}", Bad, Err), "mauvaise version refusée");
		std::string Frac = Example;
		const size_t P = Frac.find("\"width_mm\": 20,");
		Check(P != std::string::npos, "motif width_mm trouvé dans l'exemple");
		if (P != std::string::npos)
		{
			Frac.replace(P, std::strlen("\"width_mm\": 20,"), "\"width_mm\": 20.5,");
			Check(!LoadToolBalanceJson(Frac, Bad, Err), "largeur non entière refusée", Err);
		}
		std::string Dup = Example;
		const size_t Q = Dup.find("\"key\": \"balayette\", \"width_mm\"");
		if (Q != std::string::npos)
		{
			Dup.replace(Q, std::strlen("\"key\": \"balayette\""), "\"key\": \"brosse_a_dents\"");
			Check(!LoadToolBalanceJson(Dup, Bad, Err), "outil en double refusé", Err);
		}
		Check(!LoadToolBalanceJson("{\"a\": 1, \"a\": 2}", Bad, Err), "clé JSON en double refusée");
	}

	void TestThroughput()
	{
		const ToolBalance B = GenerousBalance();
		for (int I = 0; I < kNumEra0Tools; ++I)
		{
			const ToolId Tool = kEra0Tools[I];
			const ToolSpec Spec = B.BaseSpecs[I];
			const ToolHeadParams P = DefaultHeadParams(Tool);
			// Le joueur avance d'une largeur par rang : il suit son travail.
			const int64_t Walk = int64_t(Spec.WidthMm) * Spec.HeadSpeedMmPerS / P.SpanMm;
			const uint32_t Ms = 60000;
			const GestureStats St = RunGesture(Tool, B, ToolModifiers{}, Walk, Ms, 16);
			const double Nominal = double(Spec.ThroughputMm2PerS()) * 60.0 / 100.0;  // cm² en 60 s
			const double Ratio = double(St.CleanedCm2) / Nominal;
			char Buf[200];
			std::snprintf(Buf, sizeof(Buf), "%-18s débit %.4f m²/s (GDD %.4f), %.2f %% du GDD, %d passages, %d ré-ancrages",
				ToolKey(Tool), double(St.CleanedCm2) / 1e4 / 60.0, double(Spec.ThroughputMm2PerS()) / 1e6, Ratio * 100.0, St.Strokes, St.Reanchors);
			std::printf("  %s\n", Buf);
			Check(Ratio >= 0.95 && Ratio <= 1.05, "débit du GDD à ±5 % sur 60 s", Buf);
			const double StrokeRatio = double(St.StrokeAreaMm2) / (Nominal * 100.0);
			Check(StrokeRatio >= 0.99 && StrokeRatio <= 1.001, "aire balayée par les passages = largeur × vitesse × durée", std::to_string(StrokeRatio));
			Check(St.Refused == 0, "aucun passage refusé");
			Check(St.FirstStrokeMs > 0 && St.FirstStrokeMs <= 200, "premier passage en moins de 0,2 s", std::to_string(St.FirstStrokeMs));
		}

		// Joueur qui ne suit pas tout à fait son travail (marche à 70 % et 130 %
		// du pas idéal) : on perd un peu, sans s'effondrer.
		for (int Pct : { 70, 130 })
		{
			const ToolSpec Spec = B.Base(ToolId::HandBroom);
			const ToolHeadParams P = DefaultHeadParams(ToolId::HandBroom);
			const int64_t Walk = int64_t(Spec.WidthMm) * Spec.HeadSpeedMmPerS / P.SpanMm * Pct / 100;
			const GestureStats St = RunGesture(ToolId::HandBroom, B, ToolModifiers{}, Walk, 60000, 16);
			const double Ratio = double(St.CleanedCm2) / (double(Spec.ThroughputMm2PerS()) * 0.6);
			std::printf("  balayette, pas à %d %% de l'idéal : %.1f %% du GDD, %u ré-ancrages\n", Pct, Ratio * 100.0, St.Reanchors);
			Check(Ratio >= 0.80, "pas imparfait : au moins 80 % du débit", std::to_string(Ratio));
		}

		// Mode précision (action secondaire) : rangs courts, même débit.
		{
			const ToolSpec Spec = B.Base(ToolId::HandBroom);
			const ToolHeadParams P = DefaultHeadParams(ToolId::HandBroom);
			const int64_t Walk = int64_t(Spec.WidthMm) * Spec.HeadSpeedMmPerS / P.PrecisionSpanMm;
			const GestureStats St = RunGesture(ToolId::HandBroom, B, ToolModifiers{}, Walk, 60000, 16, true);
			const double Ratio = double(St.CleanedCm2) / (double(Spec.ThroughputMm2PerS()) * 0.6);
			Check(Ratio >= 0.95 && Ratio <= 1.05, "mode précision : même débit", std::to_string(Ratio));
		}

		// Trames irrégulières (1 à 50 ms) : même débit.
		{
			const ToolSpec Spec = B.Base(ToolId::PushBroom);
			const ToolHeadParams P = DefaultHeadParams(ToolId::PushBroom);
			const int64_t Walk = int64_t(Spec.WidthMm) * Spec.HeadSpeedMmPerS / P.SpanMm;
			const GestureStats St = RunGesture(ToolId::PushBroom, B, ToolModifiers{}, Walk, 60000, 33);
			const double Ratio = double(St.CleanedCm2) / (double(Spec.ThroughputMm2PerS()) * 0.6);
			Check(Ratio >= 0.95 && Ratio <= 1.05, "trames de 33 ms : même débit", std::to_string(Ratio));
		}
	}

	void TestModifiers()
	{
		const ToolBalance B = GenerousBalance();
		const ToolSpec Spec = B.Base(ToolId::BackpackVacuum);
		const ToolHeadParams P = DefaultHeadParams(ToolId::BackpackVacuum);
		ToolModifiers M;
		M.Compose(ToolStat::Width, 2000);      // ×2
		M.Compose(ToolStat::HeadSpeed, 1500);  // ×1,5
		const ToolSpec Eff = ApplyModifiers(Spec, M);
		Check(Eff.ThroughputMm2PerS() == 3 * Spec.ThroughputMm2PerS(), "multiplicateurs composés : ×3");
		const int64_t Walk = int64_t(Eff.WidthMm) * Eff.HeadSpeedMmPerS / P.SpanMm;
		const GestureStats St = RunGesture(ToolId::BackpackVacuum, B, M, Walk, 20000, 16);
		const double Ratio = double(St.CleanedCm2) / (double(Eff.ThroughputMm2PerS()) * 20.0 / 100.0);
		Check(Ratio >= 0.95 && Ratio <= 1.05, "débit amélioré par la Matrice à ±5 %", std::to_string(Ratio));
		Check(St.Refused == 0, "passages améliorés acceptés (largeur, vitesse)");
	}

	void TestStandingStill()
	{
		// Immobile, la brosse finit par repasser sur du propre : il faut avancer.
		const ToolBalance B = GenerousBalance();
		const GestureStats St = RunGesture(ToolId::Toothbrush, B, ToolModifiers{}, 0, 90000, 16);
		const double Ratio = double(St.CleanedCm2) / (double(B.Base(ToolId::Toothbrush).ThroughputMm2PerS()) * 0.9);
		Check(St.Reanchors >= 2, "immobile : le motif repart du point visé", std::to_string(St.Reanchors));
		Check(St.AlreadyClean > 0 && Ratio < 0.95, "immobile : on repasse sur du propre", std::to_string(Ratio));
	}

	void TestReserveFull()
	{
		ToolBalance B = FromGddReference();
		B.BaseSpecs[ToolIndex(ToolId::HandBroom)].ReserveCapacityG = 40;  // 0,8 m² à 50 g/m² : ~16 s de balayette
		B.UnlockedAtStart[ToolIndex(ToolId::HandBroom)] = true;
		FakeMask Mask(B.DustDensityGPerM2);
		FakeEconomy Eco(B.RawDustPricePerKg);
		PlayerTools Player(3, B);
		ToolHost Host(B);
		EventLog Log;
		Check(Player.Equipped() == ToolId::HandBroom, "au départ, le meilleur outil fourni est équipé");
		Vec3d East, North, Up;
		LocalFrameAt(kOrigin, East, North, Up);
		DepotConfig Dc;
		Dc.Depot = KeyToId("depot_tranquillite");
		Dc.Position = kOrigin;
		Dc.PricePerKg = B.RawDustPricePerKg;
		Depot Dep(Dc);

		std::vector<CleanStroke> Out;
		GameTimeMs Now = 0;
		int StrokesWhileFull = 0;
		uint32_t TxSeq = 1;
		int Fills = 0;
		for (int Frame = 0; Frame < 7000; ++Frame)  // 112 s
		{
			Now += 16;
			ToolHeadInput In;
			In.bAction = true;
			In.Feet = Offset(kOrigin, North, 0.05 * double(Now) * 1e-3);
			In.Facing = North;
			const bool bWasFull = Player.GetReserve().IsFull();
			Out.clear();
			Player.Tick(In, 16, Now, &Log, Out);
			if (bWasFull) StrokesWhileFull += int(Out.size());
			for (const CleanStroke& S : Out) Player.OnStrokeResult(Host.ProcessStroke(S, Mask), Now, &Log);
			// À 40 s puis 80 s, le joueur vide sa réserve au dépôt (il est à côté).
			if (Frame == 2500 || Frame == 5000)
			{
				Check(Player.GetReserve().IsFull() && Host.ReserveOf(3).IsFull(), "réserve pleine avant le dépôt");
				++Fills;
				UnloadRequest Rq{ CommandId{ 3, TxSeq++ }, Dc.Depot, Now };
				const UnloadResult R = Dep.Unload(Rq, kOrigin, Host.ReserveOf(3), Eco, &Log);
				Check(R.IsAccepted() && R.DepositedG == 40, "le dépôt vide toute la réserve", std::to_string(R.DepositedG));
				Player.SetReserveFromHost(Host.ReserveOf(3).AmountG());
			}
		}
		Check(StrokesWhileFull == 0, "réserve pleine : l'outil cesse de ramasser", std::to_string(StrokesWhileFull));
		Check(Log.Count(GameEventType::ReserveFull) == 3, "« reserve_pleine » une fois par remplissage (3 remplissages)", std::to_string(Log.Count(GameEventType::ReserveFull)));
		Check(Log.Count(GameEventType::DepotUnloaded) == 2, "« depot_vide » à chaque dépôt");
		Check(Log.Count(GameEventType::ToolActionStarted) == 1 && Log.Count(GameEventType::ToolActionStopped) == 0, "outil_debut une fois tant que l'action est tenue");
		Check(Player.GetReserve().AmountG() == Host.ReserveOf(3).AmountG(), "le miroir local suit la réserve de l'hôte");
		(void)Fills;
	}

	void TestDepot()
	{
		const Amount Price = 7;  // 7 Crédits/kg : lot de 1 000 g
		Check(Pan::Depot::LotSizeG(10) == 100 && Pan::Depot::LotSizeG(7) == 1000 && Pan::Depot::LotSizeG(250) == 4 && Pan::Depot::LotSizeG(0) == 1,
			"taille des lots");
		FakeEconomy Eco(Price);
		EventLog Log;
		DepotConfig Dc;
		Dc.Depot = KeyToId("depot_tranquillite");
		Dc.Position = kOrigin;
		Dc.PricePerKg = Price;
		Depot Dep(Dc);
		Reserve R;
		R.SetCapacity(100000);

		// Une suite de dépôts de masses quelconques.
		const MassG Loads[] = { 333, 999, 1, 2500, 0, 12345, 667, 4 };
		uint32_t Seq = 1;
		MassG Deposited = 0;
		for (MassG G : Loads)
		{
			R.Add(G);
			Deposited += G;
			const UnloadResult U = Dep.Unload(UnloadRequest{ CommandId{ 9, Seq++ }, Dc.Depot, 1000 }, kOrigin, R, Eco, &Log);
			Check(U.IsAccepted(), "dépôt accepté");
			Check(R.AmountG() == 0 && U.DepositedG == G, "toute la réserve est vidée");
			Check(U.SoldG % Dep.LotG() == 0, "vente par lots entiers");
			if (U.bHasSale)
			{
				Check(U.Sale.IsAccepted() && U.Sale.Delta[Currency::Credits] == U.SoldG * Price / 1000 && U.SoldG * Price % 1000 == 0,
					"crédit exact : prix × quantité", std::to_string(U.SoldG));
				Check(U.ExpectedCredits == U.Sale.Delta[Currency::Credits], "crédit attendu = crédit reçu");
			}
		}
		Check(Dep.TotalDepositedG() == Deposited, "masse déposée conservée");
		Check(Dep.TotalSoldG() + Dep.StockG() == Deposited, "vendu + stock = déposé (rien n'est perdu)");
		Check(Dep.StockG() < Dep.LotG(), "le stock garde moins d'un lot");
		Check(Eco.GetWallet().Balances[Currency::Credits] == Dep.TotalSoldG() * Price / 1000, "portefeuille = prix × quantité vendue");
		Check(Log.Count(GameEventType::DepotUnloaded) == 7, "« depot_vide » seulement quand quelque chose est déposé");

		// Doublon : même CommandId, rien ne change.
		R.Add(5000);
		const UnloadResult First = Dep.Unload(UnloadRequest{ CommandId{ 9, Seq }, Dc.Depot, 2000 }, kOrigin, R, Eco, &Log);
		R.Add(1234);
		const int SubmitsBefore = Eco.Submits;
		const MassG StockBefore = Dep.StockG();
		const UnloadResult Again = Dep.Unload(UnloadRequest{ CommandId{ 9, Seq }, Dc.Depot, 2000 }, kOrigin, R, Eco, &Log);
		Check(Again.bReplayed && Again.DepositedG == First.DepositedG && Again.SoldG == First.SoldG, "doublon : résultat d'origine");
		Check(R.AmountG() == 1234 && Eco.Submits == SubmitsBefore && Dep.StockG() == StockBefore, "doublon : rien ne change");
		++Seq;

		// Hors de portée, mauvais dépôt, séquence nulle, trop ancienne.
		Vec3d East, North, Up;
		LocalFrameAt(kOrigin, East, North, Up);
		Check(Dep.Unload(UnloadRequest{ CommandId{ 9, Seq++ }, Dc.Depot, 0 }, Offset(kOrigin, East, 4.5), R, Eco, &Log).Status == UnloadStatus::TooFar, "hors de portée refusé");
		Check(Dep.Unload(UnloadRequest{ CommandId{ 9, Seq++ }, 12345, 0 }, kOrigin, R, Eco, &Log).Status == UnloadStatus::WrongDepot, "mauvais dépôt refusé");
		Check(Dep.Unload(UnloadRequest{ CommandId{ 9, 0 }, Dc.Depot, 0 }, kOrigin, R, Eco, &Log).Status == UnloadStatus::Malformed, "séquence nulle refusée");
		Check(R.AmountG() == 1234, "refus : la réserve est intacte");
		for (int I = 0; I < 70; ++I) Dep.Unload(UnloadRequest{ CommandId{ 9, Seq++ }, Dc.Depot, 0 }, kOrigin, R, Eco, &Log);
		Check(Dep.Unload(UnloadRequest{ CommandId{ 9, 2 }, Dc.Depot, 0 }, kOrigin, R, Eco, &Log).Status == UnloadStatus::Stale, "séquence trop ancienne refusée");

		// La Vérité refuse la vente : la poussière reste au stock.
		Eco.bRefuseAll = true;
		R.Add(3000);
		const MassG Before = Dep.StockG();
		const UnloadResult Ref = Dep.Unload(UnloadRequest{ CommandId{ 9, Seq++ }, Dc.Depot, 0 }, kOrigin, R, Eco, &Log);
		Check(Ref.IsAccepted() && Ref.bHasSale && !Ref.Sale.IsAccepted() && Ref.SoldG == 0 && Dep.StockG() == Before + 3000, "vente refusée : stock conservé");
		Eco.bRefuseAll = false;
		const UnloadResult Later = Dep.Unload(UnloadRequest{ CommandId{ 9, Seq++ }, Dc.Depot, 0 }, kOrigin, R, Eco, &Log);
		Check(Later.SoldG == ((Before + 3000) / 1000) * 1000, "le stock part au dépôt suivant");

		// Dépôt reposé sur le sol : la portée suit, le stock ne bouge pas.
		const MassG StockKept = Dep.StockG();
		const Vec3d Lower = Offset(kOrigin, Up, -10.0);
		Check(!Dep.IsInReach(Offset(Lower, East, 2.0)), "avant recalage : joueur 10 m plus bas hors de portée");
		Dep.SetPosition(Lower);
		Check(Dep.IsInReach(Offset(Lower, East, 2.0)) && Dep.StockG() == StockKept, "après recalage : à portée, stock intact");
	}

	void TestToolsAndInputs()
	{
		// L'ère 0 tient en 8 touches, quel que soit l'outil.
		Check(KeyboardMouseKeyCount(0) == 8, "8 touches en ère 0", std::to_string(KeyboardMouseKeyCount(0)));
		Check(KeyboardMouseKeyCount(1) == 9, "l'action secondaire arrive en ère 1");

		const ToolBalance B = FromGddReference();
		FakeEconomy Eco(B.RawDustPricePerKg);
		EventLog Log;
		PlayerTools Player(1, B);
		Check(Player.Equipped() == ToolId::Toothbrush, "la brosse à dents est fournie et équipée");
		Check(!Player.Equip(ToolId::HandBroom, 0, &Log), "un outil verrouillé ne s'équipe pas");

		// Achat de la balayette (E0-4) : elle s'équipe toute seule, sans touche.
		Eco.Unlocked[ToolId::HandBroom] = true;
		Player.SyncEconomy(&Eco, 100, &Log);
		Check(Player.Equipped() == ToolId::HandBroom, "outil acheté équipé automatiquement");
		Check(Log.Count(GameEventType::ToolEquipped) == 1 && Log.Events.back().Ref == uint64_t(ToolId::HandBroom), "« outil_equipe » émis");
		// Modificateur de réserve : la capacité suit.
		ToolModifiers M;
		M.Compose(ToolStat::ReserveCapacity, 3000);
		Eco.Mods[ToolId::HandBroom] = M;
		Player.SyncEconomy(&Eco, 200, &Log);
		Check(Player.GetReserve().CapacityG() == 3 * B.Base(ToolId::HandBroom).ReserveCapacityG, "réserve agrandie par la Matrice");
		// Retour à la brosse par la visière (Equip) : pas de touche dédiée.
		Check(Player.Equip(ToolId::Toothbrush, 300, &Log) && Player.Equipped() == ToolId::Toothbrush, "reprendre un ancien outil");
		const PlayerToolView V = Player.View();
		Check(V.Equipped == ToolId::Toothbrush && V.ReserveCapacityG == B.Base(ToolId::Toothbrush).ReserveCapacityG, "vue du joueur");

		// L'hôte refuse un outil verrouillé.
		ToolHost Host(B);
		FakeMask Mask(B.DustDensityGPerM2);
		CleanStroke S;
		S.Id = CommandId{ 1, 1 };
		S.Tool = ToolId::PushBroom;
		S.DurationMs = 100;
		Check(Host.ProcessStroke(S, Mask).Refusal == CleanRefusal::UnknownTool, "outil non débloqué refusé par l'hôte");
		// Un passage trop large est refusé par l'autorité grâce aux limites.
		S.Tool = ToolId::Toothbrush;
		S.WidthMm = 21;
		S.From = kOrigin;
		S.To = kOrigin;
		Check(Host.ProcessStroke(S, Mask).Refusal == CleanRefusal::TooWide, "largeur trichée refusée");
	}

	void TestPylon()
	{
		using namespace Pan::Depot;
		const double H = HorizonDistanceM(kEyeHeightM);
		Check(H > 2400.0 && H < 2450.0, "horizon à ~2,4 km pour un œil à 1,7 m", std::to_string(H));
		Check(MinVisibleHeightM(1000.0) == 0.0, "en deçà de l'horizon, tout se voit");
		const double D = MaxVisibleDistanceM(kPylonHeightM);
		Check(D > 15000.0, "pylône visible bien au-delà de la zone de jeu", std::to_string(D));
		const double Back = MinVisibleHeightM(D);
		Check(std::fabs(Back - kPylonHeightM) < 1e-6, "hauteur visible et distance maximale cohérentes", std::to_string(Back));
		const double W = BeamWidthForPixelsM(3000.0, 90.0, 2560.0);
		Check(W > 6.0 && W < 8.0, "faisceau de ~7 m à 3 km pour 3 px en 1440p", std::to_string(W));

		// Tube du faisceau : pas de couvercle (l'ellipse jaune du 6 décembre 2026 venait des
		// couvercles émissifs du cylindre du moteur), V = 1 au pied et 0 au sommet.
		const BeamTube T = MakeBeamTube(12);
		Check(T.Positions.size() == 26 && T.Triangles.size() == 72, "tube à 12 côtés : 26 sommets, 24 triangles");
		bool bNoCap = true, bVOk = true, bInRange = true;
		for (size_t I = 0; I + 2 < T.Triangles.size(); I += 3)
		{
			const Vec3d& A = T.Positions[size_t(T.Triangles[I])];
			const Vec3d& B = T.Positions[size_t(T.Triangles[I + 1])];
			const Vec3d& C = T.Positions[size_t(T.Triangles[I + 2])];
			if (A.Z == B.Z && B.Z == C.Z) bNoCap = false;  // triangle horizontal = couvercle
		}
		for (size_t I = 0; I < T.Positions.size(); ++I)
		{
			const Vec3d& P = T.Positions[I];
			if (!((P.Z == 0.0 && T.V[I] == 1.0) || (P.Z == 1.0 && T.V[I] == 0.0))) bVOk = false;
			if (std::fabs(P.X * P.X + P.Y * P.Y - 0.25) > 1e-12 || T.Normals[I].Z != 0.0) bInRange = false;
		}
		for (int32_t Index : T.Triangles) if (Index < 0 || size_t(Index) >= T.Positions.size()) bInRange = false;
		Check(bNoCap, "faisceau sans couvercle");
		Check(bVOk, "V = 1 au pied, 0 au sommet (fondu de M_PanDepotBeam)");
		Check(bInRange, "tube de rayon 0,5, normales horizontales, indices valides");
	}

	/** Scénario fixe pour l'empreinte : 4 joueurs, tous les outils, regards variés. */
	uint64_t DeterminismHash()
	{
		ToolBalance B = FromGddReference();
		for (bool& U : B.UnlockedAtStart) U = true;
		FakeMask Mask(B.DustDensityGPerM2);
		ToolHost Host(B);
		FakeEconomy Eco(B.RawDustPricePerKg);
		DepotConfig Dc;
		Dc.Depot = KeyToId("depot_tranquillite");
		Dc.Position = kOrigin;
		Dc.InteractRadiusM = 100.0;
		Dc.PricePerKg = B.RawDustPricePerKg;
		Depot Dep(Dc);
		Vec3d East, North, Up;
		LocalFrameAt(kOrigin, East, North, Up);
		std::vector<PlayerTools> Players;
		for (PlayerId P = 1; P <= 4; ++P)
		{
			Players.emplace_back(P, B);
			Players.back().Equip(kEra0Tools[P - 1], 0, nullptr);
		}
		uint64_t Hash = kFnvOffset;
		std::vector<CleanStroke> Out;
		GameTimeMs Now = 0;
		uint32_t TxSeq[5] = { 1, 1, 1, 1, 1 };
		for (int Frame = 0; Frame < 1500; ++Frame)
		{
			const uint32_t Dt = 10u + uint32_t(Frame % 7) * 3u;
			Now += Dt;
			for (PlayerTools& Pl : Players)
			{
				const double K = double(Pl.Player());
				const double T = double(Now) * 1e-3;
				ToolHeadInput In;
				In.bAction = (Frame / 200 + int(K)) % 4 != 0;  // relâchés de temps en temps
				In.bPrecision = (Frame / 300) % 2 == 1;
				In.Feet = Offset(Offset(kOrigin, East, (K - 2.5) * 2.0), North, 0.1 * T * K);
				const double Turn = 0.3 * PanGround::DetMath::Sin(0.2 * T + K);
				In.Facing = Offset(Offset(Vec3d{}, North, 1.0), East, Turn);
				In.bHasGroundUp = (Pl.Player() % 2) == 0;
				In.GroundUp = Offset(Up, East, 0.05);
				Out.clear();
				Pl.Tick(In, Dt, Now, nullptr, Out);
				for (const CleanStroke& S : Out)
				{
					Hash = HashStroke(Hash, S);
					Pl.OnStrokeResult(Host.ProcessStroke(S, Mask), Now, nullptr);
				}
				if (Frame % 400 == 399)
				{
					const UnloadResult U = Dep.Unload(UnloadRequest{ CommandId{ Pl.Player(), TxSeq[Pl.Player()]++ }, Dc.Depot, Now }, kOrigin, Host.ReserveOf(Pl.Player()), Eco, nullptr);
					Hash = HashU64(Hash, uint64_t(U.DepositedG));
					Pl.SetReserveFromHost(Host.ReserveOf(Pl.Player()).AmountG());
				}
			}
		}
		Hash = HashU64(Hash, Host.StateHash());
		Hash = HashU64(Hash, Dep.StateHash());
		Hash = HashU64(Hash, Mask.StateHash());
		return Hash;
	}
}

// Empreinte de référence (g++ 13 et clang 18, Linux x86-64 ; clang aussi en -DPAN_FAST_FP=ON).
constexpr uint64_t kReferenceHash = 0x2c9bcd048cfa9ea2ull;

int main()
{
	std::printf("Lot E0-3 : outils, réserve, dépôt (contrats v%u)\n", kVersion);
	TestBalance();
	std::printf("Débit sur 60 s de geste, joueur qui suit son travail :\n");
	TestThroughput();
	TestModifiers();
	TestStandingStill();
	TestReserveFull();
	TestDepot();
	TestToolsAndInputs();
	TestPylon();

	const uint64_t Hash = DeterminismHash();
	Check(Hash == DeterminismHash(), "même scénario, même empreinte");
	std::printf("empreinte outils %016llx\n", static_cast<unsigned long long>(Hash));
#ifndef PAN_SKIP_REFERENCE_HASH
	Check(Hash == kReferenceHash, "empreinte de référence");
#endif

	std::printf("%d vérifications, %d échecs\n", Checks, Failures);
	if (Failures == 0) std::printf("OK\n");
	return Failures == 0 ? 0 : 1;
}
