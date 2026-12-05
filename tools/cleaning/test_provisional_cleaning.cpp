// Test hors moteur du nettoyage PROVISOIRE (PanProvisionalCleaning) : déterminisme, doublons,
// limites, repasser sur du propre. Compilation (MSVC, depuis la racine du dépôt) :
//   cl /nologo /O2 /EHsc /std:c++17 /utf-8 /I PanselinosPOC/Source/PanselinosPOC/Public ^
//      /I PanselinosPOC/Source/PanselinosPOC/Private tools/cleaning/test_provisional_cleaning.cpp ^
//      PanselinosPOC/Source/PanselinosPOC/Private/Cleaning/PanProvisionalCleaning.cpp ^
//      PanselinosPOC/Source/PanselinosPOC/Private/Contracts/PanContractsGeometry.cpp ^
//      PanselinosPOC/Source/PanselinosPOC/Private/GroundPatch/*.cpp
#include "Cleaning/PanProvisionalCleaning.h"

#include <cstdio>

using namespace Pan::Contracts;
using Pan::Provisional::FCleaning;

static int Failures = 0;
static void Check(bool Ok, const char* What)
{
	std::printf("%s %s\n", Ok ? "OK    " : "ECHEC ", What);
	if (!Ok) { ++Failures; }
}

int main()
{
	const Vec3d Site = FromLatLonHeight(0.67416, 23.47314, -1927.0);
	Vec3d E, N, U;
	LocalFrameAt(Site, E, N, U);
	auto At = [&](double Ex, double Ny) { return Vec3d{ Site.X + E.X * Ex + N.X * Ny, Site.Y + E.Y * Ex + N.Y * Ny, Site.Z + E.Z * Ex + N.Z * Ny }; };
	StrokeLimits Limits{ 20000, 600, 500 };

	FCleaning A, B;
	uint32_t Seq = 0;
	AreaCm2 Total = 0;
	for (int I = 0; I < 200; ++I)
	{
		CleanStroke S;
		S.Id = { 7, ++Seq };
		S.Tool = ToolId::PushBroom;
		S.From = At(I * 0.05, 0.0);
		S.To = At((I + 1) * 0.05, 0.0);
		S.Up = U;
		S.WidthMm = 600;
		S.DurationMs = 100;
		const CleanResult Ra = A.ApplyStroke(S, Limits);
		const CleanResult Rb = B.ApplyStroke(S, Limits);
		Total += Ra.CleanedCm2;
		if (Ra.CleanedCm2 != Rb.CleanedCm2 || Ra.Refusal != Rb.Refusal) { Check(false, "résultats identiques sur deux copies"); break; }
	}
	Check(A.StateHash() == B.StateHash(), "même empreinte d'état sur deux copies");
	// Bande de 10 m × 60 cm (+ bouts arrondis) : ~6,3 m².
	std::printf("       aire nettoyée %.3f m² (attendu ~6,3)\n", Total / 1e4);
	Check(Total > 55000 && Total < 70000, "aire d'une bande de 10 m × 60 cm");

	CleanStroke Again;
	Again.Id = { 7, ++Seq };
	Again.Tool = ToolId::PushBroom;
	Again.From = At(1.0, 0.0);
	Again.To = At(1.05, 0.0);
	Again.Up = U;
	Again.WidthMm = 600;
	Again.DurationMs = 100;
	const CleanResult R2 = A.ApplyStroke(Again, Limits);
	Check(R2.IsAccepted() && R2.CleanedCm2 == 0 && (R2.Flags & CleanFlag_AlreadyClean), "repasser sur du propre rapporte 0");
	Check(A.ApplyStroke(Again, Limits).Refusal == CleanRefusal::Duplicate, "doublon refusé");

	CleanStroke Fast = Again;
	Fast.Id = { 7, ++Seq };
	Fast.To = At(3.0, 0.0);
	Check(A.ApplyStroke(Fast, Limits).Refusal == CleanRefusal::TooFast, "trop rapide refusé");
	CleanStroke Wide = Again;
	Wide.Id = { 7, ++Seq };
	Wide.WidthMm = 900;
	Check(A.ApplyStroke(Wide, Limits).Refusal == CleanRefusal::TooWide, "trop large refusé");

	StrokeLimits Small{ 10, 600, 500 };
	CleanStroke Fresh = Again;
	Fresh.Id = { 7, ++Seq };
	Fresh.From = At(0.0, 5.0);
	Fresh.To = At(0.05, 5.0);
	const CleanResult R3 = A.ApplyStroke(Fresh, Small);
	Check(R3.IsAccepted() && R3.DustG <= 10 && (R3.Flags & CleanFlag_ClippedByReserve), "réserve presque pleine : passage rogné");

	std::vector<uint8_t> Blob;
	std::vector<MaskTileId> Tiles;
	A.TilesNear(Site, 50.0, Tiles);
	FCleaning C;
	for (MaskTileId T : Tiles) { A.ExportTile(T, Blob); C.ImportTile(Blob); }
	std::vector<MaskTileId> CTiles;
	C.TilesNear(Site, 1e9, CTiles);
	std::vector<MaskTileId> ATiles;
	A.TilesNear(Site, 1e9, ATiles);
	std::printf("       tuiles : %zu exportées, %zu chez A, %zu chez C\n", Tiles.size(), ATiles.size(), CTiles.size());
	Check(C.StateHash() == A.StateHash(), "instantanés de tuiles : même état après import");
	Check(A.MaskAt(At(2.0, 0.0)) == 255 && A.MaskAt(At(2.0, 1.0)) == 0, "lecture du masque");
	std::printf("%s\n", Failures ? "ECHEC" : "OK");
	return Failures ? 1 : 0;
}
