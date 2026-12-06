// Pansélinos - Sol proche : tests (cailloux, blocs, empreintes, pas, poussière, ombre du micro-relief).
// Affiche « EMPREINTE <nom>=<hex> » ; références dans empreintes_reference.json.
#include "GroundDetail/PanFootprints.h"
#include "GroundDetail/PanMicroShadow.h"
#include "GroundDetail/PanPebbles.h"
#include "GroundDetail/PanRockMesh.h"

#include "Cleanliness/PanCleanliness.h"
#include "GroundPatch/PanDetMath.h"
#include "scenario.h"

#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cmath>
#include <cstring>
#include <map>
#include <set>
#include <vector>

using namespace Pan::GroundDetail;
using Pan::Cleanliness::CleanlinessAuthority;
using Pan::Contracts::CleanResult;
using Pan::Contracts::CleanStroke;
using Pan::Contracts::MaskTileFrame;
using Pan::Contracts::MaskTileId;
using Pan::Contracts::StrokeLimits;
using Pan::Contracts::ToolId;
using Pan::Contracts::Vec3d;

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

	void Hash(const char* Name, uint64_t H) { std::printf("EMPREINTE %s=%016" PRIx64 "\n", Name, H); }

	double Ms(std::chrono::steady_clock::time_point T0)
	{
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
	}

	StrokeLimits OpenLimits()
	{
		StrokeLimits L;
		L.MaxDustG = int64_t(1) << 40;
		L.MaxWidthMm = Pan::Cleanliness::kMaxStrokeWidthMm;
		L.MaxHeadSpeedMmPerS = 1000000;
		return L;
	}

	// ------------------------------------------------------------------ 1. Cailloux
	uint64_t TestPebbles(const PanGround::PanPatchResult& Patch)
	{
		std::printf("-- cailloux semés\n");
		PebbleParams P;
		std::vector<PebbleInstance> A, B;
		auto T0 = std::chrono::steady_clock::now();
		ScatterPebbles(Patch, 42, 0.0, 0.0, P, A);
		const double TA = Ms(T0);
		ScatterPebbles(Patch, 42, 0.0, 0.0, P, B);
		CHECK(!A.empty());
		CHECK(HashPebbles(A) == HashPebbles(B));
		std::printf("   %zu cailloux autour du joueur en %.1f ms\n", A.size(), TA);

		// Par classe : nombre, distance, drapeau du propre.
		size_t PerBand[4] = { 0, 0, 0, 0 };
		bool bRange = true, bFlags = true, bIds = true;
		std::set<uint64_t> Ids;
		for (const PebbleInstance& I : A)
		{
			if (I.Band < 4) ++PerBand[I.Band];
			const PebbleBand& Bd = P.Bands[I.Band];
			const double R2 = double(I.X) * double(I.X) + double(I.Y) * double(I.Y);
			if (R2 > Bd.VisibleRadiusM * Bd.VisibleRadiusM + 1e-6) bRange = false;
			if (double(I.DiameterM) < Bd.MinDiameterM - 1e-6 || double(I.DiameterM) > Bd.MaxDiameterM + 1e-6) bRange = false;
			const bool bSmall = double(I.DiameterM) < P.HideWhenCleanBelowM;
			if (bSmall != ((I.Flags & Pebble_HideWhenClean) != 0)) bFlags = false;
			if (int(I.Variant) >= P.VariantCount) bFlags = false;
			if (!Ids.insert(I.Id).second) bIds = false;
		}
		CHECK(bRange);
		CHECK(bFlags);
		CHECK(bIds);
		for (int K = 0; K < 4; ++K)
		{
			const double R = P.Bands[size_t(K)].VisibleRadiusM;
			const double Expect = PebbleBandDensityPerM2(P, K) * 3.14159265 * R * R;
			std::printf("   classe %d (%.1f-%.1f cm, %.0f m) : %zu (attendu ~%.0f hors cratères frais)\n", K,
				100.0 * P.Bands[size_t(K)].MinDiameterM, 100.0 * P.Bands[size_t(K)].MaxDiameterM, R, PerBand[K], Expect);
			CHECK(double(PerBand[K]) > 0.6 * Expect);
			CHECK(double(PerBand[K]) < 4.0 * Expect + 10.0);
		}

		// Une cellule ne dépend pas du centre demandé : les cailloux communs à deux
		// demandes voisines sont identiques.
		std::vector<PebbleInstance> C;
		ScatterPebbles(Patch, 42, 5.0, 3.0, P, C);
		std::map<uint64_t, const PebbleInstance*> ById;
		for (const PebbleInstance& I : A) ById[I.Id] = &I;
		size_t Common = 0;
		bool bSame = true;
		for (const PebbleInstance& I : C)
		{
			const auto It = ById.find(I.Id);
			if (It == ById.end()) continue;
			++Common;
			if (std::memcmp(It->second, &I, sizeof(float) * 10) != 0) bSame = false;
		}
		std::printf("   %zu cailloux communs avec une demande 6 m plus loin, identiques : %s\n", Common, bSame ? "oui" : "NON");
		CHECK(Common > 100);
		CHECK(bSame);

		// Autre graine : autres cailloux.
		std::vector<PebbleInstance> D;
		ScatterPebbles(Patch, 43, 0.0, 0.0, P, D);
		CHECK(HashPebbles(D) != HashPebbles(A));

		// Disque d'exclusion de 3 m au centre : vide.
		PebbleParams PX = P;
		PanGround::PanExclusionDisc Disc;
		{
			const double* O = Patch.frame.origin;
			const double Len = std::sqrt(O[0] * O[0] + O[1] * O[1] + O[2] * O[2]);
			for (int K = 0; K < 3; ++K) Disc.dir[K] = O[K] / Len;
		}
		Disc.radiusM = 3.0;
		PX.Exclusions.push_back(Disc);
		std::vector<PebbleInstance> E;
		ScatterPebbles(Patch, 42, 0.0, 0.0, PX, E);
		bool bOut = true;
		for (const PebbleInstance& I : E)
			if (double(I.X) * double(I.X) + double(I.Y) * double(I.Y) < 2.9 * 2.9) bOut = false;
		CHECK(bOut);
		CHECK(E.size() < A.size());

		// Posés sur le sol du patch.
		bool bGround = true;
		for (size_t K = 0; K < A.size(); K += 37)
		{
			double Z;
			if (!PatchHeightAt(Patch, double(A[K].X), double(A[K].Y), Z) || (Z - double(A[K].Z)) * (Z - double(A[K].Z)) > 1e-6) bGround = false;
		}
		CHECK(bGround);
		return HashPebbles(A);
	}

	// ------------------------------------------------------------------ 2. Maillages
	uint64_t TestRockMeshes()
	{
		std::printf("-- maillages de cailloux et de blocs\n");
		uint64_t H = 1469598103934665603ull;
		bool bClosed = true, bUnit = true, bOutward = true, bStable = true, bDiffer = true;
		size_t TriPebble = 0, TriRock = 0;
		std::set<uint64_t> Seen;
		for (int Style = 0; Style < 2; ++Style)
			for (int V = 0; V < 12; ++V)
			{
				const int Sub = Style == 0 ? 2 : 4;
				const RockMesh M = BuildRockMesh(RockStyle(Style), V, Sub);
				const RockMesh M2 = BuildRockMesh(RockStyle(Style), V, Sub);
				if (M.Hash != M2.Hash) bStable = false;
				if (!Seen.insert(M.Hash).second) bDiffer = false;
				if (!IsClosedManifold(M)) bClosed = false;
				(Style == 0 ? TriPebble : TriRock) = M.Indices.size() / 3;
				float MinX = 1e9f, MaxX = -1e9f, MinY = 1e9f, MaxY = -1e9f, MinZ = 1e9f;
				double CX = 0, CY = 0, CZ = 0;
				const size_t NV = M.Positions.size() / 3;
				for (size_t I = 0; I < NV; ++I)
				{
					const float X = M.Positions[3 * I], Y = M.Positions[3 * I + 1], Z = M.Positions[3 * I + 2];
					MinX = X < MinX ? X : MinX; MaxX = X > MaxX ? X : MaxX;
					MinY = Y < MinY ? Y : MinY; MaxY = Y > MaxY ? Y : MaxY;
					MinZ = Z < MinZ ? Z : MinZ;
					CX += double(X); CY += double(Y); CZ += double(Z);
				}
				CX /= double(NV); CY /= double(NV); CZ /= double(NV);
				const float Span = (MaxX - MinX) > (MaxY - MinY) ? (MaxX - MinX) : (MaxY - MinY);
				if (Span < 0.98f || Span > 1.02f || MinZ < -1e-4f || MinZ > 1e-4f) bUnit = false;
				// Normales vers l'extérieur : produit scalaire avec (sommet - centre) positif en moyenne.
				double Out = 0;
				for (size_t I = 0; I < NV; ++I)
					Out += (double(M.Positions[3 * I]) - CX) * double(M.Normals[3 * I]) + (double(M.Positions[3 * I + 1]) - CY) * double(M.Normals[3 * I + 1])
						+ (double(M.Positions[3 * I + 2]) - CZ) * double(M.Normals[3 * I + 2]);
				if (!(Out > 0.0)) bOutward = false;
				// Le sens des triangles suit les normales.
				double Wind = 0;
				for (size_t T = 0; T + 2 < M.Indices.size(); T += 3)
				{
					const float* A = &M.Positions[3 * size_t(M.Indices[T])];
					const float* B = &M.Positions[3 * size_t(M.Indices[T + 1])];
					const float* C = &M.Positions[3 * size_t(M.Indices[T + 2])];
					const double E1[3] = { double(B[0] - A[0]), double(B[1] - A[1]), double(B[2] - A[2]) };
					const double E2[3] = { double(C[0] - A[0]), double(C[1] - A[1]), double(C[2] - A[2]) };
					const double N[3] = { E1[1] * E2[2] - E1[2] * E2[1], E1[2] * E2[0] - E1[0] * E2[2], E1[0] * E2[1] - E1[1] * E2[0] };
					Wind += N[0] * (double(A[0]) - CX) + N[1] * (double(A[1]) - CY) + N[2] * (double(A[2]) - CZ);
				}
				if (!(Wind > 0.0)) bOutward = false;
				H ^= M.Hash;
				H *= 1099511628211ull;
			}
		std::printf("   24 maillages, %zu triangles par caillou, %zu par bloc\n", TriPebble, TriRock);
		CHECK(bClosed);
		CHECK(bUnit);
		CHECK(bOutward);
		CHECK(bStable);
		CHECK(bDiffer);
		bool bVar = true;
		for (uint64_t S = 1; S < 500; ++S)
		{
			const int V = RockVariantForSeed(S * 0x9E3779B97F4A7C15ull, 12);
			if (V < 0 || V >= 12) bVar = false;
			const RockPlacement P = RockPlacementForSeed(S);
			if (P.Burial < 0.f || P.Burial > 0.6f || P.ScaleZ <= 0.f) bVar = false;
		}
		CHECK(bVar);
		return H;
	}

	// ------------------------------------------------------------------ 3. Empreintes
	struct Machine
	{
		CleanlinessAuthority Mask;
		FootprintStore Prints;
	};

	uint64_t TestFootprints()
	{
		std::printf("-- empreintes : hôte, client, nettoyage\n");
		const PanTest::LocalPlane L = PanTest::MakePlane(PanTest::kApolloLat + 0.004, PanTest::kApolloLon + 0.004, -1900.0);

		// L'hôte : pas de deux joueurs, puis passages d'outil, dans un seul ordre.
		std::vector<Vec3d> Feet1, Feet2;
		std::vector<uint8_t> G1, G2;
		PanTest::WalkSamples(L, 0.0, 0.0, 1.2, 1.0 / 30.0, 900, Feet1, G1);
		PanTest::WalkSamples(L, 1.5, -2.0, 2.4, 1.0 / 30.0, 450, Feet2, G2);
		StepTracker S1, S2;
		Machine Host, Client;
		Host.Mask.LoadTile(CleanlinessAuthority::TileIdAt(L.Origin));
		// Le client reçoit les tuiles de l'hôte (comme E0-10 à l'arrivée).
		std::vector<MaskTileId> Tiles;
		Host.Mask.TilesNear(L.Origin, 40.0, Tiles);
		for (MaskTileId T : Tiles) Host.Mask.LoadTile(T);
		Host.Mask.TilesNear(L.Origin, 40.0, Tiles);
		for (MaskTileId T : Tiles)
		{
			std::vector<uint8_t> B;
			if (Host.Mask.ExportTile(T, B)) Client.Mask.ImportTile(B);
		}
		// Masque de départ (avant tout passage), pour rejouer le journal depuis le début.
		struct Snapshot
		{
			std::map<MaskTileId, std::vector<uint8_t>> Blobs;
			bool ExportTile(MaskTileId T, std::vector<uint8_t>& B) const
			{
				const auto It = Blobs.find(T);
				if (It == Blobs.end()) return false;
				B = It->second;
				return true;
			}
		} Host0;
		for (MaskTileId T : Tiles)
		{
			std::vector<uint8_t> B;
			if (Host.Mask.ExportTile(T, B)) Host0.Blobs[T] = B;
		}
		struct Msg { bool bStroke; FootprintEvent Ev; CleanStroke St; };
		std::vector<Msg> Log;   // ce que l'hôte diffuse, dans l'ordre
		int Seq = 0;
		// Passage de A à B, coupé en tronçons de 1 m (E0-1 refuse plus de 4 m).
		auto Sweep = [&](double AX, double AY, double BX, double BY, int WidthMm, ToolId Tool) -> int
		{
			const int Parts = int(std::ceil(std::fabs(BX - AX) + std::fabs(BY - AY)));
			int N = 0;
			for (int K = 0; K < (Parts < 1 ? 1 : Parts); ++K)
			{
				CleanStroke St;
				const double T0 = double(K) / double(Parts < 1 ? 1 : Parts), T1 = double(K + 1) / double(Parts < 1 ? 1 : Parts);
				PanTest::StrokeM(L, AX + (BX - AX) * T0, AY + (BY - AY) * T0, AX + (BX - AX) * T1, AY + (BY - AY) * T1, WidthMm, St);
				St.Id.Player = 1;
				St.Id.Seq = uint32_t(++Seq);
				St.Tool = Tool;
				St.DurationMs = 1500;
				St.TimeMs = 1000 + 16 * Seq;
				const CleanResult R = Host.Mask.ApplyStroke(St, OpenLimits());
				if (!R.IsAccepted()) std::printf("   passage refusé : %d\n", int(R.Refusal));
				CHECK(R.IsAccepted());
				N += Host.Prints.ApplyStroke(Host.Mask, St);
				Log.push_back({ true, FootprintEvent(), St });
			}
			return N;
		};
		uint32_t Order = 0;
		std::vector<StepOut> Steps;
		int Landings = 0;
		for (size_t K = 0; K < Feet1.size(); ++K)
		{
			Steps.clear();
			S1.Update(Feet1[K], L.Up, G1[K] != 0, 1.0 / 30.0, 42, 1, Steps);
			if (K < Feet2.size()) S2.Update(Feet2[K], L.Up, G2[K] != 0, 1.0 / 30.0, 42, 2, Steps);
			for (const StepOut& S : Steps)
			{
				if (S.DepthM == StepParams().LandingDepthM) ++Landings;
				FootprintEvent E;
				if (!Host.Prints.MakeFootprint(&Host.Mask, S.Where, S.Forward, S.DepthM, S.bLeft, ++Order, E)) continue;
				Host.Prints.Apply(E);
				Log.push_back({ false, E, CleanStroke() });
			}
		}
		const size_t Made = Host.Prints.TotalPrints();
		std::printf("   %zu empreintes pour deux joueurs (%u pas, %u pas), empreintes de réception de bond : %d\n", Made, S1.StepCount(), S2.StepCount(), Landings);
		CHECK(Made > 20);
		CHECK(Landings == 4);
		CHECK(S1.StepCount() > 10);

		// Passages : une bande de 1,2 m de large à travers le début de la marche.
		int Erased = 0;
		for (int Row = 0; Row < 4; ++Row)
		{
			const double Y = -0.45 + 0.3 * double(Row);
			Erased += Sweep(-0.5, Y, 3.5, Y, 320, ToolId::BackpackVacuum);
		}
		std::printf("   bande nettoyée de 4 × 3,2 dm sur 4 m : %d empreintes effacées\n", Erased);
		CHECK(Erased >= 3);

		// Un pas sur le propre, puis un passage qui le touche.
		FootprintEvent OnClean;
		const Vec3d Fw = L.East;
		CHECK(Host.Prints.MakeFootprint(&Host.Mask, PanTest::At(L, 1.7, -0.15), Fw, 0.01, true, ++Order, OnClean));
		CHECK((OnClean.Print.Flags & Foot_OnClean) != 0);
		Host.Prints.Apply(OnClean);
		Log.push_back({ false, OnClean, CleanStroke() });
		const size_t Before = Host.Prints.TotalPrints();
		CHECK(Sweep(1.6, -0.2, 1.9, -0.2, 100, ToolId::HandBroom) == 1);
		CHECK(Host.Prints.TotalPrints() == Before - 1);

		// Trace patrimoniale : jamais effacée.
		std::vector<Vec3d> Trail = { PanTest::At(L, -3.0, 1.0), PanTest::At(L, 3.0, 1.0) };
		std::vector<FootprintEvent> Her;
		HeritageTrailEvents(Trail, 42, StepParams(), Her);
		CHECK(Her.size() >= 5);
		for (const FootprintEvent& E : Her)
		{
			Host.Prints.Apply(E);
			Log.push_back({ false, E, CleanStroke() });
		}
		size_t HerBefore = 0;
		for (MaskTileId T : Tiles)
			if (const std::vector<Footprint>* V = Host.Prints.TilePrints(T))
				for (const Footprint& F : *V) HerBefore += (F.Flags & Foot_Heritage) ? 1u : 0u;
		Sweep(-3.2, 1.0, 3.2, 1.0, 400, ToolId::BackpackVacuum);
		size_t HerAfter = 0;
		for (MaskTileId T : Tiles)
			if (const std::vector<Footprint>* V = Host.Prints.TilePrints(T))
				for (const Footprint& F : *V) HerAfter += (F.Flags & Foot_Heritage) ? 1u : 0u;
		CHECK(HerBefore == Her.size());
		CHECK(HerAfter == HerBefore);

		// Le client rejoue le journal (empreintes encodées sur 20 octets).
		for (const Msg& M : Log)
		{
			if (M.bStroke)
			{
				CHECK(Client.Mask.ApplyStroke(M.St, OpenLimits()).IsAccepted());
				Client.Prints.ApplyStroke(Client.Mask, M.St);
			}
			else
			{
				uint8_t B[kFootprintEventBytes];
				EncodeFootprintEvent(M.Ev, B);
				FootprintEvent D;
				CHECK(DecodeFootprintEvent(B, sizeof(B), D));
				Client.Prints.Apply(D);
			}
		}
		std::printf("   client : masque %s, empreintes %s (%zu)\n", Client.Mask.MaskHash() == Host.Mask.MaskHash() ? "identique" : "DIFFERENT",
			Client.Prints.StateHash() == Host.Prints.StateHash() ? "identiques" : "DIFFERENTES", Client.Prints.TotalPrints());
		CHECK(Client.Mask.MaskHash() == Host.Mask.MaskHash());
		CHECK(Client.Prints.StateHash() == Host.Prints.StateHash());

		// Joueur qui arrive en cours de partie : la moitié du journal est déjà jouée. Il reçoit,
		// pour chaque tuile, le masque PUIS les empreintes (même ordre que TileData de E0-10),
		// puis la suite du journal. Il doit finir comme l'hôte, tuile par tuile.
		{
			Machine Mid, Late;
			for (MaskTileId T : Tiles)
			{
				std::vector<uint8_t> B;
				if (Host0.ExportTile(T, B)) Mid.Mask.ImportTile(B);
			}
			const size_t Half = Log.size() / 2;
			auto Play = [&](Machine& M, const Msg& E)
			{
				if (E.bStroke)
				{
					M.Mask.ApplyStroke(E.St, OpenLimits());
					M.Prints.ApplyStroke(M.Mask, E.St);
				}
				else M.Prints.Apply(E.Ev);
			};
			for (size_t K = 0; K < Half; ++K) Play(Mid, Log[K]);
			// Toutes les tuiles touchées par la marche (l'hôte en a chargé d'autres en route).
			std::set<MaskTileId> All(Tiles.begin(), Tiles.end());
			std::vector<MaskTileId> W;
			Host.Prints.TilesWithPrints(W);
			All.insert(W.begin(), W.end());
			Mid.Prints.TilesWithPrints(W);
			All.insert(W.begin(), W.end());
			for (MaskTileId T : All)
			{
				std::vector<uint8_t> B;
				if (Mid.Mask.ExportTile(T, B)) Late.Mask.ImportTile(B);
				CHECK(Mid.Prints.ExportTile(T, B));
				CHECK(Late.Prints.ImportTile(B));
			}
			CHECK(Late.Prints.StateHash() == Mid.Prints.StateHash());
			for (size_t K = Half; K < Log.size(); ++K) Play(Late, Log[K]);
			bool bTiles = true;
			for (MaskTileId T : All) if (Late.Prints.TileHash(T) != Host.Prints.TileHash(T)) bTiles = false;
			std::printf("   joueur arrivé à mi-partie (%zu tuiles) : empreintes %s (%zu)\n", All.size(),
				Late.Prints.StateHash() == Host.Prints.StateHash() ? "identiques" : "DIFFERENTES", Late.Prints.TotalPrints());
			CHECK(bTiles);
			CHECK(Late.Prints.StateHash() == Host.Prints.StateHash());
			CHECK(Late.Mask.MaskHash() == Host.Mask.MaskHash());
			// Tuile déchargée puis instantané vide : rien ne reste.
			Late.Prints.ReleaseTile(Tiles.front());
			CHECK(Late.Prints.TileHash(Tiles.front()) == 0);
			std::vector<uint8_t> Empty;
			FootprintStore None;
			CHECK(None.ExportTile(Tiles.front(), Empty));
			CHECK(Late.Prints.ImportTile(Empty));
			CHECK(Late.Prints.TileHash(Tiles.front()) == 0);
		}

		// Joueur qui arrive : export / import par tuile, sauvegarde.
		FootprintStore Late;
		std::vector<MaskTileId> WithPrints;
		Host.Prints.TilesWithPrints(WithPrints);
		for (MaskTileId T : WithPrints)
		{
			std::vector<uint8_t> B;
			CHECK(Host.Prints.ExportTile(T, B));
			CHECK(Late.ImportTile(B));
		}
		CHECK(Late.StateHash() == Host.Prints.StateHash());
		std::vector<uint8_t> Save;
		Host.Prints.SaveState(Save);
		FootprintStore Loaded;
		CHECK(Loaded.LoadState(Save));
		CHECK(Loaded.StateHash() == Host.Prints.StateHash());
		Save.push_back(0);
		CHECK(!Loaded.LoadState(Save));
		CHECK(Loaded.StateHash() == Host.Prints.StateHash());

		// Position et cap quantifiés : erreur < 1 mm et < 1,5°. Centre ramené au rayon voulu.
		{
			FootprintEvent E;
			const Vec3d W = PanTest::At(L, 0.37, 0.81);
			CHECK(Host.Prints.MakeFootprint(nullptr, W, L.North, 0.012, false, 7, E));
			MaskTileFrame F;
			CHECK(CleanlinessAuthority::ComputeTileFrame(E.Tile, F));
			Vec3d C;
			CHECK(FootprintCenter(F, E.Print, C));
			double WX, WY, CX, CY;
			CHECK(CleanlinessAuthority::WorldToTexel(F, W, WX, WY));
			CHECK(CleanlinessAuthority::WorldToTexel(F, C, CX, CY));
			const double Err = std::sqrt((WX - CX) * (WX - CX) + (WY - CY) * (WY - CY)) * F.TexelSizeM;
			CHECK(Err < 0.001);
			CHECK(FootprintDepthM(E.Print) > 0.0119 && FootprintDepthM(E.Print) < 0.0121);
			Vec3d G;
			const double RW = std::sqrt(W.X * W.X + W.Y * W.Y + W.Z * W.Z);
			CHECK(FootprintCenterAtRadius(F, E.Print, RW, G));
			CHECK(PanTest::Dist(G, W) < 0.002);
		}
		return Host.Prints.StateHash();
	}

	uint64_t TestCompaction()
	{
		std::printf("-- piétinement : plafond par tuile\n");
		const PanTest::LocalPlane L = PanTest::MakePlane(PanTest::kApolloLat, PanTest::kApolloLon, -1900.0);
		FootprintParams P;
		P.MaxPerTile = 200;
		FootprintStore S(P);
		const MaskTileId Tile = CleanlinessAuthority::TileIdAt(L.Origin);
		uint32_t Order = 0;
		PanGround::PanRng R(7);
		size_t Fails = 0;
		for (int K = 0; K < 1000; ++K)
		{
			const double X = R.Uniform01() * 8.0 - 4.0, Y = R.Uniform01() * 8.0 - 4.0;
			FootprintEvent E;
			if (!S.MakeFootprint(nullptr, PanTest::At(L, X, Y), L.East, 0.01, (K & 1) != 0, ++Order, E) || E.Tile != Tile) { ++Fails; continue; }
			S.Apply(E);
		}
		const std::vector<Footprint>* V = S.TilePrints(Tile);
		const uint8_t* Tr = S.TrampleMap(Tile);
		CHECK(V != nullptr && V->size() == 200);
		CHECK(Tr != nullptr);
		unsigned Sum = 0;
		if (Tr) for (uint32_t I = 0; I < kTrampleCellsPerSide * kTrampleCellsPerSide; ++I) Sum += Tr[I];
		std::printf("   1 000 pas sur 8 × 8 m, plafond 200 : %zu gardées, sol piétiné %u, hors tuile %zu\n", V ? V->size() : 0, Sum, Fails);
		CHECK(Sum > 0);
		// Les plus récentes sont gardées.
		bool bRecent = true;
		if (V) for (const Footprint& F : *V) if (F.Order + 200 + Fails < Order + 1) bRecent = false;
		CHECK(bRecent);
		return S.StateHash();
	}

	// ------------------------------------------------------------------ 4. Poussière
	void TestDust()
	{
		std::printf("-- poussière soulevée au pas\n");
		const DustKick K = DustKickForStep(0.015, 1.2, 0.0);
		std::vector<DustParticle> A, B;
		SampleDustKick(K, 99, A);
		SampleDustKick(K, 99, B);
		CHECK(int(A.size()) == K.Count);
		CHECK(A.size() == B.size() && std::memcmp(A.data(), B.data(), A.size() * sizeof(DustParticle)) == 0);
		float MaxLand = 0.f, MaxH = 0.f;
		bool bUp = true;
		for (const DustParticle& P : A)
		{
			if (!(P.Vel[2] > 0.f)) bUp = false;
			MaxLand = P.LandS > MaxLand ? P.LandS : MaxLand;
			const float H = P.Vel[2] * P.Vel[2] / (2.f * 1.62f);
			MaxH = H > MaxH ? H : MaxH;
		}
		std::printf("   %d grains, vol le plus long %.2f s, sommet %.0f cm (balistique, sans nuage)\n", K.Count, double(MaxLand), 100.0 * double(MaxH));
		CHECK(bUp);
		CHECK(double(MaxLand) <= K.LifetimeS + 1e-3);
		CHECK(MaxH < 0.5f);
		const DustKick KV = DustKickForStep(0.015, 1.2, 1.0);
		CHECK(KV.Count > K.Count);
	}

	// ------------------------------------------------------------------ 5. Ombre du micro-relief
	uint64_t TestHorizon()
	{
		std::printf("-- ombre du micro-relief (carte d'horizon)\n");
		const int N = 256;
		HorizonBakeParams P;
		P.PixelM = 0.5 / 1024.0;
		P.MaxDistancePx = 96;
		std::vector<float> H;
		PanTest::SyntheticGrain(N, P.PixelM, 5, H);
		HorizonMap M;
		auto T0 = std::chrono::steady_clock::now();
		CHECK(BakeHorizon(H.data(), N, N, P, M));
		const double T = Ms(T0);
		HorizonMap M2;
		BakeHorizon(H.data(), N, N, P, M2);
		CHECK(M.Hash == M2.Hash);
		std::printf("   %d × %d px, 8 directions en %.0f ms (1 024² : ~%.1f s)\n", N, N, T, T * 16.0 / 1000.0);

		// Comparaison au lancer de rayon, Soleil à 3°, 6°, 12° et 25°, azimuts quelconques.
		PanGround::PanRng R(11);
		const double Elev[4] = { PanTest::Deg(3.0), PanTest::Deg(6.0), PanTest::Deg(12.0), PanTest::Deg(25.0) };
		for (int E = 0; E < 4; ++E)
		{
			int Agree = 0, Shadow = 0, Total = 0;
			for (int K = 0; K < 4000; ++K)
			{
				const int X = int(R.Uniform01() * N), Y = int(R.Uniform01() * N);
				const double Az = R.Uniform01() * 6.283185307179586;
				const bool bRay = RayShadowed(H.data(), N, N, P, X, Y, Az, Elev[E]);
				const bool bMap = HorizonLitFraction(M, X, Y, Az, Elev[E], 0.0) < 0.5;
				Agree += bRay == bMap ? 1 : 0;
				Shadow += bRay ? 1 : 0;
				++Total;
			}
			const double Rate = double(Agree) / double(Total);
			std::printf("   Soleil à %2.0f° : %4.1f %% du sol à l'ombre, accord carte / rayon %.1f %%\n",
				Elev[E] / 0.017453292519943295, 100.0 * double(Shadow) / double(Total), 100.0 * Rate);
			CHECK(Rate > 0.90);
		}
		return M.Hash;
	}
}

