// Pansélinos - tests du lot E0-13 (menu de test, Proposition) : cœur sans réseau.
// Paquets, bornes, achats et fonds par l'économie (E0-4), réserves (E0-3),
// sol à neuf (E0-1), Soleil, points de téléportation, modèle du menu.
#include <cstdlib>
#include "DevMenu/PanDevMenuCore.h"
#include "DevMenu/PanDevMenuModel.h"

#include "CleaningTools/PanPlayerTools.h"
#include "CleaningTools/PanToolBalance.h"
#include "Cleanliness/PanCleanliness.h"
#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanEconomyCatalog.h"

#include "coop_scenario.h"

#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using namespace Pan::Contracts;
using namespace Pan::DevMenu;

namespace
{
	int GFailures = 0;
	int GChecks = 0;

	void Check(bool bOk, const char* What)
	{
		++GChecks;
		if (!bOk)
		{
			++GFailures;
			std::printf("ECHEC : %s\n", What);
		}
	}

	bool Near(double A, double B, double Tol) { return std::fabs(A - B) <= Tol; }

	std::string ReadFile(const char* Path)
	{
		std::ifstream F(Path, std::ios::binary);
		std::stringstream S;
		S << F.rdbuf();
		return S.str();
	}

	struct Data
	{
		Pan::CleaningTools::ToolBalance Tools;
		Pan::Economy::EconomyCatalog Catalog;
		bool bOk = false;
		Data()
		{
			const std::string Text = ReadFile(PAN_BALANCE_DATA);
			std::string Error;
			std::vector<std::string> Errors;
			bOk = Pan::CleaningTools::LoadToolBalanceJson(Text, Tools, Error) && Pan::Economy::LoadCatalogFromJson(Text, Catalog, Errors);
		}
	};

	MatrixNodeId NodeByKey(const Pan::Economy::EconomyCatalog& C, const char* Key)
	{
		for (const auto& N : C.Nodes)
		{
			if (N.Key == Key) return N.Id;
		}
		return 0;
	}

	void TestWire()
	{
		for (int K = 1; K < kNumCommandKinds; ++K)
		{
			Command C;
			C.Kind = static_cast<CommandKind>(K);
			C.A = -123456789012345LL + K;
			C.B = 1500;
			C.C = INT64_MIN + K;
			C.Where = Vec3d{ kMoonRadiusM, -0.5, 1.0e-9 };
			const std::vector<uint8_t> Bytes = EncodeCommand(C);
			Command D;
			Check(DecodeCommand(Bytes.data(), Bytes.size(), D), "commande relue");
			Check(D.Kind == C.Kind && D.A == C.A && D.B == C.B && D.C == C.C, "commande : entiers identiques");
			Check(D.Where.X == C.Where.X && D.Where.Y == C.Where.Y && D.Where.Z == C.Where.Z, "commande : position identique au bit près");
			for (size_t Cut = 0; Cut < Bytes.size(); ++Cut)
			{
				Command E;
				if (DecodeCommand(Bytes.data(), Cut, E)) { Check(false, "commande tronquée refusée"); break; }
			}
			std::vector<uint8_t> Longer = Bytes;
			Longer.push_back(0);
			Check(!DecodeCommand(Longer.data(), Longer.size(), D), "octet en trop refusé");
		}
		std::vector<uint8_t> Bad = EncodeCommand(Command{ CommandKind::GrantCredits, 10, 0, 0, {} });
		Bad[0] = kWireVersion + 1;
		Command D;
		Check(!DecodeCommand(Bad.data(), Bad.size(), D), "autre version refusée");
		Bad = EncodeCommand(Command{ CommandKind::GrantCredits, 10, 0, 0, {} });
		Bad[1] = 200;
		Check(!DecodeCommand(Bad.data(), Bad.size(), D), "nature inconnue refusée");

		Result R;
		R.Kind = CommandKind::BuyAll;
		R.Status = ResultStatus::Partial;
		R.Count = 14;
		R.Message = "14 achat(s) dans la Matrice : « é », 1\xC2\xA0" "000.";
		const std::vector<uint8_t> RB = EncodeResult(R);
		Result S;
		Check(DecodeResult(RB.data(), RB.size(), S), "résultat relu");
		Check(S.Kind == R.Kind && S.Status == R.Status && S.Count == R.Count && S.Message == R.Message, "résultat identique");
		Check(!DecodeResult(RB.data(), RB.size() - 1, S), "résultat tronqué refusé");
	}

