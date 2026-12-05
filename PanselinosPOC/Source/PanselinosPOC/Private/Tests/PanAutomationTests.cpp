// Pansélinos - tests d'automatisation du module (gate J0 : un test unitaire et un test sans rendu).
// Lancement : UnrealEditor-Cmd <projet> -ExecCmds="Automation RunTests Panselinos.;Quit" -nullrhi
// (tools/ci/pc/build_pc.ps1, étape « tests »).
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Cleanliness/PanCleanliness.h"
#include "Contracts/PanContracts.h"

#include <cmath>
#include <vector>

namespace
{
	using namespace Pan::Contracts;

	/** Bande de passages de balai-brosse vers l'est, à partir d'un point du sol. */
	std::vector<CleanStroke> MakeStrip(const Vec3d& Start, PlayerId Player, int32 Count)
	{
		Vec3d E, N, U;
		LocalFrameAt(Start, E, N, U);
		std::vector<CleanStroke> Out;
		for (int32 I = 0; I < Count; ++I)
		{
			CleanStroke S;
			S.Id = { Player, uint32_t(I + 1) };
			S.Tool = ToolId::PushBroom;
			S.From = { Start.X + E.X * 0.04 * I, Start.Y + E.Y * 0.04 * I, Start.Z + E.Z * 0.04 * I };
			S.To = { Start.X + E.X * 0.04 * (I + 1), Start.Y + E.Y * 0.04 * (I + 1), Start.Z + E.Z * 0.04 * (I + 1) };
			S.Up = U;
			S.WidthMm = 600;
			S.DurationMs = 100;
			Out.push_back(S);
		}
		return Out;
	}
}

// Test unitaire : repère lune-fixe (aller-retour latitude / longitude / hauteur au site d'Apollo 11).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPanContractsGeometryTest, "Panselinos.Unit.ContractsGeometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPanContractsGeometryTest::RunTest(const FString& Parameters)
{
	const Vec3d P = FromLatLonHeight(0.67416, 23.47314, -1927.0);
	double Lat = 0, Lon = 0, H = 0;
	ToLatLonHeight(P, Lat, Lon, H);
	TestTrue(TEXT("latitude"), std::fabs(Lat - 0.67416) < 1e-9);
	TestTrue(TEXT("longitude"), std::fabs(Lon - 23.47314) < 1e-9);
	TestTrue(TEXT("hauteur (mm)"), std::fabs(H + 1927.0) < 1e-3);
	Vec3d E, N, U;
	LocalFrameAt(P, E, N, U);
	const double Dot = E.X * N.X + E.Y * N.Y + E.Z * N.Z;
	TestTrue(TEXT("repère local orthogonal"), std::fabs(Dot) < 1e-12);
	return true;
}

// Test sans rendu : la coop rejoue les passages de l'hôte sur la copie d'un client (lot E0-1) et
// obtient les mêmes octets de masque, y compris pour un client arrivé en cours de partie (instantané).
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPanCleanlinessReplayTest, "Panselinos.Headless.CleanlinessReplay",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter)

bool FPanCleanlinessReplayTest::RunTest(const FString& Parameters)
{
	using Pan::Cleanliness::CleanlinessAuthority;
	using Pan::Cleanliness::CleanlinessConfig;
	const Vec3d Start = FromLatLonHeight(0.67416, 23.47314 + 0.0033, 594.0); // ~100 m à l'est du module
	const StrokeLimits Limits{ 20000, 600, 500 };

	CleanlinessConfig HostCfg;
	HostCfg.bAuthority = true;
	CleanlinessConfig ClientCfg;
	ClientCfg.bAuthority = false;
	CleanlinessAuthority Host(HostCfg), Client(ClientCfg), Late(ClientCfg);
	Host.UpdateResidency({ Start });
	Client.UpdateResidency({ Start });

	AreaCm2 Cleaned = 0;
	int32 Refused = 0;
	for (const CleanStroke& S : MakeStrip(Start, 1, 250))
	{
		const CleanResult R = Host.ApplyStroke(S, Limits);
		if (!R.IsAccepted()) { ++Refused; continue; }
		Cleaned += R.CleanedCm2;
		if (!Client.ApplyStroke(S, Limits).IsAccepted()) { ++Refused; }
	}
	TestEqual(TEXT("passages refusés"), Refused, 0);
	// 10 m × 60 cm, plus les bouts arrondis : ~6,3 m².
	TestTrue(TEXT("aire d'une bande de 10 m"), Cleaned > 55000 && Cleaned < 70000);
	TestEqual(TEXT("masque identique hôte / client"), Client.MaskHash(), Host.MaskHash());

	// Arrivée en cours de partie : instantané des tuiles de l'hôte.
	std::vector<MaskTileId> Tiles;
	Host.TilesNear(Start, 200.0, Tiles);
	std::vector<uint8_t> Blob;
	for (const MaskTileId Tile : Tiles)
	{
		if (Host.ExportTile(Tile, Blob)) { Late.ImportTile(Blob); }
	}
	bool bSame = true;
	for (const MaskTileId Tile : Tiles)
	{
		bSame &= Late.TileHash(Tile) == Host.TileHash(Tile);
	}
	TestTrue(TEXT("instantané : mêmes tuiles chez le nouveau client"), bSame && !Tiles.empty());
	return true;
}

#endif
