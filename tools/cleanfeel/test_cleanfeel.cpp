// Pansélinos - tests du ressenti du nettoyage (fil « Rendre le nettoyage satisfaisant »).
// Vérifie : sillons et prédiction (posée, confirmée, refusée, expirée), « sale
// sous la tête » pour le son, fenêtre du creusé (bord, profondeur par quarts,
// paroi étendue, relecture partielle), grains balistiques (g lunaire, retombée
// au sol, aspirateur qui finit dans la buse, plafond), son de contact, et la
// chaîne tête d'outil -> masque avec la brosse en quarts (4 passages par rang,
// débit du GDD gardé).
#include "CleanFeel/PanCleanFeel.h"

#include "CleaningTools/PanToolHead.h"
#include "Cleanliness/PanCleanliness.h"
#include "scenario.h"

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::CleanFeel;
using Pan::Cleanliness::CleanlinessAuthority;
using Pan::Cleanliness::CleanlinessConfig;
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

	constexpr double kApolloLat = 0.67408;
	constexpr double kApolloLon = 23.47297;

	double Dot(const Vec3d& A, const Vec3d& B) { return A.X * B.X + A.Y * B.Y + A.Z * B.Z; }
	Vec3d Sub(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X - B.X, A.Y - B.Y, A.Z - B.Z }; }
	Vec3d Add(const Vec3d& A, const Vec3d& B) { return Vec3d{ A.X + B.X, A.Y + B.Y, A.Z + B.Z }; }
	Vec3d Scale(const Vec3d& A, double S) { return Vec3d{ A.X * S, A.Y * S, A.Z * S }; }

	StrokeLimits OpenLimits()
	{
		StrokeLimits L;
		L.MaxDustG = int64_t(1) << 40;
		L.MaxWidthMm = 2000;
		L.MaxHeadSpeedMmPerS = 1000000;
		return L;
	}

	CleanStroke Make(const LocalPlane& L, int64_t AX, int64_t AY, int64_t BX, int64_t BY, LengthMm W, ToolId Tool, uint32_t Seq)
	{
		CleanStroke S;
		PanTest::StrokeMm(L, AX, AY, BX, BY, W, S);
		S.Id.Player = 1;
		S.Id.Seq = Seq;
		S.Tool = Tool;
		S.DurationMs = 1000;
		S.TimeMs = int64_t(Seq) * 16;
		return S;
	}

	/** Texel de trace sous un point du plan. */
	uint16_t TraceAt(const TraceLayer& T, const LocalPlane& L, double XM, double YM)
	{
		const Vec3d P = PanTest::At(L, XM, YM);
		const MaskTileId Tile = CleanlinessAuthority::TileIdAt(P);
		MaskTileFrame F;
		if (!T.GetTileFrame(Tile, F)) return 0;
		double X = 0.0, Y = 0.0;
		if (!CleanlinessAuthority::WorldToTexel(F, P, X, Y)) return 0;
		return T.TexelAt(Tile, uint32_t(X), uint32_t(Y));
	}

	WindowFrame FrameAround(const LocalPlane& L, double CXM, double CYM, double SizeM, uint32_t Texels)
	{
		WindowFrame W;
		W.Origin = PanTest::At(L, CXM - 0.5 * SizeM, CYM - 0.5 * SizeM);
		W.East = L.East;
		W.North = L.North;
		W.SizeM = SizeM;
		W.Texels = Texels;
		return W;
	}

	const uint8_t* WinAt(const std::vector<uint8_t>& Win, const WindowFrame& W, const LocalPlane& L, double XM, double YM)
	{
		const Vec3d D = Sub(PanTest::At(L, XM, YM), W.Origin);
		const int I = int(std::floor(Dot(D, W.East) / W.SizeM * W.Texels));
		const int J = int(std::floor(Dot(D, W.North) / W.SizeM * W.Texels));
		static const uint8_t Zero[4] = { 0, 0, 0, 0 };
		if (I < 0 || J < 0 || I >= int(W.Texels) || J >= int(W.Texels)) return Zero;
		return Win.data() + (size_t(J) * W.Texels + size_t(I)) * 4;
	}

	// --------------------------------------------------------------------

	void TestDirection()
	{
		CHECK(QuantizeDirection(1.0, 0.0) == 0);
		CHECK(QuantizeDirection(0.0, 1.0) == 64);
		CHECK(QuantizeDirection(-1.0, 0.0) == 128);
		CHECK(QuantizeDirection(0.0, -1.0) == 192);
		CHECK(QuantizeDirection(0.0, 0.0) == 0);
	}

	void TestPrediction()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		TraceConfig C;
		C.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
		TraceLayer T(C);

		// Aller vers l'est : outil, prédit, 1 passage en vol, sens 0.
		const CleanStroke A = Make(L, 0, 0, 300, 0, 20, ToolId::Toothbrush, 1);
		const StampResult R = T.StampPredicted(A, 1000);
		CHECK(R.Texels > 0 && R.DirtyTexels == R.Texels);  // sans masque, tout est sale
		uint16_t V = TraceAt(T, L, 0.15, 0.0);
		CHECK(TraceTool(V) == ToolId::Toothbrush);
		CHECK(TraceIsPredicted(V));
		CHECK(TracePending(V) == 1);
		const int Dir = int(TraceDirection(V));
		CHECK(Dir <= 3 || Dir >= 253);  // l'est du plan ≈ l'est de la tuile près d'Apollo 11

		// Retour vers l'ouest sur le même rang : 2 en vol, sens ≈ 128.
		const CleanStroke B = Make(L, 300, 0, 0, 0, 20, ToolId::Toothbrush, 2);
		T.StampPredicted(B, 1010);
		V = TraceAt(T, L, 0.15, 0.0);
		CHECK(TracePending(V) == 2);
		CHECK(std::abs(int(TraceDirection(V)) - 128) <= 3);
		CHECK(T.GetStats().PendingStrokes == 2);

		// L'hôte confirme le premier : plus qu'un en vol, toujours prédit.
		T.StampConfirmed(A);
		V = TraceAt(T, L, 0.15, 0.0);
		CHECK(TracePending(V) == 1 && TraceIsPredicted(V));
		// Puis le second : plus de prédiction, la trace reste (sens du dernier passage confirmé).
		T.StampConfirmed(B);
		V = TraceAt(T, L, 0.15, 0.0);
		CHECK(!TraceIsPredicted(V) && TracePending(V) == 0);
		CHECK(TraceTool(V) == ToolId::Toothbrush);
		CHECK(std::abs(int(TraceDirection(V)) - 128) <= 3);
		CHECK(T.GetStats().PendingStrokes == 0);

		// Refus sur un sol vierge : la prédiction disparaît sans laisser de trace.
		const CleanStroke Cs = Make(L, 0, 500, 300, 500, 20, ToolId::Toothbrush, 3);
		T.StampPredicted(Cs, 1100);
		CHECK(TraceIsPredicted(TraceAt(T, L, 0.15, 0.5)));
		T.Reject(Cs.Id);
		CHECK(TraceAt(T, L, 0.15, 0.5) == 0);
		CHECK(T.GetStats().Rejected == 1);

		// Expiration : sans réponse au-delà du délai.
		const CleanStroke D = Make(L, 0, 1000, 300, 1000, 20, ToolId::Toothbrush, 4);
		T.StampPredicted(D, 2000);
		T.Expire(2000 + int64_t(C.PredictionTimeoutMs) - 1);
		CHECK(TraceIsPredicted(TraceAt(T, L, 0.15, 1.0)));
		T.Expire(2000 + int64_t(C.PredictionTimeoutMs) + 1);
		CHECK(TraceAt(T, L, 0.15, 1.0) == 0);
		CHECK(T.GetStats().Expired == 1);

		// Un passage confirmé d'un autre joueur (pas de prédiction) laisse sa trace.
		CleanStroke E = Make(L, 0, 1500, 300, 1500, 250, ToolId::HandBroom, 1);
		E.Id.Player = 2;
		T.StampConfirmed(E);
		V = TraceAt(T, L, 0.15, 1.5);
		CHECK(TraceTool(V) == ToolId::HandBroom && !TraceIsPredicted(V));

		// Le son sait ce qui était déjà propre : repasser sur un sol nettoyé n'est pas sale.
		CleanlinessAuthority M;
		M.UpdateResidency({ PanTest::At(L, 0.0, 3.0) });
		const CleanStroke F1 = Make(L, 0, 3000, 400, 3000, 250, ToolId::HandBroom, 10);
		CHECK(M.ApplyStroke(F1, OpenLimits()).IsAccepted());
		TraceLayer T2;
		const StampResult Clean = T2.StampPredicted(Make(L, 100, 3000, 300, 3000, 100, ToolId::HandBroom, 11), 0, &M);
		CHECK(Clean.Texels > 0 && Clean.DirtyTexels == 0);
		const StampResult Fresh = T2.StampPredicted(Make(L, 100, 3600, 300, 3600, 100, ToolId::HandBroom, 12), 0, &M);
		CHECK(Fresh.Texels > 0 && Fresh.DirtyTexels == Fresh.Texels);
		std::printf("prédiction : %u texels sous la tête, %u sales sur sol vierge, %u sur sol propre\n", Fresh.Texels, Fresh.DirtyTexels, Clean.DirtyTexels);
	}

	void TestWindow()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		CleanlinessConfig MC;
		MC.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
		CleanlinessAuthority M(MC);
		M.UpdateResidency({ PanTest::At(L, 0.0, 0.0) });
		TraceConfig TC;
		TC.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
		TraceLayer T(TC);

		// Balayette : couche entière en un passage. Brosse : un quart.
		const CleanStroke Hand = Make(L, -1000, 0, 1000, 0, 250, ToolId::HandBroom, 1);
		CHECK(M.ApplyStroke(Hand, OpenLimits()).IsAccepted());
		T.StampConfirmed(Hand);
		const CleanStroke Brush = Make(L, -1000, 1000, 1000, 1000, 120, ToolId::Toothbrush, 2);
		CHECK(M.ApplyStroke(Brush, OpenLimits()).IsAccepted());
		T.StampConfirmed(Brush);

		const WindowFrame W = FrameAround(L, 0.0, 0.0, 8.0, 400);  // 2 cm par texel
		FeelWindow FW;
		std::vector<uint8_t> Win;
		const WindowStats S = FW.Fill(&M, &T, W, Win);
		CHECK(Win.size() == size_t(400) * 400 * 4);
		CHECK(S.TouchedTexels > 0 && S.TracedTexels > 0 && S.PredictedTexels == 0);
		const uint8_t* H = WinAt(Win, W, L, 0.0, 0.0);
		CHECK(H[0] == 255 && H[1] == 255);
		CHECK((H[2] & 7) == unsigned(ToolId::HandBroom) && (H[2] >> 4) == 4);
		const uint8_t* B = WinAt(Win, W, L, 0.0, 1.0);
		CHECK(B[0] > 200);
		CHECK(B[1] >= 60 && B[1] <= 68);  // un quart : 255 / 4
		CHECK((B[2] & 7) == unsigned(ToolId::Toothbrush) && (B[2] >> 4) == 1);
		const uint8_t* Far = WinAt(Win, W, L, 0.0, 2.5);
		CHECK(Far[0] == 0 && Far[1] == 0 && Far[2] == 0);
		// Paroi : juste au-delà du bord (12,5 cm + 3 cm), la profondeur est
		// encore celle du fond alors que la part enlevée tombe à 0.
		const uint8_t* Edge = WinAt(Win, W, L, 0.0, 0.145);
		std::printf("fenêtre : balayette R=%d G=%d, brosse 1 passage R=%d G=%d, bord R=%d G=%d\n", H[0], H[1], B[0], B[1], Edge[0], Edge[1]);
		CHECK(Edge[1] == 255);

		// Trois passages de brosse de plus : la couche entière.
		for (uint32_t K = 0; K < 3; ++K)
		{
			const CleanStroke More = Make(L, -1000, 1000, 1000, 1000, 120, ToolId::Toothbrush, 3 + K);
			CHECK(M.ApplyStroke(More, OpenLimits()).IsAccepted());
		}
		FW.Fill(&M, &T, W, Win);
		B = WinAt(Win, W, L, 0.0, 1.0);
		CHECK(B[1] == 255);

		// Prédiction d'un passage de brosse sur sol vierge : R plein, G = un quart.
		const CleanStroke P = Make(L, -1000, -1500, 1000, -1500, 120, ToolId::Toothbrush, 20);
		T.StampPredicted(P, 0, &M);
		const WindowStats S2 = FW.Fill(&M, &T, W, Win);
		CHECK(S2.PredictedTexels > 0);
		const uint8_t* Pr = WinAt(Win, W, L, 0.0, -1.5);
		CHECK(Pr[0] == 255 && Pr[1] == 64 && (Pr[2] & 8) != 0);
		// Refus : la fenêtre redevient vierge à cet endroit (la boîte précédente est effacée).
		T.Reject(P.Id);
		FW.Fill(&M, &T, W, Win);
		Pr = WinAt(Win, W, L, 0.0, -1.5);
		CHECK(Pr[0] == 0 && Pr[1] == 0 && Pr[2] == 0);

		// Même contenu qu'une fenêtre neuve (le cache ne laisse rien traîner).
		FeelWindow Fresh;
		std::vector<uint8_t> Win2;
		Fresh.Fill(&M, &T, W, Win2);
		CHECK(Win == Win2);
		// Sans rien : tout à zéro.
		CleanlinessAuthority Empty;
		FW.Fill(&Empty, nullptr, W, Win);
		CHECK(std::all_of(Win.begin(), Win.end(), [](uint8_t X) { return X == 0; }));
	}

	void TestDust()
	{
		const Vec3d Up{ 0.0, 0.0, 1.0 };
		DustConfig C;
		C.Seed = 7;
		DustSim D(C);
		D.EmitForStroke(ToolId::HandBroom, Vec3d{ 0, 0, 0 }, Vec3d{ 0.02, 0, 0 }, Up, 250, 1.0, 10.0);
		CHECK(D.Count() == 30);  // balayette : 30 grains visibles par gramme
		double MaxLife = 0.0, MaxRange = 0.0, MaxHeight = 0.0;
		bool bBelow = false, bLanded = true;
		for (const DustGrain& G : D.All())
		{
			CHECK(std::fabs(G.G.Z + 1.62) < 1e-12);
			MaxLife = std::max(MaxLife, G.Life);
			// Échantillonne la trajectoire.
			for (int K = 0; K <= 20; ++K)
			{
				const double T = G.Life * K / 20.0;
				const Vec3d P = Add(G.P0, Add(Scale(G.V0, T), Scale(G.G, 0.5 * T * T)));
				if (P.Z < -1e-9) bBelow = true;
				MaxHeight = std::max(MaxHeight, P.Z);
				if (K == 20)
				{
					if (std::fabs(P.Z) > 1e-9) bLanded = false;
					MaxRange = std::max(MaxRange, std::hypot(P.X - G.P0.X, P.Y - G.P0.Y));
				}
			}
		}
		CHECK(!bBelow && bLanded);
		// Balayette : 1,4 m/s au plus, 45° au plus -> portée ≤ v²/g ≈ 1,21 m, vol ≤ 2 v sin45 / g ≈ 1,22 s.
		CHECK(MaxRange < 1.25 && MaxLife < 1.25 && MaxHeight < 0.31);
		std::printf("grains balayette (1 g) : %zu grains, vol max %.2f s, portée max %.2f m, hauteur max %.2f m\n", D.Count(), MaxLife, MaxRange, MaxHeight);

		std::vector<GrainInstance> Now;
		D.Evaluate(10.1, Now);
		CHECK(Now.size() == 30);
		D.Advance(10.0 + MaxLife + 1e-6);
		CHECK(D.Count() == 0);

		// Même graine, mêmes grains.
		DustSim D2(C), D3(C);
		D2.EmitForStroke(ToolId::Toothbrush, Vec3d{ 0, 0, 0 }, Vec3d{ 0.03, 0, 0 }, Up, 20, 1.0, 0.0);
		D3.EmitForStroke(ToolId::Toothbrush, Vec3d{ 0, 0, 0 }, Vec3d{ 0.03, 0, 0 }, Up, 20, 1.0, 0.0);
		CHECK(D2.Count() == D3.Count() && D2.Count() == 60);
		bool bSame = D2.Count() == D3.Count();
		for (size_t K = 0; bSame && K < D2.Count(); ++K) bSame = D2.All()[K].V0.X == D3.All()[K].V0.X && D2.All()[K].Life == D3.All()[K].Life;
		CHECK(bSame);
		// Brosse : vers l'arrière (composante le long du passage négative en moyenne).
		double MeanAlong = 0.0;
		for (const DustGrain& G : D2.All()) MeanAlong += G.V0.X;
		CHECK(MeanAlong < 0.0);

		// Petit passage de brosse (0,01 g, 0,3 grain attendu) : en moyenne 0,3 grain.
		DustSim Small(C);
		for (int K = 0; K < 1000; ++K) Small.EmitForStroke(ToolId::Toothbrush, Vec3d{ 0, 0, 0 }, Vec3d{ 0.01, 0, 0 }, Up, 20, 0.005, 0.0);
		std::printf("brosse 0,005 g × 1000 : %zu grains (300 attendus)\n", Small.Count());
		CHECK(Small.Count() > 240 && Small.Count() < 360);

		// Aspirateur : chaque grain finit dans la buse (3 cm au-dessus du point d'arrivée).
		DustSim V(C);
		const Vec3d To{ 1.0, 2.0, 0.0 };
		V.EmitForStroke(ToolId::BackpackVacuum, Vec3d{ 0, 2.0, 0 }, To, Up, 1000, 2.0, 5.0);
		CHECK(V.Count() == 12);
		for (const DustGrain& G : V.All())
		{
			const Vec3d P = Add(G.P0, Add(Scale(G.V0, G.Life), Scale(G.G, 0.5 * G.Life * G.Life)));
			CHECK(std::fabs(P.X - To.X) < 1e-9 && std::fabs(P.Y - To.Y) < 1e-9 && std::fabs(P.Z - 0.03) < 1e-9);
			CHECK(G.bToHead && G.Life < 0.25);
		}

		// Plafond : les plus anciens disparaissent.
		DustConfig CC = C;
		CC.MaxGrains = 100;
		DustSim Cap(CC);
		for (int K = 0; K < 10; ++K) Cap.EmitForStroke(ToolId::PushBroom, Vec3d{ 0, 0, 0 }, Vec3d{ 0.05, 0, 0 }, Up, 600, 2.0, double(K));
		CHECK(Cap.Count() == 100);
		CHECK(Cap.All().front().T0 >= 5.0 && Cap.All().back().T0 == 9.0);  // 24 grains par passage

		// Curseur « poussière plus visible » : plus de grains, plus gros.
		DustConfig Vis = C;
		Vis.Visibility = 1.0;
		DustSim DV(Vis);
		DV.EmitForStroke(ToolId::HandBroom, Vec3d{ 0, 0, 0 }, Vec3d{ 0.02, 0, 0 }, Up, 250, 1.0, 0.0);
		CHECK(DV.Count() == 90);
	}

	void TestContact()
	{
		ContactFeel F;
		ContactInput In;
		In.Tool = ToolId::HandBroom;
		In.bActive = true;
		In.ReserveCapacityG = 500;
		In.DtS = 1.0 / 60.0;
		ContactOutput O;
		// Sur du sale pendant 0,5 s.
		for (int K = 0; K < 30; ++K)
		{
			In.SweptTexels = 50;
			In.DirtyTexels = 50;
			O = F.Update(In);
		}
		CHECK(O.Dirt > 0.95f && O.Grit > 0.9f && O.Smooth < 0.05f);
		// Passe sur du propre : le crissement s'éteint en moins de 0,3 s.
		for (int K = 0; K < 18; ++K)
		{
			In.DirtyTexels = 0;
			O = F.Update(In);
		}
		CHECK(O.Dirt < 0.05f && O.Grit < 0.05f && O.Smooth > 0.6f);
		// Relâché : silence.
		In.bActive = false;
		for (int K = 0; K < 60; ++K) O = F.Update(In);
		CHECK(O.Grit < 0.01f && O.Smooth < 0.01f && O.Rumble < 0.01f);

		// Tics de réserve : balayette, un tic tous les 2 g.
		F = ContactFeel();
		In.bActive = true;
		In.ReserveG = 100;
		O = F.Update(In);
		CHECK(O.ReserveTicks == 0);
		int Ticks = 0;
		for (int K = 0; K < 10; ++K)
		{
			In.ReserveG += 3;
			Ticks += F.Update(In).ReserveTicks;
		}
		CHECK(Ticks == 15);
		In.ReserveG = 0;  // dépôt : pas de tic
		CHECK(F.Update(In).ReserveTicks == 0);

		// Bip du m² : au franchissement de 10 000 cm².
		In.PlayerCleanedCm2 = 9990;
		CHECK(!F.Update(In).bSquareMeter);
		In.PlayerCleanedCm2 = 10010;
		CHECK(F.Update(In).bSquareMeter);
		CHECK(!F.Update(In).bSquareMeter);
	}

	/** La brosse en quarts dans la vraie chaîne : tête qui frotte 4 fois chaque
	 *  rang (4 fois plus vite que la vitesse du GDD), masque qui retire un quart par passage. Le débit reste
	 *  celui du GDD (2 cm × 10 cm/s = 0,002 m²/s) et la poussière par m² ne change pas. */
	struct ChainResult
	{
		double M2 = 0.0;
		int64_t DustG = 0;
		size_t Partial = 0;
	};

	ChainResult RunChain(uint32_t PassesPerRow, int Quarters, SpeedMmPerS Speed, uint32_t Seconds)
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		CleanlinessConfig MC;
		MC.QuartersPerPass[int(ToolId::Toothbrush)] = uint8_t(Quarters);
		CleanlinessAuthority M(MC);
		M.UpdateResidency({ PanTest::At(L, 0.5, 0.0) });
		Pan::CleaningTools::ToolHead Head;
		Pan::CleaningTools::ToolHeadParams Params = Pan::CleaningTools::DefaultHeadParams(ToolId::Toothbrush);
		Params.PassesPerRow = PassesPerRow;
		ToolSpec Spec;
		Spec.Tool = ToolId::Toothbrush;
		Spec.WidthMm = 20;
		Spec.HeadSpeedMmPerS = Speed;
		Spec.ReserveCapacityG = 40;
		StrokeLimits Lim = OpenLimits();
		Lim.MaxWidthMm = Spec.WidthMm;
		Lim.MaxHeadSpeedMmPerS = Speed * SpeedMmPerS(PassesPerRow);  // comme ToolHost::LimitsFor

		Pan::CleaningTools::ToolHeadInput In;
		In.bAction = true;
		In.Feet = PanTest::At(L, 0.0, 0.0);
		In.Facing = L.East;
		std::vector<Pan::CleaningTools::HeadStroke> Out;
		ChainResult R;
		uint32_t Seq = 0;
		int64_t Cm2 = 0;
		int64_t NowMs = 0;
		for (uint32_t F = 0; F < Seconds * 1000 / 16; ++F)
		{
			// Le joueur avance au pas des rangs (2 cm toutes les 3 s : 30 cm à
			// 10 cm/s, ou 4 × 30 cm à 40 cm/s) ; immobile, il repasserait sur
			// son carré de 30 cm déjà propre.
			In.Feet = PanTest::At(L, double(F) * 0.016 * 0.020 / 3.0, 0.0);
			Out.clear();
			Head.Tick(In, Spec, Params, 16, Out);
			for (const auto& H : Out)
			{
				CleanStroke S;
				S.Id.Player = 1;
				S.Id.Seq = ++Seq;
				S.Tool = ToolId::Toothbrush;
				S.From = H.From;
				S.To = H.To;
				S.Up = H.Up;
				S.WidthMm = H.WidthMm;
				S.DurationMs = H.DurationMs;
				S.TimeMs = NowMs + int64_t(H.EndOffsetMs);
				const CleanResult Res = M.ApplyStroke(S, Lim);
				CHECK(Res.IsAccepted());
				Cm2 += Res.CleanedCm2;
				R.DustG += Res.DustG;
			}
			NowMs += 16;
		}
		R.M2 = double(Cm2) / 1e4;
		R.Partial = M.PartialTexelCount();
		return R;
	}

	void TestChain()
	{
		const ChainResult Gdd = RunChain(1, 4, 100, 60);    // d'origine : brosse entière à 10 cm/s
		const ChainResult Quart = RunChain(4, 1, 100, 60);  // décidé : 4 passages par rang, la tête va 4 fois plus vite (40 cm/s)
		const ChainResult Slow = RunChain(4, 1, 25, 60);    // autre lecture : tête à 10 cm/s, 4 fois moins de débit
		const ChainResult Mid = RunChain(4, 1, 100, 50);    // arrêt en cours de rang : couche entamée
		std::printf("brosse 60 s : d'origine %.4f m² (%" PRId64 " g) ; 4 passages à 40 cm/s %.4f m² (%" PRId64 " g) ; 4 passages à 10 cm/s %.4f m² ; arrêt à 50 s : %zu texels entamés\n",
			Gdd.M2, Gdd.DustG, Quart.M2, Quart.DustG, Slow.M2, Mid.Partial);
		CHECK(Mid.Partial > 0);
		// Le débit du GDD est gardé à 10 % près (les retournements et le rang
		// entamé à la fin ne comptent pas pareil) ; la poussière suit l'aire.
		CHECK(Quart.M2 > 0.9 * Gdd.M2 && Quart.M2 < 1.1 * Gdd.M2);
		CHECK(Slow.M2 < 0.3 * Gdd.M2);
		const double GPerM2Gdd = double(Gdd.DustG) / std::max(1e-9, Gdd.M2);
		const double GPerM2Quart = double(Quart.DustG) / std::max(1e-9, Quart.M2);
		CHECK(GPerM2Quart > 0.85 * GPerM2Gdd && GPerM2Quart < 1.2 * GPerM2Gdd);
	}

	/** La tête qui suit le curseur (demande d'Adrien après l'essai) : frotter sur
	 *  place, nettoyer en marchant, se lever sur un geste brusque ou hors de portée. */
	struct FollowRun
	{
		LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		CleanlinessAuthority M;
		Pan::CleaningTools::ToolHead Head;
		Pan::CleaningTools::ToolHeadParams Params;
		ToolSpec Spec;
		StrokeLimits Lim;
		uint32_t Seq = 0;
		int64_t Cm2 = 0;
		int Strokes = 0, Refused = 0;
		double MaxLenM = 0.0;
		double MaxAreaRatio = 0.0;  // largeur × longueur / (largeur de l'outil × plafond × durée)
		LengthMm MinWidthMm = 1 << 30;
		int64_t TotalMs = 0;

		static CleanlinessConfig Cfg()
		{
			CleanlinessConfig C;
			C.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
			return C;
		}
		/** Fast : Thin pour les essais du 6 décembre (trait aminci), FullWidth pour
		 *  la décision du 15 décembre (pleine largeur, la tête traîne). */
		FollowRun(ToolId Tool, LengthMm Width, SpeedMmPerS Speed, uint32_t Passes,
			Pan::CleaningTools::FollowFast Fast = Pan::CleaningTools::FollowFast::Thin) : M(Cfg())
		{
			M.UpdateResidency({ PanTest::At(L, 1.0, 0.0) });
			Params = Pan::CleaningTools::DefaultHeadParams(Tool);
			Params.Mode = Pan::CleaningTools::HeadMode::FollowAim;
			Params.Fast = Fast;
			Params.PassesPerRow = Passes;
			Spec.Tool = Tool;
			Spec.WidthMm = Width;
			Spec.HeadSpeedMmPerS = Speed;
			Spec.ReserveCapacityG = 1 << 30;
			Lim = OpenLimits();
			Lim.MaxWidthMm = Width;
			Lim.MaxHeadSpeedMmPerS = Speed * SpeedMmPerS(Passes);  // comme ToolHost::LimitsFor
		}
		uint32_t DtMs = 16;
		void Frame(bool bAction, double FeetX, double AimX, double AimY)
		{
			Pan::CleaningTools::ToolHeadInput In;
			In.bAction = bAction;
			In.Feet = PanTest::At(L, FeetX, 0.0);
			In.Facing = L.East;
			In.bHasAim = true;
			In.Aim = PanTest::At(L, AimX, AimY);
			std::vector<Pan::CleaningTools::HeadStroke> Out;
			Head.Tick(In, Spec, Params, DtMs, Out);
			for (const auto& H : Out)
			{
				CleanStroke S;
				S.Id.Player = 1;
				S.Id.Seq = ++Seq;
				S.Tool = Spec.Tool;
				S.From = H.From;
				S.To = H.To;
				S.Up = H.Up;
				S.WidthMm = H.WidthMm;
				S.DurationMs = H.DurationMs;
				S.TimeMs = int64_t(Seq) * DtMs;
				const CleanResult R = M.ApplyStroke(S, Lim);
				++Strokes;
				if (!R.IsAccepted()) ++Refused;
				Cm2 += R.CleanedCm2;
				MaxLenM = std::max(MaxLenM, PanTest::Dist(H.From, H.To));
				MaxAreaRatio = std::max(MaxAreaRatio, double(H.WidthMm) * PanTest::Dist(H.From, H.To) * 1000.0
					/ (double(Lim.MaxWidthMm) * double(Lim.MaxHeadSpeedMmPerS) * double(H.DurationMs) * 1e-3));
				MinWidthMm = std::min(MinWidthMm, H.WidthMm);
			}
		}
	};

	void TestFollow()
	{
		// Curseur immobile : la tête se pose, rien ne part.
		{
			FollowRun R(ToolId::Toothbrush, 20, 100, 4);
			for (int F = 0; F < 60; ++F) R.Frame(true, 0.0, 0.5, 0.0);
			CHECK(R.Strokes == 0 && R.Head.IsHeadDown());
		}
		// Frotter sur place à la brosse : le curseur fait des allers-retours de 20 cm,
		// 1 par seconde (63 cm/s au plus vite, au-dessus des 40 cm/s de la brosse :
		// le trait s'amincit au milieu de chaque aller). La tête colle au curseur.
		{
			FollowRun R(ToolId::Toothbrush, 20, 100, 4);
			for (int F = 0; F < 62 * 6; ++F)
			{
				const double Ph = double(F) * 0.016;
				R.Frame(true, 0.0, 0.4 + 0.1 * std::sin(Ph * 2.0 * 3.14159265358979), 0.0);
			}
			std::printf("suivi du curseur, brosse frottée 6 s sur 20 cm : %d passages, %d refusés, %.4f m², trait de %d à 20 mm, débit au plus %.2f × l'outil\n",
				R.Strokes, R.Refused, double(R.Cm2) / 1e4, int(R.MinWidthMm), R.MaxAreaRatio);
			CHECK(R.Refused == 0 && R.Strokes > 30);
			CHECK(R.Cm2 > 30);
			CHECK(R.MinWidthMm < 20 && R.MinWidthMm >= 2);
			CHECK(R.MaxAreaRatio <= 1.001);
		}
		// En marchant à la balayette (20 cm/s) : le curseur avance avec le joueur.
		// Plus lent que l'outil : traînée continue de pleine largeur. Plus vite :
		// traînée continue plus fine, même aire par seconde (débit du GDD).
		for (const double Walk : { 0.15, 0.6 })
		{
			FollowRun R(ToolId::HandBroom, 250, 200, 1);
			for (int F = 0; F < 625; ++F)  // 10 s
			{
				const double X = Walk * double(F) * 0.016;
				R.Frame(true, X, X + 0.7, 0.0);
			}
			const double Continuous = 0.25 * Walk * 10.0;  // largeur × distance, m²
			const double Capped = 0.25 * 0.2 * 10.0;       // largeur × vitesse de l'outil
			const double Expected = std::min(Continuous, Capped);
			std::printf("suivi du curseur, balayette en marchant 10 s à %.0f cm/s : %.3f m² (plafond %.3f), trait de %d mm, %d refusés\n",
				Walk * 100.0, double(R.Cm2) / 1e4, Expected, int(R.MinWidthMm), R.Refused);
			CHECK(R.Refused == 0);
			CHECK(double(R.Cm2) / 1e4 > 0.9 * Expected && double(R.Cm2) / 1e4 <= 1.05 * Expected);
			if (Walk > 0.2) CHECK(R.MinWidthMm < 250 / 2);
			CHECK(R.MaxAreaRatio <= 1.001);
		}
		// Caméra balayée en tous sens à la brosse : arc de 70 cm de rayon autour des
		// pieds, aller-retour sur 90° en 1 s (3,5 m/s au plus
		// vite), puis 4 fois par seconde (14 m/s : au-delà de 10 fois l'outil, trait pointillé).
		// Rien n'est refusé, le débit ne dépasse jamais celui de l'outil, le trait
		// suit la courbe (passages courts dans les virages).
		for (const double Turns : { 1.0, 4.0 })
		{
			FollowRun R(ToolId::Toothbrush, 20, 100, 4);
			double PathM = 0.0;
			double PX = 0.7, PY = 0.0;
			for (int F = 0; F < 62 * 4; ++F)  // 4 s
			{
				const double Ph = double(F) * 0.016;
				const double A = 0.25 * 3.14159265358979 * (1.0 - std::cos(Ph * 2.0 * 3.14159265358979 * Turns));
				const double X = 0.7 * std::cos(A), Y = 0.7 * std::sin(A);
				PathM += std::sqrt((X - PX) * (X - PX) + (Y - PY) * (Y - PY));
				PX = X; PY = Y;
				R.Frame(true, 0.0, X, Y);
			}
			const double CapM2 = 0.02 * 0.4 * 4.0 / 4.0;  // 2 cm × 40 cm/s × 4 s, en quarts de couche
			std::printf("suivi du curseur, caméra balayée %.0f fois par seconde (%.1f m parcourus) : %d passages, %d refusés, %.4f m² (plafond %.4f), trait de %d mm, débit au plus %.2f × l'outil\n",
				Turns, PathM, R.Strokes, R.Refused, double(R.Cm2) / 1e4, CapM2, int(R.MinWidthMm), R.MaxAreaRatio);
			CHECK(R.Refused == 0);
			CHECK(R.MaxAreaRatio <= 1.001);
			CHECK(double(R.Cm2) / 1e4 <= 1.02 * CapM2 && double(R.Cm2) / 1e4 > 0.3 * CapM2);
			CHECK(R.MinWidthMm >= 2);
		}
		// Saut du curseur (plus de 1,5 m d'un coup) : la tête se lève, pas de trait.
		for (const auto Fast : { Pan::CleaningTools::FollowFast::Thin, Pan::CleaningTools::FollowFast::FullWidth })
		{
			FollowRun R(ToolId::HandBroom, 250, 2000, 1, Fast);
			for (int F = 0; F < 30; ++F) R.Frame(true, 0.0, -0.9 + 0.004 * F, 0.0);
			for (int F = 0; F < 30; ++F) R.Frame(true, 0.0, 1.2, 0.6);
			CHECK(R.MaxLenM < 0.5);
			CHECK(R.Refused == 0);
			// Hors de portée (au-delà de 3,5 m des pieds, FollowReachMm) : levée.
			R.Frame(true, 0.0, 4.0, 0.0);
			CHECK(!R.Head.IsHeadDown());
			// Relâché : la tête se lève aussi.
			R.Frame(true, 0.0, 0.5, 0.0);
			CHECK(R.Head.IsHeadDown());
			R.Frame(false, 0.0, 0.5, 0.0);
			CHECK(!R.Head.IsHeadDown());
		}
	}
}