	void TestValidate()
	{
		std::string Why;
		Check(ValidateCommand(Command{ CommandKind::GrantCredits, 1, 0, 0, {} }, Why), "1 Crédit accepté");
		Check(!ValidateCommand(Command{ CommandKind::GrantCredits, 0, 0, 0, {} }, Why), "0 Crédit refusé");
		Check(!ValidateCommand(Command{ CommandKind::GrantCredits, kMaxGrant + 1, 0, 0, {} }, Why), "trop de Crédits refusé");
		Check(!ValidateCommand(Command{ CommandKind::UnlockTool, 5, 0, 0, {} }, Why), "outil 5 refusé");
		Check(!ValidateCommand(Command{ CommandKind::SetToolOverride, 4, 40000, 8000, {} }, Why), "40 m de large refusé");
		Check(ValidateCommand(Command{ CommandKind::SetToolOverride, 4, 0, 0, {} }, Why), "retrait de l'aperçu accepté");
		Check(!ValidateCommand(Command{ CommandKind::ResetMaskNear, 10, 0, 0, Vec3d{ 1.0, 2.0, 3.0 } }, Why), "point au centre de la Lune refusé");
		Check(!ValidateCommand(Command{ CommandKind::ResetMaskNear, 500, 0, 0, CoopScenario::Ground(0, 0) }, Why), "rayon de 500 m refusé");
		Check(ValidateCommand(Command{ CommandKind::ResetMaskNear, 10, 0, 0, CoopScenario::Ground(0, 0) }, Why), "10 m au sol accepté");
		Check(!ValidateCommand(Command{ CommandKind::BuyAll, 2, 0, 0, {} }, Why), "BuyAll 2 refusé");
	}

	void TestOverrides(const Data& D)
	{
		for (const ToolPreset& P : kToolPresets)
		{
			Pan::CleaningTools::ToolCatalog Cat(D.Tools);
			Cat.SetUnlocked(P.Carrier, true);
			ApplyOverrides(Cat, { ToolOverride{ P.Carrier, P.WidthMm, P.HeadSpeedMmPerS } });
			const ToolSpec S = Cat.Effective(P.Carrier);
			// À un millième de la base près : le multiplicateur est en millièmes, et la
			// tête de base (3,5 m/s depuis le 15 décembre 2026) ne divise pas tous les aperçus.
			const ToolSpec& B0 = D.Tools.Base(P.Carrier);
			Check(std::abs(int64_t(S.WidthMm) - int64_t(P.WidthMm)) <= (int64_t(B0.WidthMm) + 999) / 1000
				&& std::abs(int64_t(S.HeadSpeedMmPerS) - int64_t(P.HeadSpeedMmPerS)) <= (int64_t(B0.HeadSpeedMmPerS) + 999) / 1000, "aperçu : largeur et vitesse au millième près");
			Check(S.ReserveCapacityG == D.Tools.Base(P.Carrier).ReserveCapacityG, "aperçu : réserve inchangée");
		}
		const ToolSpec Base = D.Tools.Base(ToolId::BackpackVacuum);
		const ToolModifiers M = ModifiersFor(Base, 1500, 2000, 2000);
		Check(M.Width == Permil((1500 * 1000 + Base.WidthMm / 2) / Base.WidthMm) && M.HeadSpeed == Permil((2000 * 1000 + Base.HeadSpeedMmPerS / 2) / Base.HeadSpeedMmPerS) && M.ReserveCapacity == 2000, "multiplicateurs de l'autolaveuse");
		// Débit du GDD §3.4.1 : 3 m²/s.
		Check(int64_t(kToolPresets[0].WidthMm) * kToolPresets[0].HeadSpeedMmPerS == 3000000, "autolaveuse : 3 m²/s");
		Check(int64_t(kToolPresets[1].WidthMm) * kToolPresets[1].HeadSpeedMmPerS == 12000000, "rover-balayeur : 12 m²/s");
	}

