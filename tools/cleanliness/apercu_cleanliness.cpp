// Pansélinos - aperçu du masque de propreté (lot E0-1)
// Dessine les traces des 4 outils de l'ère 0 sur le sol d'Apollo 11, autour
// d'une zone interdite, puis écrit en PGM (texels lus par CopyTexels, comme le
// rendu E0-2) les tuiles touchées, assemblées sur une image de 2 × 2 tuiles.
//   apercu_cleanliness <sortie.pgm>
#include "Cleanliness/PanCleanliness.h"
#include "scenario.h"

#include <cstdio>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::Cleanliness;

int main(int Argc, char** Argv)
{
	const char* OutPath = Argc > 1 ? Argv[1] : "apercu_masque.pgm";
	CleanlinessAuthority A;
	const PanTest::LocalPlane L = PanTest::MakePlane(0.67408, 23.47297, -1900.0);

	ForbiddenZone Z;
	Z.Zone = KeyToId("apercu_zone");
	Z.Shape = ZoneShape::Circle;
	Z.Center = PanTest::At(L, 4.0, 2.0);
	Z.RadiusM = 1.5;
	A.SetForbiddenZones({ Z });

	StrokeLimits Lim;
	Lim.MaxDustG = int64_t(1) << 40;
	Lim.MaxWidthMm = kMaxStrokeWidthMm;
	Lim.MaxHeadSpeedMmPerS = 1000000;
	uint32_t Seq = 0;
	auto Sweep = [&](double X0, double Y0, double X1, double Y1, ToolId Tool, int Steps) {
		const LengthMm W = kGddEra0Tools[int(Tool) - 1].WidthMm;
		for (int I = 0; I < Steps; ++I)
		{
			const double T0 = double(I) / double(Steps);
			const double T1 = double(I + 1) / double(Steps);
			CleanStroke S;
			S.From = PanTest::At(L, X0 + (X1 - X0) * T0, Y0 + (Y1 - Y0) * T0);
			S.To = PanTest::At(L, X0 + (X1 - X0) * T1, Y0 + (Y1 - Y0) * T1);
			S.Up = L.Up;
			S.WidthMm = W;
			S.Tool = Tool;
			S.DurationMs = 100;
			S.Id.Player = 1;
			S.Id.Seq = ++Seq;
			A.ApplyStroke(S, Lim);
		}
	};
	// Brosse à dents : une spirale de petits passages.
	for (int I = 0; I < 400; ++I)
	{
		const double R0 = 0.2 + 0.004 * double(I);
		const double R1 = 0.2 + 0.004 * double(I + 1);
		double S0 = 0.0, C0 = 0.0, S1 = 0.0, C1 = 0.0;
		PanGround::DetMath::SinCos(0.08 * double(I), S0, C0);
		PanGround::DetMath::SinCos(0.08 * double(I + 1), S1, C1);
		Sweep(-6.0 + R0 * C0, 6.0 + R0 * S0, -6.0 + R1 * C1, 6.0 + R1 * S1, ToolId::Toothbrush, 1);
	}
	// Balayette : allers-retours.
	for (int Lane = 0; Lane < 6; ++Lane) Sweep(-9.0, -2.0 - 0.25 * Lane, -2.0, -2.0 - 0.25 * Lane, ToolId::HandBroom, 30);
	// Balai-brosse : en diagonale, à travers la zone interdite.
	Sweep(-1.0, -1.0, 9.0, 5.0, ToolId::PushBroom, 60);
	// Aspirateur dorsal : un virage.
	for (int I = 0; I < 60; ++I)
	{
		double S0 = 0.0, C0 = 0.0, S1 = 0.0, C1 = 0.0;
		PanGround::DetMath::SinCos(-1.5 + 0.05 * double(I), S0, C0);
		PanGround::DetMath::SinCos(-1.5 + 0.05 * double(I + 1), S1, C1);
		Sweep(5.0 + 7.0 * C0, -6.0 + 7.0 * S0, 5.0 + 7.0 * C1, -6.0 + 7.0 * S1, ToolId::BackpackVacuum, 1);
	}

	// Image : 30,72 m × 30,72 m centrés sur l'origine, échantillonnés dans les tuiles chargées.
	const int Size = 768;
	const double PixM = 30.72 / double(Size);
	std::vector<uint8_t> Img(size_t(Size) * size_t(Size), uint8_t(0));
	std::vector<MaskTileId> Tiles;
	A.TilesNear(L.Origin, 40.0, Tiles);
	for (int Y = 0; Y < Size; ++Y)
	{
		for (int X = 0; X < Size; ++X)
		{
			const Vec3d P = PanTest::At(L, (double(X) + 0.5) * PixM - 15.36, 15.36 - (double(Y) + 0.5) * PixM);
			const MaskTileId Id = CleanlinessAuthority::TileIdAt(P);
			MaskTileFrame F;
			double TX = 0.0, TY = 0.0;
			if (!A.GetTileFrame(Id, F) || !CleanlinessAuthority::WorldToTexel(F, P, TX, TY)) continue;
			if (TX < 0.0 || TY < 0.0 || TX >= double(kTexelsPerSide) || TY >= double(kTexelsPerSide)) continue;
			uint8_t V = 0;
			A.CopyTexels(Id, uint32_t(TX), uint32_t(TY), 1, 1, &V);
			// Sol sale clair, sol nettoyé plus sombre (CleanDarken = 0,35 du régolithe), bords de tuile marqués.
			const double Shade = 200.0 * (1.0 - 0.35 * double(V) / 255.0);
			const bool bEdge = (Id != CleanlinessAuthority::TileIdAt(PanTest::At(L, (double(X) + 1.5) * PixM - 15.36, 15.36 - (double(Y) + 0.5) * PixM)))
				|| (Id != CleanlinessAuthority::TileIdAt(PanTest::At(L, (double(X) + 0.5) * PixM - 15.36, 15.36 - (double(Y) + 1.5) * PixM)));
			Img[size_t(Y) * size_t(Size) + size_t(X)] = bEdge ? uint8_t(90) : static_cast<uint8_t>(Shade);
		}
	}
	FILE* F = std::fopen(OutPath, "wb");
	if (!F) return 1;
	std::fprintf(F, "P5\n%d %d\n255\n", Size, Size);
	std::fwrite(Img.data(), 1, Img.size(), F);
	std::fclose(F);
	std::printf("%s : %.2f m² nettoyés, %zu tuiles autour\n", OutPath, double(A.TeamCleanedCm2()) / 1e4, Tiles.size());
	return 0;
}