namespace
{
	/** Pleine largeur (décision d'Adrien du 15 décembre 2026, après « le grand
	 *  balai ne nettoie pas toujours à sa taille, surtout quand on se
	 *  déplace »). Avant : en marchant à 3,5 m/s, le balai-brosse de 60 cm à
	 *  0,5 m/s laissait un trait de 8,5 cm (14 % de sa largeur). */
	void TestFollowFullWidth()
	{
		using Pan::CleaningTools::FollowFast;
		// Grand balai de 60 cm, vitesse de geste 3,5 m/s (head_speed_mm_s relevé
		// par le fil « Raccourcir l'ère 0 »), en marchant tout droit, curseur 2 m
		// devant. Jusqu'à 3,5 m/s : traînée continue de 60 cm. Au sprint (9 m/s) :
		// toujours 60 cm de large, la tête traîne puis est tirée (trous), l'aire
		// reste largeur × 3,5 m/s. Rien n'est refusé par l'hôte.
		for (const double Walk : { 0.3, 1.0, 3.5, 9.0 })
		{
			FollowRun R(ToolId::PushBroom, 600, 3500, 1, FollowFast::FullWidth);
			const int Frames = 250;  // 4 s
			for (int F = 0; F < Frames; ++F)
			{
				const double X = Walk * double(F) * 0.016;
				R.Frame(true, X, X + 2.0, 0.0);
			}
			const double Expected = 0.6 * std::min(Walk, 3.5) * double(Frames - 1) * 0.016;
			std::printf("pleine largeur, grand balai en marchant 4 s à %.1f m/s : %.2f m² (attendu %.2f), trait de %d mm, %d refusés\n",
				Walk, double(R.Cm2) / 1e4, Expected, int(R.MinWidthMm), R.Refused);
			CHECK(R.Refused == 0);
			CHECK(R.MinWidthMm == 600);
			CHECK(R.MaxAreaRatio <= 1.15 + 1e-3);
			if (Walk <= 3.5) CHECK(double(R.Cm2) / 1e4 > 0.97 * Expected && double(R.Cm2) / 1e4 < 1.03 * Expected);
			else CHECK(double(R.Cm2) / 1e4 > 0.75 * Expected && double(R.Cm2) / 1e4 < 1.03 * Expected);
		}
		// Valeurs d'avant le rééquilibrage (0,5 m/s) : en marchant à 3,5 m/s, le
		// trait reste à 60 cm (avant : 8,5 cm) ; la tête traîne, l'aire reste
		// celle de l'outil.
		{
			FollowRun R(ToolId::PushBroom, 600, 500, 1, FollowFast::FullWidth);
			for (int F = 0; F < 250; ++F) { const double X = 3.5 * double(F) * 0.016; R.Frame(true, X, X + 2.0, 0.0); }
			std::printf("pleine largeur, grand balai à 0,5 m/s en marchant à 3,5 m/s : %.2f m², trait de %d mm, %d refusés\n",
				double(R.Cm2) / 1e4, int(R.MinWidthMm), R.Refused);
			CHECK(R.Refused == 0 && R.MinWidthMm == 600);
		}
		// Virages : cercle de 1,5 m de rayon à 0,45 m/s, debout. Les jonctions
		// couvrent le coin extérieur : l'anneau entier (2πRw) est nettoyé, à toute
		// fréquence d'images (trait aminci du 6 décembre : 94,4 %, bord en dents de scie).
		for (const uint32_t Fps : { 30u, 60u, 144u })
		{
			for (const FollowFast Fast : { FollowFast::Thin, FollowFast::FullWidth })
			{
				FollowRun R(ToolId::PushBroom, 600, 500, 1, Fast);
				R.DtMs = 1000 / Fps;
				const double Radius = 1.5, Speed = 0.45;
				const int Frames = int(2.0 * 3.14159265358979 * Radius / Speed * 1000.0 / double(R.DtMs));
				for (int F = 0; F <= Frames; ++F)
				{
					const double A = Speed * double(F) * double(R.DtMs) * 1e-3 / Radius;
					R.Frame(true, 0.0, Radius * std::cos(A), Radius * std::sin(A));
				}
				const double Ring = 2.0 * 3.14159265358979 * Radius * 0.6;
				const double Ratio = double(R.Cm2) / 1e4 / Ring;
				std::printf("%s, cercle de 1,5 m au grand balai à %u i/s : %.1f %% de l'anneau, %d refusés\n",
					Fast == FollowFast::Thin ? "trait aminci" : "pleine largeur", Fps, 100.0 * Ratio, R.Refused);
				CHECK(R.Refused == 0);
				// Jonctions : recul pris en partie sur la tolérance de E0-1 (1,25), au plus 1,15.
				CHECK(R.MaxAreaRatio <= 1.15 + 1e-3);
				if (Fast == FollowFast::FullWidth) CHECK(Ratio > 0.99 && Ratio < 1.01);
			}
		}
		// Coups de caméra à la brosse (arc de 70 cm, 3,5 m/s puis 14 m/s au plus
		// vite) : pleine largeur, la tête traîne, rien de refusé, débit tenu.
		for (const double Turns : { 1.0, 4.0 })
		{
			FollowRun R(ToolId::Toothbrush, 20, 100, 4, FollowFast::FullWidth);
			for (int F = 0; F < 62 * 4; ++F)
			{
				const double Ph = double(F) * 0.016;
				const double A = 0.25 * 3.14159265358979 * (1.0 - std::cos(Ph * 2.0 * 3.14159265358979 * Turns));
				R.Frame(true, 0.0, 0.7 * std::cos(A), 0.7 * std::sin(A));
			}
			const double CapM2 = 0.02 * 0.4 * 4.0 / 4.0;  // 2 cm × 40 cm/s × 4 s, en quarts de couche
			std::printf("pleine largeur, caméra balayée %.0f fois par seconde à la brosse : %d passages, %d refusés, trait de %d mm, %.4f m² (plafond %.4f), débit au plus %.2f × l'outil\n",
				Turns, R.Strokes, R.Refused, int(R.MinWidthMm), double(R.Cm2) / 1e4, CapM2, R.MaxAreaRatio);
			CHECK(R.Refused == 0 && R.Strokes > 20);
			CHECK(R.MinWidthMm == 20);
			CHECK(R.MaxAreaRatio <= 1.15 + 1e-3);
			// Les jonctions repassent un quart de couche sur du déjà entamé : un peu
			// plus que largeur × vitesse × durée dans les virages serrés.
			CHECK(double(R.Cm2) / 1e4 <= 1.05 * CapM2);
		}
		// Laisse : le curseur file à 25 m/s, la tête (20 cm/s) ne traîne jamais à
		// plus de 1 m derrière lui.
		{
			FollowRun R(ToolId::HandBroom, 250, 200, 1, FollowFast::FullWidth);
			double MaxLag = 0.0;
			for (int F = 0; F < 40; ++F)
			{
				const double AimX = -1.0 + 0.4 * double(F % 6);
				R.Frame(true, 0.0, AimX, 0.0);
				MaxLag = std::max(MaxLag, PanTest::Dist(R.Head.HeadPosition(), PanTest::At(R.L, AimX, 0.0)));
			}
			CHECK(R.Refused == 0);
			CHECK(R.Strokes == 0 || R.MinWidthMm == 250);
			CHECK(MaxLag <= 1.0 + 1e-6);
			CHECK(R.MaxAreaRatio <= 1.15 + 1e-3);
		}
	}

