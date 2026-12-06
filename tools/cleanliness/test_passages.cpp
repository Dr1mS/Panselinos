// Pansélinos - test des passages répétés (couche entamée) du masque de propreté.
// Décision d'Adrien (6 décembre 2026) : la brosse à dents retire un quart de la
// couche par passage, avec un quart de la poussière à chaque fois ; l'aire ne
// compte qu'une fois la couche finie. Vérifie : 4 passages = 1 passage d'un
// outil entier (aire et poussière), mélange d'outils, 5e passage = 0, refus en
// zone interdite, rejeu hôte / client, instantané de tuile, mise au repos,
// sauvegarde, lecture pour le rendu, et l'empreinte du scénario (même hash avec
// g++, clang et clang en fast-math).
#include "Cleanliness/PanCleanliness.h"
#include "PanCleanlinessDetail.h"
#include "scenario.h"

#include <cinttypes>
#include <cstdio>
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

	constexpr double kApolloLat = 0.67408;
	constexpr double kApolloLon = 23.47297;

	StrokeLimits OpenLimits()
	{
		StrokeLimits L;
		L.MaxDustG = int64_t(1) << 40;
		L.MaxWidthMm = kMaxStrokeWidthMm;
		L.MaxHeadSpeedMmPerS = 1000000;
		return L;
	}

	CleanStroke Prepare(CleanStroke S, PlayerId Player, uint32_t Seq, ToolId Tool)
	{
		S.Id.Player = Player;
		S.Id.Seq = Seq;
		S.Tool = Tool;
		S.DurationMs = 1000;
		S.TimeMs = int64_t(Seq) * 16;
		return S;
	}

	CleanlinessConfig ToothbrushQuarter()
	{
		CleanlinessConfig C;
		C.QuartersPerPass[int(ToolId::Toothbrush)] = 1;
		return C;
	}

	/** Bande de brosse à dents : 20 passages de 5 cm (2 cm de large), 1 m en tout. */
	void Band(const LocalPlane& L, int64_t YMm, std::vector<CleanStroke>& Out)
	{
		for (int I = 0; I < 20; ++I)
		{
			CleanStroke S;
			PanTest::StrokeMm(L, I * 50, YMm, (I + 1) * 50, YMm, 20, S);
			Out.push_back(S);
		}
	}

	struct Totals
	{
		int64_t Cm2 = 0;
		int64_t DustG = 0;
		int AlreadyClean = 0;
	};

	Totals Run(CleanlinessAuthority& A, const std::vector<CleanStroke>& Strokes, ToolId Tool, uint32_t& Seq)
	{
		Totals T;
		for (const CleanStroke& S : Strokes)
		{
			const CleanResult R = A.ApplyStroke(Prepare(S, 1, ++Seq, Tool), OpenLimits());
			CHECK(R.IsAccepted());
			T.Cm2 += R.CleanedCm2;
			T.DustG += R.DustG;
			T.AlreadyClean += (R.Flags & CleanFlag_AlreadyClean) != 0 ? 1 : 0;
		}
		return T;
	}

	void TestFourPassesEqualOne()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		std::vector<CleanStroke> Strokes;
		for (int B = 0; B < 25; ++B) Band(L, int64_t(B) * 20, Strokes);  // 25 bandes jointives : 1 m × 0,5 m

		// Référence : un outil qui retire la couche d'un coup, même empreinte. Les
		// tuiles sont chargées d'avance : une tuile voisine chargée en cours de
		// route n'aurait pas, dans sa marge, les premiers passages.
		const std::vector<Vec3d> Focus = { PanTest::At(L, 0.5, 0.25) };
		CleanlinessAuthority Whole;
		Whole.UpdateResidency(Focus);
		uint32_t SeqW = 0;
		const Totals W = Run(Whole, Strokes, ToolId::Toothbrush, SeqW);

		CleanlinessAuthority A(ToothbrushQuarter());
		A.UpdateResidency(Focus);
		uint32_t Seq = 0;
		Totals Sum;
		for (int Pass = 1; Pass <= 4; ++Pass)
		{
			const Totals T = Run(A, Strokes, ToolId::Toothbrush, Seq);
			std::printf("brosse, passage %d : %.4f m², %" PRId64 " g, %zu texels entamés\n", Pass, double(T.Cm2) / 1e4, T.DustG, A.PartialTexelCount());
			if (Pass < 4)
			{
				// Chaque quart rapporte un quart de l'aire (décision du 6 décembre au soir).
				CHECK(T.Cm2 * 4 >= W.Cm2 - 4 && T.Cm2 * 4 <= W.Cm2 + 4);
				CHECK(T.AlreadyClean == 0);     // un passage qui entame n'est pas « déjà propre »
				CHECK(A.PartialTexelCount() > 0);
			}
			Sum.Cm2 += T.Cm2;
			Sum.DustG += T.DustG;
		}
		CHECK(Sum.Cm2 == W.Cm2);
		CHECK(Sum.DustG == W.DustG);
		CHECK(A.PartialTexelCount() == 0);
		CHECK(A.MaskHash() == Whole.MaskHash());
		CHECK(A.TeamCleanedCm2() == Whole.TeamCleanedCm2());
		std::printf("4 passages : %.4f m², %" PRId64 " g ; un outil entier : %.4f m², %" PRId64 " g\n",
			double(Sum.Cm2) / 1e4, Sum.DustG, double(W.Cm2) / 1e4, W.DustG);

		// Un 5e passage ne rapporte rien.
		const Totals Fifth = Run(A, Strokes, ToolId::Toothbrush, Seq);
		CHECK(Fifth.Cm2 == 0 && Fifth.DustG == 0);
		CHECK(size_t(Fifth.AlreadyClean) == Strokes.size());
	}

	void TestMixedTools()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		std::vector<CleanStroke> Strokes;
		for (int B = 0; B < 25; ++B) Band(L, int64_t(B) * 20, Strokes);

		CleanlinessAuthority Whole;
		uint32_t SeqW = 0;
		const Totals W = Run(Whole, Strokes, ToolId::Toothbrush, SeqW);

		// Deux passages de brosse, puis l'aspirateur (1 m de large, un seul passage) finit la couche.
		CleanlinessAuthority A(ToothbrushQuarter());
		uint32_t Seq = 0;
		Totals Sum;
		for (int Pass = 0; Pass < 2; ++Pass)
		{
			const Totals T = Run(A, Strokes, ToolId::Toothbrush, Seq);
			Sum.Cm2 += T.Cm2;
			Sum.DustG += T.DustG;
		}
		CleanStroke V;
		PanTest::StrokeMm(L, -200, 250, 1200, 250, 1000, V);  // couvre largement la zone brossée
		const CleanResult R = A.ApplyStroke(Prepare(V, 1, ++Seq, ToolId::BackpackVacuum), OpenLimits());
		CHECK(R.IsAccepted());
		CHECK(A.PartialTexelCount() == 0);

		// L'aspirateur seul sur la même empreinte : la différence est la moitié de la poussière brossée.
		CleanlinessAuthority Ref;
		uint32_t SeqR = 0;
		const CleanResult RR = Ref.ApplyStroke(Prepare(V, 1, ++SeqR, ToolId::BackpackVacuum), OpenLimits());
		// Chaque quart rapporte sa part : la brosse a déjà compté la moitié de son aire.
		CHECK(Sum.Cm2 + R.CleanedCm2 >= RR.CleanedCm2 - 1 && Sum.Cm2 + R.CleanedCm2 <= RR.CleanedCm2 + 1);
		CHECK(R.CleanedCm2 >= RR.CleanedCm2 - W.Cm2 / 2 - 1 && R.CleanedCm2 <= RR.CleanedCm2 - W.Cm2 / 2 + 1);
		const int64_t Expected = RR.DustG - W.DustG / 2;
		std::printf("mélange : brosse ×2 = %" PRId64 " g, aspirateur = %" PRId64 " g (seul : %" PRId64 " g)\n", Sum.DustG, R.DustG, RR.DustG);
		CHECK(Sum.DustG + R.DustG >= RR.DustG - 1 && Sum.DustG + R.DustG <= RR.DustG + 1);
		CHECK(R.DustG >= Expected - 1 && R.DustG <= Expected + 1);
		CHECK(A.MaskHash() == Ref.MaskHash());
	}

	void TestForbiddenZone()
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		CleanlinessAuthority A(ToothbrushQuarter());
		ForbiddenZone Z;
		Z.Zone = 7;
		Z.Shape = ZoneShape::Circle;
		Z.Center = PanTest::At(L, 0.5, 0.0);
		Z.RadiusM = 2.0;
		A.SetForbiddenZones({ Z });
		CleanStroke S;
		PanTest::StrokeMm(L, 0, 0, 1000, 0, 20, S);
		const CleanResult R = A.ApplyStroke(Prepare(S, 1, 1, ToolId::Toothbrush), OpenLimits());
		CHECK(R.Refusal == CleanRefusal::ForbiddenZone);
		CHECK(A.PartialTexelCount() == 0);
	}

	/** Scénario de référence : passages croisés de brosse (quart) et de balayette (entier). */
	void Scenario(CleanlinessAuthority& A, std::vector<ReplicatedStroke>* Log)
	{
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		PanGround::PanRng Rng(20261206);
		uint32_t Seq = 0;
		for (int I = 0; I < 600; ++I)
		{
			CleanStroke S;
			const bool bBroom = (I % 7) == 3;
			const double CX = double(PanTest::RandRange(Rng, 0, 3000)) / 1000.0;
			const double CY = double(PanTest::RandRange(Rng, 0, 3000)) / 1000.0;
			PanTest::RandomStroke(Rng, L, CX, CY, PanTest::RandRange(Rng, 20, 300), bBroom ? 250 : 20, S);
			const ToolId Tool = bBroom ? ToolId::HandBroom : ToolId::Toothbrush;
			S = Prepare(S, 1 + uint32_t(I % 2), ++Seq, Tool);
			const CleanResult R = A.ApplyStroke(S, OpenLimits());
			if (Log && R.IsAccepted())
			{
				ReplicatedStroke RS;
				RS.HostOrder = Log->size() + 1;
				RS.Stroke = S;
				RS.Limits = OpenLimits();
				Log->push_back(RS);
			}
		}
	}

	uint64_t TestReplayAndSnapshots()
	{
		CleanlinessAuthority Host(ToothbrushQuarter());
		std::vector<ReplicatedStroke> Log;
		Scenario(Host, &Log);
		std::printf("scénario : %zu passages acceptés, %.4f m², %zu texels entamés\n", Log.size(), double(Host.TeamCleanedCm2()) / 1e4, Host.PartialTexelCount());
		CHECK(Host.PartialTexelCount() > 0);

		// Client : mêmes passages, dans l'ordre de l'hôte, sur une copie qui a les tuiles.
		CleanlinessConfig CC = ToothbrushQuarter();
		CC.bAuthority = false;
		CleanlinessAuthority Client(CC);
		std::vector<MaskTileId> Tiles;
		Host.TilesNear(PanTest::At(PanTest::MakePlane(kApolloLat, kApolloLon, 0.0), 1.5, 1.5), 50.0, Tiles);
		for (const MaskTileId T : Tiles) Client.LoadTile(T);
		for (const ReplicatedStroke& RS : Log) CHECK(Client.ApplyStroke(RS.Stroke, RS.Limits).IsAccepted());
		CHECK(Client.MaskHash() == Host.MaskHash());
		std::printf("rejeu : masque hôte %016" PRIx64 ", client %016" PRIx64 "\n", Host.MaskHash(), Client.MaskHash());

		// Instantané de tuile (joueur qui arrive) : mêmes octets, couche entamée comprise.
		CleanlinessAuthority Late(CC);
		size_t WithPartial = 0;
		for (const MaskTileId T : Tiles)
		{
			std::vector<uint8_t> Blob;
			CHECK(Host.ExportTile(T, Blob));
			CHECK(Late.ImportTile(Blob));
			CHECK(Late.TileHash(T) == Host.TileHash(T));
			WithPartial += (Blob.size() > 21 && Blob[4] == 2) ? size_t(1) : size_t(0);
		}
		CHECK(WithPartial > 0);
		CHECK(Late.MaskHash() == Host.MaskHash());

		// Sauvegarde : rechargée, même état.
		std::vector<uint8_t> Save;
		Host.SaveState(Save);
		CleanlinessAuthority Loaded(ToothbrushQuarter());
		CHECK(Loaded.LoadState(Save));
		std::vector<uint8_t> Save2;
		Loaded.SaveState(Save2);
		CHECK(Save2 == Save);
		const std::vector<Vec3d> Here = { PanTest::At(PanTest::MakePlane(kApolloLat, kApolloLon, 0.0), 1.5, 1.5) };
		Loaded.UpdateResidency(Here);
		Host.UpdateResidency(Here);
		CHECK(Loaded.MaskHash() == Host.MaskHash());
		CHECK(Loaded.PartialTexelCount() == Host.PartialTexelCount());

		// Mise au repos (joueur parti à 1 km) puis retour : rien de perdu.
		const uint64_t Before = Host.MaskHash();
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		Host.UpdateResidency({ PanTest::At(L, 1000.0, 0.0) });
		Host.UpdateResidency({ PanTest::At(L, 1.5, 1.5) });
		CHECK(Host.MaskHash() == Before);
		CHECK(Host.PartialTexelCount() > 0);

		// Lecture pour le rendu.
		size_t Shallow = 0, Deep = 0;
		for (const MaskTileId T : Tiles)
		{
			std::vector<uint8_t> Cov(size_t(kTexelsPerSide) * kTexelsPerSide);
			std::vector<uint8_t> Rem(Cov.size() * 2);
			CHECK(Host.CopyTexels(T, 0, 0, kTexelsPerSide, kTexelsPerSide, Cov.data()));
			CHECK(Host.CopyRemovalTexels(T, 0, 0, kTexelsPerSide, kTexelsPerSide, Rem.data()));
			for (size_t I = 0; I < Cov.size(); ++I)
			{
				CHECK(Rem[2 * I] >= Cov[I]);
				if (Rem[2 * I] > 0 && Rem[2 * I + 1] < 255) ++Shallow;
				if (Rem[2 * I + 1] == 255) ++Deep;
				if (Rem[2 * I] == 0) CHECK(Rem[2 * I + 1] == 0);
			}
		}
		std::printf("rendu : %zu texels entamés, %zu à la couche entière\n", Shallow, Deep);
		CHECK(Shallow > 0 && Deep > 0);
		return Host.StateHash();
	}

	void TestWholeLayerUnchanged()
	{
		// Sans couche entamée, la lecture pour le rendu reprend CopyTexels.
		const LocalPlane L = PanTest::MakePlane(kApolloLat, kApolloLon, 0.0);
		CleanlinessAuthority A;
		CleanStroke S;
		PanTest::StrokeMm(L, 0, 0, 1000, 0, 250, S);
		CHECK(A.ApplyStroke(Prepare(S, 1, 1, ToolId::HandBroom), OpenLimits()).IsAccepted());
		std::vector<MaskTileId> Tiles;
		A.TilesNear(PanTest::At(L, 0.5, 0.0), 5.0, Tiles);
		for (const MaskTileId T : Tiles)
		{
			std::vector<uint8_t> Cov(size_t(kTexelsPerSide) * kTexelsPerSide);
			std::vector<uint8_t> Rem(Cov.size() * 2);
			A.CopyTexels(T, 0, 0, kTexelsPerSide, kTexelsPerSide, Cov.data());
			A.CopyRemovalTexels(T, 0, 0, kTexelsPerSide, kTexelsPerSide, Rem.data());
			bool bSame = true;
			for (size_t I = 0; I < Cov.size(); ++I) bSame = bSame && Rem[2 * I] == Cov[I] && Rem[2 * I + 1] == (Cov[I] ? 255 : 0);
			CHECK(bSame);
			std::vector<uint8_t> Blob;
			A.ExportTile(T, Blob);
			CHECK(Blob.size() > 4 && Blob[4] == 1);  // instantané de version 1
		}
	}
}

int main()
{
	TestFourPassesEqualOne();
	TestMixedTools();
	TestForbiddenZone();
	TestWholeLayerUnchanged();
	const uint64_t H1 = TestReplayAndSnapshots();
	CleanlinessAuthority Again(ToothbrushQuarter());
	Scenario(Again, nullptr);
	CHECK(Again.StateHash() == H1);
	std::printf("EMPREINTE passages=%016" PRIx64 "\n", H1);
	if (GFailures) std::printf("%d échec(s)\n", GFailures);
	else std::printf("passages répétés : tout est bon\n");
	return GFailures ? 1 : 0;
}