int main()
{
	std::printf("Sol proche (version %u)\n", kGroundDetailVersion);
	const PanGround::PanPatchResult Patch = PanTest::BuildTestPatch(42, 256.0);
	CHECK(Patch.valid);
	if (!Patch.valid) return 1;
	const uint64_t HPeb = TestPebbles(Patch);
	const uint64_t HRock = TestRockMeshes();
	const uint64_t HFoot = TestFootprints();
	const uint64_t HComp = TestCompaction();
	TestDust();
	const uint64_t HHor = TestHorizon();
	// Patch de test (lot B) : s'il diffère, c'est l'entrée des cailloux qui a changé, pas le semis.
	Hash("patch_test", Patch.hash);
	Hash("cailloux", HPeb);
	Hash("rochers", HRock);
	Hash("empreintes", HFoot);
	Hash("pietinement", HComp);
	Hash("horizon", HHor);
#ifndef PAN_SKIP_REFERENCE_HASH
	// Références : g++ 13 et clang 18 (C++17, C++20, fast-math pour clang) ; MSVC à vérifier sur le PC.
	CHECK(Patch.hash == 0x3cd1e02d28bd3603ull);
	CHECK(HPeb == 0xb4ed42f4392a2ddeull);
	CHECK(HRock == 0x2e43035e7faabbf7ull);
	CHECK(HFoot == 0x1ba496246b5f2bd0ull);
	CHECK(HComp == 0x7a95d41faf29fa8bull);
	CHECK(HHor == 0x5dceada4b5092326ull);
#endif
	if (GFailures)
	{
		std::printf("%d ECHEC(S)\n", GFailures);
		return 1;
	}
	std::printf("OK\n");
	return 0;
}