	void TestEconomy(const Data& D)
	{
		Pan::Economy::EconomyAuthority Eco(D.Catalog);
		HostCores Cores;
		Cores.Economy = &Eco;
		Cores.HeritageObjects = { KeyToId("objet_a"), KeyToId("objet_b") };
		Eco.SetHeritageObjects(Cores.HeritageObjects);
		DevHost Host(Cores);
		GameTimeMs Now = 1000;

		Result R = Host.Execute(Command{ CommandKind::GrantCredits, 10000, 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Ok && Eco.GetWallet().Balances[Currency::Credits] >= 10000, "+10 000 Crédits");
		Check(Eco.GetLedger().size() == 1 && Eco.GetLedger()[0].Request.Kind == TxKind::Sale, "les Crédits sont une vente au registre");
		R = Host.Execute(Command{ CommandKind::GrantCertification, 100, 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Ok && Eco.GetWallet().Balances[Currency::Certification] == 100, "+100 Points");
		R = Host.Execute(Command{ CommandKind::GrantHeritage, 3, 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Partial && Eco.GetWallet().Balances[Currency::Heritage] == 2, "2 Dossiers puis plus d'objet");
		Check(Eco.IsObjectScanned(KeyToId("objet_a")) && Eco.IsObjectScanned(KeyToId("objet_b")), "objets réels scannés");

		// Autolaveuse : prérequis (balayette, balai, aspirateur) et fonds complétés.
		const MatrixNodeId Scrubber = NodeByKey(D.Catalog, "autolaveuse");
		Check(Scrubber != 0, "nœud autolaveuse présent");
		R = Host.Execute(Command{ CommandKind::BuyNode, int64_t(Scrubber), 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Ok && R.Count >= 4, "autolaveuse achetée avec ses prérequis");
		Check(Eco.IsMachineUnlocked(MachineId::RideOnScrubber), "machine débloquée");
		Check(Eco.IsToolUnlocked(ToolId::BackpackVacuum) && Eco.IsToolUnlocked(ToolId::PushBroom), "outils en chemin débloqués");
		R = Host.Execute(Command{ CommandKind::BuyNode, int64_t(Scrubber), 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Ok && R.Message == "Déjà acheté.", "rachat sans effet");
		R = Host.Execute(Command{ CommandKind::BuyNode, int64_t(KeyToId("n_existe_pas")), 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Refused, "nœud inconnu refusé");

		// Le registre se rejoue sur une économie neuve : même état (achats légitimes).
		Pan::Economy::EconomyAuthority Replay(D.Catalog);
		Replay.SetHeritageObjects(Cores.HeritageObjects);
		std::string Error;
		Check(Pan::Economy::EconomyAuthority::ReplayLedger(D.Catalog, Eco.GetLedger(), Replay, Error), "registre rejouable");
		Check(Replay.StateHash() == Eco.StateHash(), "même empreinte après rejeu");

		// Matrice complète sans l'autolaveuse, sur une partie neuve.
		Pan::Economy::EconomyAuthority Eco2(D.Catalog);
		HostCores C2;
		C2.Economy = &Eco2;
		DevHost Host2(C2);
		R = Host2.Execute(Command{ CommandKind::BuyAll, 0, 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Ok, "Matrice sans l'autolaveuse");
		Check(!Eco2.IsMachineUnlocked(MachineId::RideOnScrubber), "autolaveuse pas achetée");
		size_t Owned = 0;
		for (const auto& N : D.Catalog.Nodes) Owned += Eco2.IsNodePurchased(N.Id) ? 1u : 0u;
		Check(Owned + 1 == D.Catalog.Nodes.size(), "tous les autres nœuds achetés (Dossier fictif sans liste E0-8)");

		// Outil débloqué par son nœud.
		Pan::Economy::EconomyAuthority Eco3(D.Catalog);
		HostCores C3;
		C3.Economy = &Eco3;
		DevHost Host3(C3);
		R = Host3.Execute(Command{ CommandKind::UnlockTool, int64_t(ToolId::PushBroom), 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Ok && Eco3.IsToolUnlocked(ToolId::PushBroom) && Eco3.IsToolUnlocked(ToolId::HandBroom), "balai-brosse débloqué (et la balayette avant)");
		R = Host3.Execute(Command{ CommandKind::UnlockTool, int64_t(ToolId::Toothbrush), 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Ok && R.Message == "Outil déjà débloqué.", "brosse à dents déjà là");

		// Fonds à volonté : planchers tenus après une dépense.
		R = Host3.Execute(Command{ CommandKind::SetKeepFunds, 1, 0, 0, {} }, Now);
		Check(Eco3.GetWallet().Balances[Currency::Credits] >= kKeepCreditsFloor, "plancher de Crédits");
		Check(Eco3.GetWallet().Balances[Currency::Certification] >= kKeepCertificationFloor, "plancher de Points");
		Check(Host3.Tick(Now) == 0, "pas de transaction quand les soldes sont au-dessus des planchers");
		Host3.Execute(Command{ CommandKind::BuyAll, 1, 0, 0, {} }, Now);
		Host3.Tick(Now);
		Check(Eco3.GetWallet().Balances[Currency::Credits] >= kKeepCreditsFloor, "plancher remonté après la Matrice");

		// Miroir client : pas d'autorité, rien ne change.
		Pan::Economy::EconomyOptions Opt;
		Opt.bIsAuthority = false;
		Pan::Economy::EconomyAuthority Mirror(D.Catalog, Opt);
		HostCores CM;
		CM.Economy = &Mirror;
		DevHost Client(CM);
		R = Client.Execute(Command{ CommandKind::GrantCredits, 10, 0, 0, {} }, Now);
		Check(R.Status == ResultStatus::Unavailable && Mirror.GetWallet().LedgerSize == 0, "un miroir client refuse");
	}

	void TestReserves(const Data& D)
	{
		Pan::Economy::EconomyAuthority Eco(D.Catalog);
		Pan::CleaningTools::ToolHost Tools(D.Tools);
		Tools.SyncEconomy(&Eco);
		HostCores Cores;
		Cores.Economy = &Eco;
		Cores.Tools = &Tools;
		DevHost Host(Cores);
		Result R = Host.Execute(Command{ CommandKind::FillReserves, 0, 0, 0, {} }, 0);
		Check(R.Count == 0, "aucune réserve avant le premier passage");
		Tools.LimitsFor(1, ToolId::Toothbrush);
		Tools.LimitsFor(3, ToolId::Toothbrush);
		R = Host.Execute(Command{ CommandKind::FillReserves, 0, 0, 0, {} }, 0);
		Check(R.Count == 2 && Tools.FindReserve(1)->IsFull() && Tools.FindReserve(3)->IsFull(), "deux réserves remplies");
		R = Host.Execute(Command{ CommandKind::EmptyReserves, 0, 0, 0, {} }, 0);
		Check(Tools.FindReserve(1)->AmountG() == 0 && Eco.GetWallet().LedgerSize == 0, "vidées sans vente");
		Host.Execute(Command{ CommandKind::FillReserves, 0, 0, 0, {} }, 0);
		Host.Execute(Command{ CommandKind::SetEndlessReserve, 1, 0, 0, {} }, 0);
		const int Tx = Host.Tick(10);
		const MassG Cap = D.Tools.Base(ToolId::Toothbrush).ReserveCapacityG;
		Check(Tx == 2 && Tools.FindReserve(1)->AmountG() == 0, "réserve sans fin : vendue à la trame suivante");
		Check(Eco.GetWallet().Balances[Currency::Credits] == (2 * Cap * D.Tools.RawDustPricePerKg) / 1000, "prix du dépôt");

		// Aperçu de l'autolaveuse sur l'hôte des outils, tenu malgré les resynchronisations.
		R = Host.Execute(Command{ CommandKind::SetToolOverride, int64_t(ToolId::BackpackVacuum), 1500, 2000, {} }, 0);
		Tools.SyncEconomy(&Eco);  // un achat remet les multiplicateurs de la Matrice
		Host.Tick(20);
		Check(Tools.Catalog().Effective(ToolId::BackpackVacuum).WidthMm == 1500, "aperçu remis après Sync");
		Host.Execute(Command{ CommandKind::SetToolOverride, int64_t(ToolId::BackpackVacuum), 0, 0, {} }, 0);
		Check(Tools.Catalog().Effective(ToolId::BackpackVacuum).WidthMm == D.Tools.Base(ToolId::BackpackVacuum).WidthMm, "aperçu retiré");
		Check(Host.Overrides().empty(), "liste des aperçus vide");

		std::printf("EMPREINTE devmenu_hote=%016llx\n", static_cast<unsigned long long>(HashU64(Eco.StateHash(), Tools.StateHash())));
	}

	void TestMask()
	{
		Pan::Cleanliness::CleanlinessConfig Config;
		Config.bAuthority = true;
		Pan::Cleanliness::CleanlinessAuthority Mask(Config);
		Mask.SetDustDensity(100);
		const Vec3d Feet = CoopScenario::Ground(0.0, 0.0);
		Mask.UpdateResidency({ Feet });
		const MaskTileId Tile = Pan::Cleanliness::CleanlinessAuthority::TileIdAt(Feet);
		Check(Mask.IsTileLoaded(Tile), "tuile chargée sous le joueur");
		const uint64_t Fresh = Mask.TileHash(Tile);
		CleanStroke S;
		S.Id = CommandId{ 1, 1 };
		S.Tool = ToolId::PushBroom;
		S.From = CoopScenario::Ground(0.0, 0.0);
		S.To = CoopScenario::Ground(0.0, 1.0);
		S.Up = CoopScenario::Ground(0.0, 0.5);
		const double L = std::sqrt(S.Up.X * S.Up.X + S.Up.Y * S.Up.Y + S.Up.Z * S.Up.Z);
		S.Up = Vec3d{ S.Up.X / L, S.Up.Y / L, S.Up.Z / L };
		S.WidthMm = 600;
		S.TimeMs = 2000;
		S.DurationMs = 2000;
		StrokeLimits Lim;
		Lim.MaxDustG = 100000;
		Lim.MaxWidthMm = 600;
		Lim.MaxHeadSpeedMmPerS = 500;
		const CleanResult CR = Mask.ApplyStroke(S, Lim);
		Check(CR.IsAccepted() && CR.CleanedCm2 > 0, "passage de test accepté");
		Check(Mask.TileHash(Tile) != Fresh, "la tuile a changé");
		const AreaCm2 TeamBefore = Mask.TeamCleanedCm2();

		HostCores Cores;
		Cores.Mask = &Mask;
		DevHost Host(Cores);
		const uint32_t RevBefore = Mask.TileRevision(Tile);
		Result R = Host.Execute(Command{ CommandKind::ResetMaskNear, 10, 0, 0, Feet }, 0);
		Check(R.Status == ResultStatus::Ok && R.Count >= 1, "sol à neuf : au moins une tuile");
		Check(Mask.TileHash(Tile) == Fresh, "tuile revenue à neuf");
		Check(Mask.TileRevision(Tile) > RevBefore, "révision avancée (l'affichage se rafraîchit)");
		Check(Mask.TeamCleanedCm2() == TeamBefore, "les m² déjà comptés restent comptés");
		const CleanResult Again = Mask.ApplyStroke(CleanStroke{ CommandId{ 1, 2 }, S.Tool, S.From, S.To, S.Up, S.WidthMm, 5000, 2000 }, Lim);
		Check(Again.IsAccepted() && Again.CleanedCm2 > 0, "on peut renettoyer au même endroit");
	}

	void TestSun()
	{
		const double Lat = 0.67416;
		SunAngles A = SunForLunarHour(6.0, Lat);
		Check(Near(A.ElevationDeg, 0.0, 1e-9) && Near(A.AzimuthDeg, 90.0, 1e-6), "6 h : lever à l'est");
		A = SunForLunarHour(12.0, Lat);
		Check(Near(A.ElevationDeg, 90.0 - Lat, 1e-9) && Near(A.AzimuthDeg, 180.0, 1e-6), "12 h : midi, au sud (latitude nord)");
		A = SunForLunarHour(18.0, Lat);
		Check(Near(A.AzimuthDeg, 270.0, 1e-6) && Near(A.ElevationDeg, 0.0, 1e-9), "18 h : coucher à l'ouest");
		A = SunForLunarHour(0.0, Lat);
		Check(A.ElevationDeg < -89.0, "minuit : sous l'horizon");
		const double H12 = MorningHourForElevation(12.0, Lat);
		Check(Near(SunForLunarHour(H12, Lat).ElevationDeg, 12.0, 1e-9) && H12 > 6.0 && H12 < 7.0, "heure du Soleil rasant à 12°");
		Check(Near(SunForLunarHour(H12, Lat).AzimuthDeg, 90.0, 0.2), "rasant du matin : azimut ≈ 90° (défaut du POC)");
		// GDD §2.6 : ×60 → cycle complet en ~11,8 h réelles.
		const double Cycle = kSynodicDayS / 60.0 / 3600.0;
		Check(Near(Cycle, 11.81, 0.01), "×60 : 11,8 h par jour lunaire");
		Check(Near(AdvanceLunarHour(6.0, kSynodicDayS / 60.0, 60.0), 6.0, 1e-6), "un cycle à ×60 revient à la même heure");
		Check(Near(AdvanceLunarHour(23.0, kSynodicDayS / 24.0 * 2.0, 1.0), 1.0, 1e-6), "passage de minuit");
		for (const SunPreset& P : kSunPresets)
		{
			const SunAngles S = SunForLunarHour(LunarHourForPreset(P, Lat), Lat);
			if (P.ElevationDeg >= 0.0 && P.ElevationDeg < 89.0) Check(Near(S.ElevationDeg, P.ElevationDeg, 1e-6), "préréglage : hauteur");
			if (P.ElevationDeg < 0.0) Check(S.ElevationDeg < 0.0, "préréglage nuit sous l'horizon");
			if (P.bAfternoon && P.ElevationDeg > 0.0) Check(S.AzimuthDeg > 180.0, "préréglage du soir à l'ouest");
		}
	}

	void TestGeo()
	{
		const GeoPoint Lm{ 0.67416, 23.47314 };
		const GeoPoint Start{ 0.67416, 23.47776 };
		const GeoPoint E = OffsetEastNorth(Lm, 1000.0, 0.0);
		Check(Near(GroundDistanceM(Lm, E), 1000.0, 0.01), "1 km à l'est : 1 km");
		Check(E.LonDeg > Lm.LonDeg && Near(E.LatDeg, Lm.LatDeg, 1e-6), "vers l'est");
		const GeoPoint N = OffsetEastNorth(Lm, 0.0, -75.0);
		Check(Near(GroundDistanceM(Lm, N), 75.0, 0.001) && N.LatDeg < Lm.LatDeg, "75 m au sud");
		Check(Near(GroundDistanceM(Lm, Start), 140.0, 1.0), "chantier à ~140 m du LM");
		const Vec3d V{ kMoonRadiusM * std::cos(Lm.LatDeg * 3.14159265358979323846 / 180) * std::cos(Lm.LonDeg * 3.14159265358979323846 / 180),
			kMoonRadiusM * std::cos(Lm.LatDeg * 3.14159265358979323846 / 180) * std::sin(Lm.LonDeg * 3.14159265358979323846 / 180),
			kMoonRadiusM * std::sin(Lm.LatDeg * 3.14159265358979323846 / 180) };
		const GeoPoint G = ToGeo(V);
		Check(Near(G.LatDeg, Lm.LatDeg, 1e-9) && Near(G.LonDeg, Lm.LonDeg, 1e-9), "lune-fixe vers latitude et longitude");
		const std::vector<NamedPoint> Pts = FixedTeleportPoints(Lm, Start);
		std::set<std::string> Keys;
		for (const NamedPoint& P : Pts)
		{
			Keys.insert(P.Key);
			Check(GroundDistanceM(Lm, P.Where) < 3200.0, "point fixe dans la slice (~3 km)");
		}
		Check(Keys.size() == Pts.size() && Pts.size() >= 6, "points fixes distincts");
	}

	void TestModel()
	{
		MenuContext Ctx;
		Ctx.TeleportTargets = { { "chantier", "Chantier" }, { "lm", "LM" } };
		Ctx.MatrixNodes = { { "1", "balayette" } };
		Ctx.Tools = { { "1", "Brosse à dents" }, { "2", "Balayette" } };
		MenuModel M;
		M.SetSections(BuildDefaultSections(Ctx));
		std::set<std::string> Ids;
		size_t Count = 0;
		for (const Section& S : M.Sections())
		{
			for (const Entry& E : S.Entries)
			{
				if (E.Type == EntryType::Info) continue;
				Ids.insert(E.Id);
				++Count;
			}
		}
		Check(Ids.size() == Count, "identifiants de lignes uniques");
		Check(M.Selected() && M.Selected()->Id == Ids::TuningResetLocal, "première ligne choisie : les réglages sont en tête");
		Check(M.Move(-1) && M.Selected()->Type != EntryType::Info, "boucle vers la fin sans tomber sur une info");
		Check(M.Move(1) && M.Selected()->Id == Ids::TuningResetLocal, "retour au début");

		std::vector<Activation> Acts;
		Check(M.Activate(), "Entrée sur une action");
		M.TakeActivations(Acts);
		Check(Acts.size() == 1 && Acts[0].Id == Ids::TuningResetLocal, "action en file");
		M.TakeActivations(Acts);
		Check(Acts.empty(), "file vidée");

		// Toggle : gauche / droite fixe la valeur, Entrée bascule.
		int Si = -1, Ei = -1;
		for (int S = 0; S < int(M.Sections().size()); ++S)
			for (int E = 0; E < int(M.Sections()[size_t(S)].Entries.size()); ++E)
				if (M.Sections()[size_t(S)].Entries[size_t(E)].Id == Ids::KeepFunds) { Si = S; Ei = E; }
		Check(M.ClickAdjust(Si, Ei, +1) && M.Find(Ids::KeepFunds)->bOn, "droite : Oui");
		Check(!M.Adjust(+1), "droite encore : rien");
		Check(M.Activate() && !M.Find(Ids::KeepFunds)->bOn, "Entrée : Non");
		M.TakeActivations(Acts);
		Check(Acts.size() == 2 && Acts[0].bOn && !Acts[1].bOn, "deux bascules en file");

		// Choix appliqué tout de suite (vitesse) ou à l'Entrée (aller à).
		for (int S = 0; S < int(M.Sections().size()); ++S)
			for (int E = 0; E < int(M.Sections()[size_t(S)].Entries.size()); ++E)
				if (M.Sections()[size_t(S)].Entries[size_t(E)].Id == Ids::WalkSpeed) { Si = S; Ei = E; }
		M.ClickAdjust(Si, Ei, +1);
		M.TakeActivations(Acts);
		Check(Acts.size() == 1 && Acts[0].OptionId == "1" && MenuModel::ValueText(*M.Find(Ids::WalkSpeed)) == "\xC3\x97" "2", "vitesse ×2 appliquée tout de suite");
		for (int S = 0; S < int(M.Sections().size()); ++S)
			for (int E = 0; E < int(M.Sections()[size_t(S)].Entries.size()); ++E)
				if (M.Sections()[size_t(S)].Entries[size_t(E)].Id == Ids::GoTo) { Si = S; Ei = E; }
		M.ClickAdjust(Si, Ei, -1);
		M.TakeActivations(Acts);
		Check(Acts.empty() && M.Find(Ids::GoTo)->Index == 1, "aller à : choisir n'y va pas");
		M.Activate();
		M.TakeActivations(Acts);
		Check(Acts.size() == 1 && Acts[0].OptionId == "lm", "Entrée : y aller");

		// Options remplacées : le choix courant est gardé s'il existe encore.
		M.SetOptions(Ids::GoTo, { "Dépôt", "LM", "Chantier" }, { "depot", "lm", "chantier" });
		Check(M.Find(Ids::GoTo)->Index == 1, "choix gardé après mise à jour des lieux");

		// Curseur borné, valeur à la française.
		for (int S = 0; S < int(M.Sections().size()); ++S)
			for (int E = 0; E < int(M.Sections()[size_t(S)].Entries.size()); ++E)
				if (M.Sections()[size_t(S)].Entries[size_t(E)].Id == Ids::SunHour) { Si = S; Ei = E; }
		M.Select(Si, Ei);
		for (int I = 0; I < 200; ++I) M.Adjust(+1);
		Check(M.Find(Ids::SunHour)->Value == 24.0, "heure bornée à 24");
		Check(MenuModel::ValueText(*M.Find(Ids::SunHour)) == "24,00 h", "virgule décimale");

		// Client : les lignes « 2e joueur » sont grisées et sautées.
		MenuContext Remote = Ctx;
		Remote.bIsHost = false;
		MenuModel C;
		C.SetSections(BuildDefaultSections(Remote));
		Check(!C.Find(Ids::Player2)->bEnabled, "2e joueur grisé chez un client");
		for (int I = 0; I < 100; ++I)
		{
			C.Move(1);
			if (C.Selected()->Id == Ids::Player2) { Check(false, "ligne grisée sautée"); break; }
		}
		Check(!C.Click(int(C.Sections().size()) - 1, 0), "clic sur une ligne grisée sans effet");

		for (int I = 0; I < 10; ++I) M.PushStatus("ligne " + std::to_string(I), false, I);
		Check(M.Status().size() == 6 && M.Status().front().Text == "ligne 4", "6 messages au plus");
	}
}

int main()
{
	const Data D;
	Check(D.bOk, "Data/Balance/ere0.json lisible");
	if (!D.bOk) return 1;
	TestWire();
	TestValidate();
	TestOverrides(D);
	TestEconomy(D);
	TestReserves(D);
	TestMask();
	TestSun();
	TestGeo();
	TestModel();
	std::printf("%d vérifications, %d échec(s)\n", GChecks, GFailures);
	if (GFailures) return 1;
	std::printf("OK\n");
	return 0;
}