	/** Fenêtre refaite par morceaux = fenêtre neuve, à travers prédictions,
	 *  confirmations, refus, brouillons et un recentrage. */
	void TestIncrementalWindow()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		CleanlinessConfig Cfg;
		Cfg.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
		CleanlinessAuthority M(Cfg);
		M.UpdateResidency({ PanTest::At(L, 0.0, 0.0) });
		TraceConfig TC;
		TC.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
		TraceLayer T(TC);
		FeelWindow FW;
		std::vector<uint8_t> Win, Win2;
		WindowFrame W = FrameAround(L, 0.0, 0.0, 16.0, 400);
		PanGround::PanRng Rng(20261206);
		uint32_t Seq = 0;
		std::vector<CleanStroke> InFlight;
		int Mismatch = 0, Steps = 0;
		for (int K = 0; K < 240; ++K)
		{
			if (K == 150) W = FrameAround(L, 1.0, 0.5, 16.0, 400);  // recentrage
			const int Op = int(PanTest::RandRange(Rng, 0, 9));
			const int64_t X0 = PanTest::RandRange(Rng, -5000, 5000), Y0 = PanTest::RandRange(Rng, -5000, 5000);
			const int64_t X1 = X0 + PanTest::RandRange(Rng, -600, 600), Y1 = Y0 + PanTest::RandRange(Rng, -600, 600);
			const bool bBrush = PanTest::RandRange(Rng, 0, 2) != 0;
			const CleanStroke S = Make(L, X0, Y0, X1, Y1, bBrush ? 20 : 250, bBrush ? ToolId::Toothbrush : ToolId::HandBroom, ++Seq);
			if (Op <= 3) { T.StampPredicted(S, K * 16, &M); InFlight.push_back(S); }
			else if (Op <= 5 && !InFlight.empty())
			{
				const CleanStroke C = InFlight.front();
				InFlight.erase(InFlight.begin());
				if (M.ApplyStroke(C, OpenLimits()).IsAccepted()) T.StampConfirmed(C);
				else T.Reject(C.Id);
			}
			else if (Op == 6 && !InFlight.empty()) { T.Reject(InFlight.back().Id); InFlight.pop_back(); }
			else if (Op == 7) { CleanStroke D = S; D.Id.Seq = 0; T.SetDraft(&D); }
			else if (Op == 8) T.SetDraft(nullptr);
			else T.Expire(K * 16);
			const WindowStats A = FW.Fill(&M, &T, W, Win);
			FeelWindow Fresh;
			const WindowStats B = Fresh.Fill(&M, &T, W, Win2);
			++Steps;
			if (Win != Win2 || A.TouchedTexels != B.TouchedTexels || A.TracedTexels != B.TracedTexels || A.PredictedTexels != B.PredictedTexels || A.Tiles != B.Tiles)
			{
				if (Mismatch == 0)
				{
					size_t First = 0;
					while (First < Win.size() && Win[First] == Win2[First]) ++First;
					std::printf("  étape %d (op %d) : octet %zu (texel %zu, canal %zu) %d au lieu de %d ; comptes %u/%u %u/%u %u/%u %u/%u ; sale %d,%d-%d,%d\n", K, Op, First, First / 4, First % 4,
						First < Win.size() ? int(Win[First]) : -1, First < Win.size() ? int(Win2[First]) : -1,
						A.TouchedTexels, B.TouchedTexels, A.TracedTexels, B.TracedTexels, A.PredictedTexels, B.PredictedTexels, A.Tiles, B.Tiles,
						FW.DirtyI0, FW.DirtyJ0, FW.DirtyI1, FW.DirtyJ1);
					const size_t Tx = First / 4;
					const double XM = W.SizeM * ((double(Tx % W.Texels) + 0.5) / W.Texels) - 8.0, YM = W.SizeM * ((double(Tx / W.Texels) + 0.5) / W.Texels) - 8.0;
					std::printf("  point %.3f %.3f : trace %04x ; voisins frais", XM, YM, unsigned(TraceAt(T, L, XM, YM)));
					for (int DJ = -1; DJ <= 1; ++DJ) for (int DI = -1; DI <= 1; ++DI) { const size_t Q = (Tx + size_t(DJ * int(W.Texels) + DI)) * 4; std::printf(" [%d %d %d]", Win2[Q], Win2[Q + 1], Win2[Q + 2]); }
					std::printf("\n");
				}
				++Mismatch;
			}
		}
		std::printf("fenêtre par morceaux : %d étapes, %d différentes d'une fenêtre neuve\n", Steps, Mismatch);
		CHECK(Mismatch == 0);
	}

	/** Délai entre le passage du curseur en un point et l'apparition du creux
	 *  en ce point dans la fenêtre envoyée au GPU, à 60 images par seconde, sur
	 *  l'hôte (passage appliqué tout de suite).
	 *  Avant : creux posé par passages de 100 ms, fenêtre envoyée à 20 Hz.
	 *  Après : brouillon de la tête posé à chaque image, fenêtre refaite à
	 *  chaque image (seulement ce qui a changé). Il faut ajouter une image pour
	 *  le GPU (16 ms). */
	struct LatencyResult { double MeanMs = 0.0, MaxMs = 0.0, FillMs = 0.0, FillMaxMs = 0.0; };

	LatencyResult MeasureLatency(bool bNew, ToolId Tool, LengthMm Width, SpeedMmPerS Speed, uint32_t Passes, double CursorMps)
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		CleanlinessConfig Cfg;
		Cfg.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
		CleanlinessAuthority M(Cfg);
		M.UpdateResidency({ PanTest::At(L, 0.0, 0.0), PanTest::At(L, 8.0, 0.0) });
		TraceConfig TC;
		TC.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
		TraceLayer T(TC);
		// Sol déjà bien nettoyé autour (10 m × 6 m à la balayette) : la fenêtre a du travail.
		uint32_t PreSeq = 100000;
		for (int Row = 0; Row < 24; ++Row)
		{
			const CleanStroke S = Make(L, -6000, 2000 + Row * 250, 4000, 2000 + Row * 250, 250, ToolId::HandBroom, ++PreSeq);
			for (int K = 0; K < 10; ++K)
			{
				CleanStroke P = Make(L, -6000 + K * 1000, 2000 + Row * 250, -5000 + K * 1000, 2000 + Row * 250, 250, ToolId::HandBroom, ++PreSeq);
				if (M.ApplyStroke(P, OpenLimits()).IsAccepted()) T.StampConfirmed(P);
			}
			(void)S;
		}
		Pan::CleaningTools::ToolHead Head;
		Pan::CleaningTools::ToolHeadParams Params = Pan::CleaningTools::DefaultHeadParams(Tool);
		Params.Mode = Pan::CleaningTools::HeadMode::FollowAim;
		// Mesure du rendu (curseur -> creux), pas de la tête : en pleine largeur,
		// la tête traîne exprès derrière un geste plus rapide que l'outil.
		Params.Fast = Pan::CleaningTools::FollowFast::Thin;
		Params.PassesPerRow = Passes;
		ToolSpec Spec;
		Spec.Tool = Tool;
		Spec.WidthMm = Width;
		Spec.HeadSpeedMmPerS = Speed;
		Spec.ReserveCapacityG = 1 << 30;
		StrokeLimits Lim = OpenLimits();
		Lim.MaxWidthMm = Width;
		Lim.MaxHeadSpeedMmPerS = Speed * SpeedMmPerS(Passes);
		FeelWindow FW;
		std::vector<uint8_t> Win;
		const WindowFrame W = FrameAround(L, 0.0, 0.0, 64.0, 1600);
		FW.Fill(&M, &T, W, Win);
		uint32_t Seq = 0;
		LatencyResult R;
		double Sum = 0.0;
		int Count = 0;
		int64_t LastFillMs = -1000;
		// Points de mesure entre 0,5 s et 1,5 s de geste.
		std::vector<double> Probes, CursorAt, ShownAt;
		for (double PX = -2.0 + CursorMps * 0.5; PX < -2.0 + CursorMps * 1.5; PX += 0.01) Probes.push_back(PX);
		CursorAt.assign(Probes.size(), -1.0);
		ShownAt.assign(Probes.size(), -1.0);
		for (int F = 0; F < 120; ++F)  // 2 s
		{
			const int64_t NowMs = int64_t(F + 1) * 16;
			const double X = -2.0 + CursorMps * double(F + 1) * 0.016;
			Pan::CleaningTools::ToolHeadInput In;
			In.bAction = true;
			In.Feet = PanTest::At(L, X - 0.6, -0.5);
			In.Facing = L.East;
			In.bHasAim = true;
			In.Aim = PanTest::At(L, X, 0.0);
			std::vector<Pan::CleaningTools::HeadStroke> Out;
			Head.Tick(In, Spec, Params, 16, Out);
			for (const auto& H : Out)
			{
				CleanStroke S;
				S.Id = CommandId{ 1, ++Seq };
				S.Tool = Tool;
				S.From = H.From; S.To = H.To; S.Up = H.Up;
				S.WidthMm = H.WidthMm;
				S.DurationMs = H.DurationMs;
				S.TimeMs = NowMs;
				T.StampPredicted(S, NowMs, &M);
				if (M.ApplyStroke(S, Lim).IsAccepted()) T.StampConfirmed(S);
			}
			if (bNew)
			{
				Pan::CleaningTools::HeadStroke H;
				if (Head.PendingStroke(H))
				{
					CleanStroke D;
					D.Id = CommandId{ 1, 0 };
					D.Tool = Tool;
					D.From = H.From; D.To = H.To; D.Up = H.Up;
					D.WidthMm = H.WidthMm;
					D.DurationMs = H.DurationMs;
					T.SetDraft(&D);
				}
				else T.SetDraft(nullptr);
			}
			if (bNew || NowMs - LastFillMs >= 50)
			{
				LastFillMs = NowMs;
				const auto T0 = std::chrono::steady_clock::now();
				FW.Fill(&M, &T, W, Win);
				const double Ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count();
				R.FillMs += Ms;
				R.FillMaxMs = std::max(R.FillMaxMs, Ms);
			}
			// Points de mesure tous les 1 cm le long du chemin : instant où le
			// curseur y passe, puis instant où la fenêtre y montre un creux.
			for (size_t K = 0; K < Probes.size(); ++K)
			{
				const double PX = Probes[K];
				if (CursorAt[K] < 0 && X >= PX) CursorAt[K] = double(NowMs);
				if (ShownAt[K] < 0)
				{
					const uint8_t* D = WinAt(Win, W, L, PX, 0.0);
					if (D[0] >= 64 && D[1] > 0) ShownAt[K] = double(NowMs);  // seuil du bord dans le shader : 0,25
				}
			}
		}
		for (size_t K = 0; K < Probes.size(); ++K)
		{
			if (CursorAt[K] < 0 || ShownAt[K] < 0) continue;
			const double Ms = std::max(0.0, ShownAt[K] - CursorAt[K]);
			Sum += Ms;
			++Count;
			R.MaxMs = std::max(R.MaxMs, Ms);
		}
		R.MeanMs = Count ? Sum / Count : 0.0;
		R.FillMs /= bNew ? 120.0 : 40.0;
		return R;
	}

	/** Outil en 3D : posé au sol sous la tête, à la largeur de l'outil, en
	 *  travers du mouvement, manche vers le joueur, levé quand on ne frotte pas. */
	/** FollowAim : sans clic, la tête survole le curseur (l'outil en 3D le suit avant de frotter). */
	void TestHover()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		Pan::CleaningTools::ToolHead Head;
		Pan::CleaningTools::ToolHeadParams Params = Pan::CleaningTools::DefaultHeadParams(ToolId::Toothbrush);
		Params.Mode = Pan::CleaningTools::HeadMode::FollowAim;
		ToolSpec Spec;
		Spec.Tool = ToolId::Toothbrush;
		Spec.WidthMm = 20;
		Spec.HeadSpeedMmPerS = 100;
		Spec.ReserveCapacityG = 1000;
		Pan::CleaningTools::ToolHeadInput In;
		In.Feet = PanTest::At(L, 0.0, 0.0);
		In.Facing = L.East;
		In.bHasAim = true;
		std::vector<Pan::CleaningTools::HeadStroke> Out;
		for (int F = 0; F < 10; ++F)
		{
			In.Aim = PanTest::At(L, 0.5 + 0.01 * F, 0.2);
			Head.Tick(In, Spec, Params, 16, Out);
		}
		const Vec3d D = Sub(Head.HeadPosition(), In.Aim);
		CHECK(Dot(D, D) < 1e-12);
		CHECK(!Head.IsWorking() && Out.empty());
		std::printf("survol : la tête suit le curseur sans clic (%s)\n", Dot(D, D) < 1e-12 ? "ok" : "ÉCHEC");
	}

	void TestToolModel()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		const Vec3d Up = L.Up;
		ToolModel TM;
		ToolModelInput In;
		In.Tool = ToolId::Toothbrush;
		In.WidthMm = 20;
		In.Up = Up;
		In.Feet = PanTest::At(L, -0.6, 0.0);
		In.bWorking = true;
		In.MaxSpeedMps = 0.4;
		// Frotte vers le nord à 30 cm/s pendant 0,5 s.
		for (int F = 0; F <= 30; ++F)
		{
			In.HeadPos = PanTest::At(L, 0.0, 0.3 * F * 0.016);
			TM.Update(In, 0.016);
		}
		const auto& P = TM.Parts();
		CHECK(P.size() == 3);
		// Poils : largeur 2 cm, en travers du mouvement (axe de largeur ≈ est-ouest), pied au sol.
		CHECK(std::fabs(P[0].HalfM.Y - 0.010) < 1e-9);
		const double Across = std::fabs(Dot(TM.WidthAxis(), L.East));
		CHECK(Across > 0.95);
		const Vec3d Foot = Sub(P[0].Center, Scale(P[0].AxisZ, P[0].HalfM.Z));
		const double FootH = Dot(Sub(Foot, In.HeadPos), Up);
		CHECK(std::fabs(FootH) < 0.002);
		// Poils couchés : le haut avance dans le sens du mouvement (nord).
		CHECK(Dot(P[0].AxisZ, L.North) > 0.1);
		const double ShearDeg = std::acos(std::min(1.0, Dot(P[0].AxisZ, Up))) * 180.0 / 3.14159265358979;
		// Manche vers le joueur (à l'ouest), relevé.
		CHECK(Dot(P[2].AxisZ, L.East) < -0.5 && Dot(P[2].AxisZ, Up) > 0.2);
		// Relâché : la tête se lève (≈ 3 cm) et les poils se redressent.
		In.bWorking = false;
		for (int F = 0; F < 30; ++F) TM.Update(In, 0.016);
		const Vec3d Foot2 = Sub(TM.Parts()[0].Center, Scale(TM.Parts()[0].AxisZ, TM.Parts()[0].HalfM.Z));
		const double Lifted = Dot(Sub(Foot2, In.HeadPos), Up);
		CHECK(Lifted > 0.025 && Lifted < 0.031);
		CHECK(Dot(TM.Parts()[0].AxisZ, Up) > 0.999);
		// Balayette : 25 cm de large.
		In.Tool = ToolId::HandBroom;
		In.WidthMm = 250;
		TM.Update(In, 0.016);
		CHECK(std::fabs(TM.Parts()[0].HalfM.Y - 0.125) < 1e-9);
		std::printf("outil en 3D : brosse de 2 cm en travers du geste, poils couchés de %.0f°, levée de %.1f cm au repos\n",
			ShearDeg, Lifted * 100.0);
	}

	void TestLatency()
	{
		struct Case { const char* Name; ToolId Tool; LengthMm W; SpeedMmPerS V; uint32_t Passes; double Mps; };
		const Case Cases[] = {
			{ "brosse à 30 cm/s", ToolId::Toothbrush, 20, 100, 4, 0.30 },
			{ "brosse balayée à 1,5 m/s", ToolId::Toothbrush, 20, 100, 4, 1.5 },
			{ "balayette à 15 cm/s", ToolId::HandBroom, 250, 200, 1, 0.15 },
		};
		for (const Case& C : Cases)
		{
			const LatencyResult Old = MeasureLatency(false, C.Tool, C.W, C.V, C.Passes, C.Mps);
			const LatencyResult New = MeasureLatency(true, C.Tool, C.W, C.V, C.Passes, C.Mps);
			std::printf("délai curseur -> creux dans la fenêtre, %s : avant %.0f ms en moyenne (%.0f au pire), après %.0f ms (%.0f au pire) ; fenêtre %.2f ms par envoi (%.2f au pire)\n",
				C.Name, Old.MeanMs, Old.MaxMs, New.MeanMs, New.MaxMs, New.FillMs, New.FillMaxMs);
			CHECK(New.MeanMs <= Old.MeanMs);
			CHECK(New.MaxMs <= 16.0);  // au plus une image
		}
	}
}

int main()
{
	TestDirection();
	TestPrediction();
	TestWindow();
	TestDust();
	TestContact();
	TestChain();
	TestFollow();
	TestFollowFullWidth();
	TestIncrementalWindow();
	TestLatency();
	TestHover();
	TestToolModel();
	if (GFailures)
	{
		std::printf("%d échec(s)\n", GFailures);
		return 1;
	}
	std::printf("ressenti du nettoyage : tout est bon\n");
	return 0;
}
