// Pansélinos - Visière (lot E0-7) : tests hors moteur du cœur.
//
// Vérifie : les textes (table, nombres à la française, clés manquantes), les
// formats d'affichage (m², m²/s, réserve, distances, coûts), le débit glissant,
// la boussole, le prochain achat conseillé et l'écran de la Matrice branchés
// sur le vrai cœur de l'économie (E0-4) et Data/Balance/ere0.json (E0-5), le
// bandeau patrimonial sur le vrai catalogue d'Apollo 11 (E0-8), les messages
// courts, la fiche de codex, les aides de touche, les cellules voisines, et le
// coût d'une mise à jour.
#include "visor_test_support.h"

#include "Heritage/PanHeritageCatalog.h"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
	namespace Ct = Pan::Contracts;
	namespace Vz = Pan::Visor;
	using namespace VisorTest;

	int Failures = 0;
	int Checks = 0;

#define CHECK(Cond) \
	do \
	{ \
		++Checks; \
		if (!(Cond)) \
		{ \
			++Failures; \
			std::printf("ÉCHEC %s:%d : %s\n", __FILE__, __LINE__, #Cond); \
		} \
	} while (0)

/** Les espaces insécables (milliers, avant l'unité) comparées comme des espaces : les
 *  attentes restent lisibles ; TestFormats vérifie à part qu'elles sont bien insécables. */
static std::string SpacesOnly(const std::string& In)
{
	std::string Out;
	for (size_t I = 0; I < In.size(); ++I)
	{
		if (static_cast<unsigned char>(In[I]) == 0xC2 && I + 1 < In.size() && static_cast<unsigned char>(In[I + 1]) == 0xA0)
		{
			Out += ' ';
			++I;
		}
		else
		{
			Out += In[I];
		}
	}
	return Out;
}

#define CHECK_TEXT(Text, Expected) \
	do \
	{ \
		++Checks; \
		const std::string Got_ = Vz::Render((Text), Vz::UiStrings::French(), &Resolver()); \
		if (SpacesOnly(Got_) != SpacesOnly(Expected)) \
		{ \
			++Failures; \
			std::printf("ÉCHEC %s:%d : « %s » au lieu de « %s »\n", __FILE__, __LINE__, Got_.c_str(), std::string(Expected).c_str()); \
		} \
	} while (0)

	const char* const NB = "\xC2\xA0";  // espace insécable des milliers

	std::string N(const char* Text)
	{
		// « 12 480 » écrit avec une espace ordinaire dans les tests, insécable dans la table.
		std::string Out;
		for (const char* P = Text; *P; ++P)
		{
			if (*P == ' ' && P[1] >= '0' && P[1] <= '9' && P != Text && P[-1] >= '0' && P[-1] <= '9') Out += NB;
			else Out += *P;
		}
		return Out;
	}

	TableResolver& Resolver()
	{
		static TableResolver R;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			bLoaded = true;
			std::string Text;
			if (ReadFile(VISOR_NARRATIVE_TEXTS, Text)) ParseStringTableCsv(Text, R.Narrative);
			if (ReadFile(VISOR_HERITAGE_TEXTS, Text)) ParseHeritageTexts(Text, R.Heritage);
		}
		return R;
	}

	Pan::Economy::EconomyCatalog& Catalog()
	{
		static Pan::Economy::EconomyCatalog C;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			bLoaded = true;
			std::string Error;
			if (!LoadEconomy(VISOR_BALANCE, C, Error)) std::printf("ÉCHEC : équilibrage illisible (%s)\n", Error.c_str());
		}
		return C;
	}

	Ct::TxRecord Sell(Pan::Economy::EconomyAuthority& E, uint32_t& Seq, int64_t Grams)
	{
		Ct::TxRequest R;
		R.Id.Player = 1;
		R.Id.Seq = Seq++;
		R.Kind = Ct::TxKind::Sale;
		R.Target = static_cast<uint32_t>(Ct::ProductId::RawDust);
		R.Quantity = Grams;
		return E.Submit(R);
	}

	Ct::MatrixNodeId NodeId(const char* Key)
	{
		return Ct::KeyToId(Key);
	}

	// ------------------------------------------------------------------------

	void TestTexts()
	{
		const Vz::UiStrings& S = Vz::UiStrings::French();
		CHECK(S.Size() > 50);
		CHECK(S.DecimalSeparator() == ",");
		CHECK(S.ThousandsSeparator() == NB);
		CHECK(Vz::Substitute("{0} / {1}", { "a", "b" }) == "a / b");
		CHECK(Vz::Substitute("{1}{0}{2}", { "a", "b" }) == "ba{2}");
		CHECK(Vz::Substitute("{x} {", { "a" }) == "{x} {");
		CHECK(Vz::FormatNumber(1248050, 2, false, S) == N("12 480,50"));
		CHECK(Vz::FormatNumber(15, 1, true, S) == "1,5");
		CHECK(Vz::FormatNumber(2000, 3, true, S) == "2");
		CHECK(Vz::FormatNumber(-5, 2, false, S) == "-0,05");
		CHECK(Vz::FormatNumber(999, 0, false, S) == "999");
		CHECK(Vz::FormatNumber(1000, 0, false, S) == N("1 000"));
		CHECK(Vz::FormatNumber(37899999999999, 0, false, S) == N("37 899 999 999 999"));
		CHECK_TEXT(Vz::Ui("fmt.m2", { Vz::Num(3125, 2) }), "31,25 m²");
		CHECK_TEXT(Vz::Ui("cle.inconnue"), "[cle.inconnue]");
		CHECK(Vz::HasMissingKey(Vz::Ui("fmt.m2", { Vz::Ui("absente") }), S, &Resolver()));
		CHECK(!Vz::HasMissingKey(Vz::Ui("fmt.m2", { Vz::Num(1, 0) }), S, &Resolver()));
		CHECK(Vz::Render(Vz::FromTable(Vz::TextTable::Narrative, "obj_premier_m2"), S, nullptr) == "[obj_premier_m2]");
		CHECK_TEXT(Vz::FromTable(Vz::TextTable::Narrative, "obj_premier_m2"), "Nettoyez un premier mètre carré");
		CHECK_TEXT(Vz::FromTable(Vz::TextTable::Heritage, "patrimoine.base_tranquillite.nom"), "Base Tranquillité (Apollo 11)");
		CHECK(Vz::Ui("a") == Vz::Ui("a"));
		CHECK(Vz::Ui("a") != Vz::Ui("a", { Vz::Num(1, 0) }));

		// Clés et marques de la table : chaque {n} a un sens (contrôlé aussi par make_ui_texts.py).
		for (size_t I = 0; I < S.Size(); ++I)
		{
			const std::string Key = S.At(I).Key;
			CHECK(!Key.empty());
			CHECK(std::strlen(S.At(I).Text) > 0);
		}
	}

	void TestFormats()
	{
		{
			// Typographie française : espace insécable avant l'unité et entre les milliers.
			++Checks;
			const std::string Raw = Vz::Render(Vz::AmountText(Ct::Currency::Credits, 1240), Vz::UiStrings::French(), nullptr);
			if (Raw != "1\xC2\xA0" "240\xC2\xA0" "CA")
			{
				++Failures;
				std::printf("ÉCHEC espaces insécables : « %s »\n", Raw.c_str());
			}
		}
		CHECK_TEXT(Vz::AreaText(0), "0,00 m²");
		CHECK_TEXT(Vz::AreaText(9999), "0,99 m²");  // tronqué : jamais « 1 m² » avant d'y être
		CHECK_TEXT(Vz::AreaText(10000), "1,00 m²");
		CHECK_TEXT(Vz::AreaText(3124000), "312,4 m²");
		CHECK_TEXT(Vz::AreaText(124800000), N("12 480 m²"));
		CHECK_TEXT(Vz::AreaText(12500000000LL), "1,25 km²");
		CHECK_TEXT(Vz::AreaText(-5), "0,00 m²");

		// Débits des outils du GDD (§3.4.1).
		CHECK_TEXT(Vz::RateText(Ct::kGddEra0Tools[0].WidthMm * int64_t(Ct::kGddEra0Tools[0].HeadSpeedMmPerS)), "0,002 m²/s");
		CHECK_TEXT(Vz::RateText(Ct::kGddEra0Tools[1].WidthMm * int64_t(Ct::kGddEra0Tools[1].HeadSpeedMmPerS)), "0,050 m²/s");
		CHECK_TEXT(Vz::RateText(Ct::kGddEra0Tools[2].WidthMm * int64_t(Ct::kGddEra0Tools[2].HeadSpeedMmPerS)), "0,30 m²/s");
		CHECK_TEXT(Vz::RateText(Ct::kGddEra0Tools[3].WidthMm * int64_t(Ct::kGddEra0Tools[3].HeadSpeedMmPerS)), "0,80 m²/s");
		CHECK_TEXT(Vz::RateText(10800000), "10,8 m²/s");
		CHECK_TEXT(Vz::RateText(320000000), "320 m²/s");

		CHECK_TEXT(Vz::MassText(850), "850 g");
		CHECK_TEXT(Vz::MassText(3290), "3,2 kg");
		CHECK_TEXT(Vz::ReserveText(12, 40), "12 / 40 g");
		CHECK_TEXT(Vz::ReserveText(3290, 8000), "3,2 / 8 kg");
		CHECK_TEXT(Vz::ReserveText(3290, 7500), "3,2 / 7,5 kg");

		CHECK_TEXT(Vz::DistanceText(7.4), "7 m");
		CHECK_TEXT(Vz::DistanceText(234.0), "230 m");
		CHECK_TEXT(Vz::DistanceText(1449.0), "1,4 km");
		CHECK_TEXT(Vz::DistanceText(std::nan("")), "0 m");

		Ct::CurrencyAmounts Cost;
		Cost[Ct::Currency::Credits] = 60000;
		Cost[Ct::Currency::Certification] = 1000;
		CHECK_TEXT(Vz::CostText(Cost), N("60 000 CA + 1 000 PC"));
		CHECK_TEXT(Vz::CostText(Ct::CurrencyAmounts()), "0 CA");
		CHECK_TEXT(Vz::FactorText(1500), "×1,5");
		CHECK_TEXT(Vz::FactorText(2000), "×2");
		CHECK_TEXT(Vz::ToolName(Ct::ToolId::PushBroom), "Balai-brosse industriel");
		CHECK_TEXT(Vz::ToolName(Ct::ToolId::None), "Aucun outil");

		// Boussole : 8 secteurs de 45°.
		CHECK(Vz::CompassSector(0.0, 10.0) == 0);
		CHECK(Vz::CompassSector(10.0, 10.0) == 1);
		CHECK(Vz::CompassSector(10.0, 0.0) == 2);
		CHECK(Vz::CompassSector(10.0, -10.0) == 3);
		CHECK(Vz::CompassSector(0.0, -10.0) == 4);
		CHECK(Vz::CompassSector(-10.0, -10.0) == 5);
		CHECK(Vz::CompassSector(-10.0, 0.0) == 6);
		CHECK(Vz::CompassSector(-10.0, 10.0) == 7);
		CHECK(Vz::CompassSector(3.0, 10.0) == 0);   // 16,7° : encore le nord
		CHECK(Vz::CompassSector(5.0, 10.0) == 1);   // 26,6° : nord-est
		CHECK_TEXT(Vz::DirectionText(2), "à l'est");
	}

	void TestRateMeter()
	{
		Vz::RateMeter M(10000);
		CHECK(M.RateMm2PerS() == 0);
		// Balayette à plein débit : 0,05 m²/s = 500 cm²/s, échantillonnée à 10 Hz pendant 30 s.
		for (int I = 0; I <= 300; ++I) M.Sample(I * 100, int64_t(I) * 50);
		CHECK(M.RateMm2PerS() == 50000);
		// Arrêt : le débit retombe à 0 en une fenêtre.
		for (int I = 301; I <= 420; ++I) M.Sample(I * 100, 300 * 50);
		CHECK(M.RateMm2PerS() == 0);
		// Compteur qui recule (chargement) : remise à zéro, pas de débit négatif.
		M.Sample(42100, 10);
		CHECK(M.RateMm2PerS() == 0);
		M.Sample(43200, 10 + 500);
		CHECK(M.RateMm2PerS() == 45454);  // 500 cm² en 1,1 s
	}

	void TestNextPurchaseAndMatrix()
	{
		Pan::Economy::EconomyAuthority E(Catalog());
		std::vector<Ct::MatrixNodeView> Matrix;
		E.GetMatrix(Matrix);
		CHECK(Matrix.size() >= 10);

		// Partie neuve : la balayette (seule disponible) est conseillée, avec ce qui manque.
		int Next = Vz::PickNextPurchase(Matrix, E.GetWallet(), Ct::ToolId::None, Ct::MachineId::None);
		CHECK(Next >= 0 && Matrix[size_t(Next)].Key == "balayette");
		Next = Vz::PickNextPurchase(Matrix, E.GetWallet(), Ct::ToolId::BackpackVacuum, Ct::MachineId::None);
		CHECK(Next >= 0 && Matrix[size_t(Next)].Key == "balayette");  // l'aspirateur passe par la balayette
		Next = Vz::PickNextPurchase(Matrix, E.GetWallet(), Ct::ToolId::None, Ct::MachineId::RideOnScrubber);
		CHECK(Next >= 0 && Matrix[size_t(Next)].Key == "balayette");

		Vz::VisorModel V(1);
		Vz::VisorInputs In;
		In.NowMs = 1000;
		In.Objective.bValid = true;
		In.Objective.View.Objective = Ct::KeyToId("obj_balayette");
		In.Objective.View.TitleKey = "obj_balayette";
		In.Objective.View.Target = 1;
		In.Objective.Marker = Vz::ObjectiveMarker::Matrix;
		In.Objective.TargetTool = Ct::ToolId::HandBroom;
		FillFromEconomy(E, In);
		V.Update(In);
		const Vz::VisorFrame* F = &V.Frame();
		CHECK(F->Wallet.bVisible);
		CHECK_TEXT(F->Wallet.Credits, "0 CA");
		CHECK_TEXT(F->Wallet.NextPurchase, "Prochain achat : Balayette · il manque 15 CA");
		CHECK_TEXT(F->Objective.Marker, "Il manque 15 CA pour Balayette : nettoyez, puis videz la réserve au dépôt");
		CHECK(!F->Objective.bProgressBar);

		// Vente de 200 g de poussière : la balayette devient payable.
		uint32_t Seq = 1;
		CHECK(Sell(E, Seq, 200).IsAccepted());
		FillFromEconomy(E, In);
		In.NowMs = 2000;
		V.Update(In);
		F = &V.Frame();
		CHECK_TEXT(F->Wallet.NextPurchase, "Prochain achat : Balayette · disponible (Tab)");
		CHECK(F->Wallet.NextTone == Vz::Tone::Good);
		CHECK_TEXT(F->Objective.Marker, "Ouvrez la Matrice (Tab) : Balayette est disponible");
		CHECK_TEXT(F->KeyHint, "Tab : Matrice (Balayette disponible)");

		// Achat en deux actions : la touche de la visière, puis « Acheter ».
		V.ToggleMatrix();
		In.NowMs = 2100;
		V.Update(In);
		F = &V.Frame();
		CHECK(F->Matrix.bOpen);
		CHECK(F->Matrix.Highlighted >= 0 && F->Matrix.Highlighted == F->Matrix.Selected);
		CHECK(F->Matrix.bCanBuySelected);
		CHECK_TEXT(F->KeyHint, "Tab : fermer");
		CHECK_TEXT(F->Matrix.Balance, "Solde de l'équipe : 20 CA");
		CHECK(F->Matrix.Tools.size() == 4 && F->Matrix.Tools[0].bUnlocked && !F->Matrix.Tools[1].bUnlocked);
		const uint64_t SigBefore = F->Matrix.Signature;
		const Vz::MatrixRow& Sel = F->Matrix.Rows[size_t(F->Matrix.Selected)];
		CHECK_TEXT(Sel.Name, "Balayette");
		CHECK_TEXT(Sel.Effect, "Débit : 0,050 m²/s");
		CHECK_TEXT(Sel.Cost, "15 CA");

		Ct::TxRequest Req;
		CHECK(V.ConfirmPurchase(Seq, Req));
		CHECK(V.ActionsSinceOpen() == 2);  // critère : 3 actions au plus
		CHECK(Req.Kind == Ct::TxKind::Purchase && Req.Target == NodeId("balayette") && Req.Id.Player == 1 && Req.Id.Seq == Seq);
		Ct::TxRequest Again;
		CHECK(!V.ConfirmPurchase(Seq + 1, Again));  // déjà en cours : pas de double achat
		In.NowMs = 2200;
		V.Update(In);
		F = &V.Frame();
		CHECK(F->Matrix.Rows[size_t(F->Matrix.Selected)].bPending);
		CHECK_TEXT(F->Matrix.Rows[size_t(F->Matrix.Selected)].Status, "Achat en cours…");
		CHECK(!F->Matrix.bCanBuySelected);

		// La Vérité accepte ; la vue suivante dit « Acquis » et conseille la suite.
		const Ct::TxRecord Rec = E.Submit(Req);
		CHECK(Rec.IsAccepted());
		++Seq;
		FillFromEconomy(E, In);
		In.Objective.TargetTool = Ct::ToolId::PushBroom;
		In.NowMs = 2300;
		V.Update(In);
		F = &V.Frame();
		CHECK(F->Matrix.Signature != SigBefore);
		bool bFoundPurchased = false;
		for (const Vz::MatrixRow& R : F->Matrix.Rows)
		{
			if (R.Node == NodeId("balayette"))
			{
				bFoundPurchased = R.State == Ct::MatrixNodeState::Purchased && !R.bPending;
				CHECK_TEXT(R.Status, "Acquis");
			}
			if (R.Node == NodeId("aspirateur_dorsal")) CHECK_TEXT(R.Status, "Nécessite : Balai-brosse industriel");
			if (R.Node == NodeId("balayette_poils_1")) CHECK_TEXT(R.Effect, "Débit : 0,050 m²/s → 0,075 m²/s");
			if (R.Node == NodeId("balayette_bac")) CHECK_TEXT(R.Effect, "Réserve : 500 g → 1,0 kg");
			if (R.Node == NodeId("autolaveuse")) CHECK_TEXT(R.Cost, N("60 000 CA + 1 000 PC"));
		}
		CHECK(bFoundPurchased);
		CHECK(F->Matrix.Highlighted >= 0);
		CHECK(F->Matrix.Rows[size_t(F->Matrix.Highlighted)].Node == NodeId("balai_brosse"));
		CHECK(F->Matrix.Tools[1].bUnlocked);
		CHECK(V.CanEquip(Ct::ToolId::HandBroom) && !V.CanEquip(Ct::ToolId::PushBroom));

		// Une autre ligne : sélection, puis achat refusé faute de fonds (bouton inactif).
		CHECK(V.SelectNode(NodeId("balayette_poils_1")));
		CHECK(!V.SelectNode(12345));
		In.NowMs = 2400;
		V.Update(In);
		F = &V.Frame();
		CHECK(F->Matrix.Rows[size_t(F->Matrix.Selected)].Node == NodeId("balayette_poils_1"));
		CHECK(!F->Matrix.bCanBuySelected);
		CHECK_TEXT(F->Matrix.SelectedStatus, "Il manque 145 CA");
		CHECK(!V.ConfirmPurchase(Seq, Again));

		// Ordre d'affichage : par outil, le déblocage d'abord, l'autolaveuse à la fin.
		CHECK(F->Matrix.Rows.front().Node == NodeId("balayette"));
		CHECK(F->Matrix.Rows.back().Node == NodeId("autolaveuse"));

		// Fermeture, puis réouverture : la sélection revient sur le prochain achat conseillé.
		V.ToggleMatrix();
		In.NowMs = 2500;
		V.Update(In);
		CHECK(!V.Frame().Matrix.bOpen);
		V.ToggleMatrix();
		In.NowMs = 2600;
		V.Update(In);
		F = &V.Frame();
		CHECK(F->Matrix.Selected == F->Matrix.Highlighted);

		// Délai sans réponse de l'hôte : l'achat en attente se libère.
		Pan::Economy::EconomyAuthority Rich(Catalog());
		uint32_t RichSeq = 1;
		CHECK(Sell(Rich, RichSeq, 100000).IsAccepted());
		FillFromEconomy(Rich, In);
		In.NowMs = 3000;
		V.Update(In);
		CHECK(V.SelectNode(NodeId("balayette")));
		CHECK(V.ConfirmPurchase(RichSeq, Req));
		In.NowMs = 3000 + V.Settings.PurchasePendingMs + 1;
		V.Update(In);
		CHECK(V.ConfirmPurchase(RichSeq + 1, Req));
	}

	void TestEndOfMatrix()
	{
		// Tout acheté : « Matrice de l'ère 0 complète ».
		Pan::Economy::EconomyAuthority E(Catalog());
		uint32_t Seq = 1;
		CHECK(Sell(E, Seq, 10000000).IsAccepted());
		CHECK(E.CertifyCleanedArea(int64_t(20000) * Ct::kCm2PerM2, 1).IsAccepted());
		Ct::TxRequest Scan;
		Scan.Id.Player = 1;
		Scan.Id.Seq = Seq++;
		Scan.Kind = Ct::TxKind::Scan;
		Scan.Target = Ct::KeyToId("etage_descente");
		Scan.Quantity = 1;
		CHECK(E.Submit(Scan).IsAccepted());
		for (int Round = 0; Round < 20; ++Round)
		{
			std::vector<Ct::MatrixNodeView> M;
			E.GetMatrix(M);
			const int Next = Vz::PickNextPurchase(M, E.GetWallet(), Ct::ToolId::None, Ct::MachineId::None);
			if (Next < 0) break;
			Ct::TxRequest R;
			R.Id.Player = 1;
			R.Id.Seq = Seq++;
			R.Kind = Ct::TxKind::Purchase;
			R.Target = M[size_t(Next)].Node;
			R.Quantity = 1;
			CHECK(E.Submit(R).IsAccepted());
		}
		Vz::VisorModel V(1);
		Vz::VisorInputs In;
		FillFromEconomy(E, In);
		V.Update(In);
		CHECK_TEXT(V.Frame().Wallet.NextPurchase, "Matrice de l'ère 0 complète");
		CHECK(E.IsMachineUnlocked(Ct::MachineId::RideOnScrubber));
		CHECK(Vz::Render(V.Frame().Wallet.Others, Vz::UiStrings::French(), &Resolver()).find("PC") != std::string::npos);
	}

	void TestObjectiveAndTeam()
	{
		Vz::VisorModel V(2);
		Vz::VisorInputs In;
		In.NowMs = 0;
		In.bHasPosition = true;
		In.Position = Ct::FromLatLonHeight(0.67409, 23.47298, 0.0);
		In.Objective.bValid = true;
		In.Objective.View.Objective = Ct::KeyToId("obj_cent_m2");
		In.Objective.View.TitleKey = "obj_cent_m2";
		In.Objective.View.Progress = 312 * Ct::kCm2PerM2 / 10 * 10 + 4000;  // 312,4 m²
		In.Objective.View.Target = 100 * Ct::kCm2PerM2 * 10;                // 1 000 m²
		In.Objective.Unit = Vz::ObjectiveUnit::Area;
		In.Objective.Marker = Vz::ObjectiveMarker::World;
		In.Objective.View.bHasMarker = true;
		// Repère à 230 m au nord-est (plan tangent).
		Ct::Vec3d East, North, Up;
		Ct::LocalFrameAt(In.Position, East, North, Up);
		const double D = 230.0 / std::sqrt(2.0);
		In.Objective.View.Marker = { In.Position.X + D * (East.X + North.X), In.Position.Y + D * (East.Y + North.Y), In.Position.Z + D * (East.Z + North.Z) };
		In.bHasTeam = true;
		In.NumPlayers = 4;
		In.bHasTool = true;
		In.Tool.Equipped = Ct::ToolId::HandBroom;
		In.Tool.ReserveG = 320;
		In.Tool.ReserveCapacityG = 500;

		for (int I = 0; I <= 120; ++I)
		{
			In.NowMs = I * 100;
			In.TeamCleanedCm2 = int64_t(I) * 1840;  // 1,84 m²/s
			In.Tool.PlayerCleanedCm2 = int64_t(I) * 610;  // 0,61 m²/s
			V.Update(In);
		}
		const Vz::VisorFrame& F = V.Frame();
		CHECK(F.Objective.bVisible && F.Objective.bProgressBar && F.Objective.bWorldMarker);
		CHECK_TEXT(F.Objective.Label, "OBJECTIF");
		CHECK_TEXT(F.Objective.Title, "Nettoyez 100 m² en équipe");
		CHECK_TEXT(F.Objective.Progress, N("312,4 m² / 1 000 m²"));
		CHECK(F.Objective.ProgressPermil == 312);
		CHECK_TEXT(F.Objective.Marker, "Repère : 230 m au nord-est");
		CHECK_TEXT(F.Objective.MarkerDistance, "230 m");
		CHECK_TEXT(F.Team.Label, "ÉQUIPE · 4 joueurs");
		CHECK_TEXT(F.Team.TeamRate, "1,84 m²/s");
		CHECK_TEXT(F.Team.OwnRate, "Vous : 0,61 m²/s");
		CHECK_TEXT(F.Team.TeamTotal, "Nettoyé : 22,0 m²");
		CHECK_TEXT(F.ToolPanel.ToolName, "Balayette");
		CHECK_TEXT(F.ToolPanel.Reserve, "320 / 500 g");
		CHECK(F.ToolPanel.ReservePermil == 640 && F.ToolPanel.Hint.IsEmpty());
		CHECK(F.KeyHint.IsEmpty());

		// Seul : pas de ligne « Vous », le compteur d'équipe suffit.
		In.NumPlayers = 1;
		In.NowMs += 100;
		V.Update(In);
		CHECK_TEXT(V.Frame().Team.Label, "ÉQUIPE");
		CHECK(V.Frame().Team.OwnRate.IsEmpty());

		// Sur le repère : « Vous y êtes ».
		In.Objective.View.Marker = In.Position;
		In.NowMs += 100;
		V.Update(In);
		CHECK_TEXT(V.Frame().Objective.Marker, "Vous y êtes");
		CHECK(V.Frame().Objective.MarkerTone == Vz::Tone::Good);

		// Objectif à étapes comptées, puis à étape unique.
		In.Objective.Unit = Vz::ObjectiveUnit::Count;
		In.Objective.View.Progress = 1;
		In.Objective.View.Target = 3;
		V.Update(In);
		CHECK_TEXT(V.Frame().Objective.Progress, "1 / 3");
		In.Objective.View.Target = 1;
		V.Update(In);
		CHECK(V.Frame().Objective.Progress.IsEmpty() && !V.Frame().Objective.bProgressBar);

		// Réserve pleine, dépôt connu à 150 m à l'ouest : la consigne dit où aller.
		In.Tool.ReserveG = 500;
		In.bHasDepot = true;
		In.Depot = { In.Position.X - 150.0 * East.X, In.Position.Y - 150.0 * East.Y, In.Position.Z - 150.0 * East.Z };
		V.Update(In);
		CHECK(V.Frame().ToolPanel.ReserveTone == Vz::Tone::Warning);
		CHECK_TEXT(V.Frame().ToolPanel.Hint, "Réserve pleine : videz-la au dépôt (E), 150 m à l'ouest");
		In.bDepotInReach = true;
		V.Update(In);
		CHECK_TEXT(V.Frame().ToolPanel.Hint, "Réserve pleine : videz-la au dépôt (E)");
		CHECK_TEXT(V.Frame().KeyHint, "E : vider la réserve au dépôt");
		In.Tool.ReserveG = 460;
		In.bDepotInReach = false;
		V.Update(In);
		CHECK_TEXT(V.Frame().ToolPanel.Hint, "Réserve presque pleine");

		// Libellés de touches fournis par la colle (schéma de E0-3, manette plus tard).
		In.Keys.Interact = Vz::Literal("X");
		In.Tool.ReserveG = 500;
		In.bDepotInReach = true;
		V.Update(In);
		CHECK_TEXT(V.Frame().KeyHint, "X : vider la réserve au dépôt");
	}

	void TestFirstMinuteHint()
	{
		// Premières secondes : rien de nettoyé, l'aide dit quelle touche tenir.
		Vz::VisorModel V(1);
		Vz::VisorInputs In;
		In.bHasTeam = true;
		In.bHasTool = true;
		In.Tool.Equipped = Ct::ToolId::Toothbrush;
		In.Tool.ReserveCapacityG = 40;
		V.Update(In);
		CHECK_TEXT(V.Frame().KeyHint, "Clic gauche maintenu : nettoyer le sol");
		CHECK_TEXT(V.Frame().ToolPanel.Reserve, "0 / 40 g");
		In.TeamCleanedCm2 = 5;
		In.Tool.PlayerCleanedCm2 = 5;
		V.Update(In);
		CHECK(V.Frame().KeyHint.IsEmpty());
	}

	void TestHeritage()
	{
		const Pan::Heritage::HeritageCatalog Cat = Pan::Heritage::HeritageCatalog::LoadBuiltIn();
		CHECK(Cat.IsValid());
		std::vector<Ct::ForbiddenZone> Zones;
		std::vector<Ct::HeritageSite> Sites;
		std::vector<Ct::HeritageObject> Objects;
		Cat.GetForbiddenZones(Zones);
		Cat.GetSites(Sites);
		Cat.GetObjects(Objects);
		CHECK(!Zones.empty() && !Sites.empty() && !Objects.empty());

		Vz::VisorModel V(1);
		V.SetHeritage(Zones, Sites, Objects);
		const Ct::ForbiddenZone& Z = Zones[0];
		Ct::Vec3d East, North, Up;
		Ct::LocalFrameAt(Z.Center, East, North, Up);
		auto At = [&](double MetersEast)
		{
			return Ct::Vec3d{ Z.Center.X + MetersEast * East.X, Z.Center.Y + MetersEast * East.Y, Z.Center.Z + MetersEast * East.Z };
		};

		Vz::VisorInputs In;
		In.bHasPosition = true;

		// Au module : outils coupés, avec le rayon des données (75 m) et le nom du site.
		In.Position = At(10.0);
		V.Update(In);
		CHECK(V.Frame().HeritageBanner.bVisible && V.Frame().HeritageBanner.BannerTone == Vz::Tone::Heritage);
		CHECK_TEXT(V.Frame().HeritageBanner.Text, "Zone patrimoniale · Base Tranquillité (Apollo 11) : outils coupés à moins de 75 m du module");
		CHECK(!Vz::HasMissingKey(V.Frame().HeritageBanner.Text, Vz::UiStrings::French(), &Resolver()));

		// À 15 m du bord : avertissement d'approche.
		In.Position = At(Z.RadiusM + 15.0);
		V.Update(In);
		CHECK_TEXT(V.Frame().HeritageBanner.Text, "Zone patrimoniale à 15 m · Base Tranquillité (Apollo 11) : les outils s'y coupent");

		// Loin : rien.
		In.Position = At(Z.RadiusM + 200.0);
		V.Update(In);
		CHECK(!V.Frame().HeritageBanner.bVisible);

		// Refus d'un passage en zone (tête d'outil dedans, joueur dehors) : bandeau quelques secondes.
		In.Position = At(Z.RadiusM + 1.0 + V.Settings.ZoneWarnM);
		In.NowMs = 10000;
		V.Update(In);
		Ct::GameEvent Refused;
		Refused.Type = Ct::GameEventType::StrokeRefused;
		Refused.Player = 1;
		Refused.Value = static_cast<int64_t>(Ct::CleanRefusal::ForbiddenZone);
		V.OnGameEvent(Refused);
		In.NowMs = 10500;
		V.Update(In);
		CHECK(V.Frame().HeritageBanner.bVisible);
		CHECK_TEXT(V.Frame().HeritageBanner.Text, "Zone patrimoniale : outils coupés");
		In.NowMs = 10000 + V.Settings.ZoneRefusalMs + 1;
		V.Update(In);
		CHECK(!V.Frame().HeritageBanner.bVisible);
		// Refus d'un autre joueur : rien chez moi.
		Refused.Player = 3;
		V.OnGameEvent(Refused);
		V.Update(In);
		CHECK(!V.Frame().HeritageBanner.bVisible);
		// Refus vu par la colle sans bus (POC actuel : LastRefusal == 7).
		In.LastRefusal = static_cast<uint8_t>(Ct::CleanRefusal::ForbiddenZone);
		In.LastRefusalMs = In.NowMs;
		V.Update(In);
		CHECK(V.Frame().HeritageBanner.bVisible);

		// Scan : message, puis fiche de codex sobre pendant 15 s.
		const Ct::HeritageObject* Lm = nullptr;
		for (const Ct::HeritageObject& O : Objects) if (O.Key == "etage_descente") Lm = &O;
		CHECK(Lm != nullptr);
		if (!Lm) return;
		Ct::GameEvent Scan;
		Scan.Type = Ct::GameEventType::HeritageScanned;
		Scan.Player = 1;
		Scan.Value = 1;
		Scan.Ref = Lm->Object;
		V.OnGameEvent(Scan);
		In.NowMs += 100;
		V.Update(In);
		CHECK(V.Frame().Codex.bVisible);
		CHECK_TEXT(V.Frame().Codex.Title, "Étage de descente d'Eagle");
		CHECK(!Vz::HasMissingKey(V.Frame().Codex.Body, Vz::UiStrings::French(), &Resolver()));
		CHECK(!V.Frame().Toasts.empty());
		CHECK_TEXT(V.Frame().Toasts.front().Text, "Scan : +1 DP");
		In.NowMs += V.Settings.CodexMs;
		V.Update(In);
		CHECK(!V.Frame().Codex.bVisible);
		// Scan d'un collègue : un message, pas de fiche.
		Scan.Player = 4;
		V.OnGameEvent(Scan);
		V.Update(In);
		CHECK(!V.Frame().Codex.bVisible);
		CHECK_TEXT(V.Frame().Toasts.front().Text, "Un collègue a scanné : Étage de descente d'Eagle");
	}

	void TestToasts()
	{
		Pan::Economy::EconomyAuthority E(Catalog());
		Vz::VisorModel V(1);
		Vz::VisorInputs In;
		FillFromEconomy(E, In);
		In.Objective.bValid = true;
		In.Objective.View.Objective = Ct::KeyToId("obj_premier_depot");
		In.Objective.View.TitleKey = "obj_premier_depot";
		In.NowMs = 1000;
		V.Update(In);

		Ct::GameEvent Ev;
		Ev.Type = Ct::GameEventType::SaleCompleted;
		Ev.Value = 4;
		V.OnGameEvent(Ev);
		Ev.Value = 6;
		V.OnGameEvent(Ev);  // même instant : fusionné
		V.Update(In);
		CHECK(V.Frame().Toasts.size() == 1);
		CHECK_TEXT(V.Frame().Toasts.front().Text, "Vente : +10 CA");

		Ev = Ct::GameEvent();
		Ev.Type = Ct::GameEventType::ObjectiveCompleted;
		Ev.Ref = Ct::KeyToId("obj_premier_depot");
		V.OnGameEvent(Ev);
		Ev.Type = Ct::GameEventType::ToolUnlocked;
		Ev.Ref = static_cast<uint64_t>(Ct::ToolId::HandBroom);
		V.OnGameEvent(Ev);
		Ev.Type = Ct::GameEventType::FirstSquareMeter;
		V.OnGameEvent(Ev);
		V.Update(In);
		const std::vector<Vz::Toast>& T = V.Frame().Toasts;
		CHECK(T.size() == 3);  // au plus 3 à l'écran, le plus récent d'abord
		if (T.size() == 3)
		{
			CHECK_TEXT(T[0].Text, "Premier mètre carré nettoyé");
			CHECK_TEXT(T[1].Text, "Nouvel outil : Balayette");
			CHECK_TEXT(T[2].Text, "Objectif rempli : Videz une réserve au dépôt");
		}
		In.NowMs += V.Settings.ToastMs;
		V.Update(In);
		CHECK(V.Frame().Toasts.empty());

		// Vente après la fenêtre de fusion : nouveau message.
		Ev = Ct::GameEvent();
		Ev.Type = Ct::GameEventType::SaleCompleted;
		Ev.Value = 3;
		V.OnGameEvent(Ev);
		V.Update(In);
		CHECK_TEXT(V.Frame().Toasts.front().Text, "Vente : +3 CA");

		Ev.Type = Ct::GameEventType::PurchaseRefused;
		Ev.Player = 1;
		Ev.Value = static_cast<int64_t>(Ct::TxStatus::InsufficientFunds);
		Ev.Ref = NodeId("balayette");
		V.OnGameEvent(Ev);
		Ev.Type = Ct::GameEventType::PurchaseCompleted;
		V.OnGameEvent(Ev);
		Ev.Type = Ct::GameEventType::CleanedAreaMilestone;
		Ev.Ref = 100;
		V.OnGameEvent(Ev);
		V.Update(In);
		CHECK_TEXT(V.Frame().Toasts[0].Text, "Palier : 100,0 m² nettoyés par l'équipe");
		CHECK_TEXT(V.Frame().Toasts[1].Text, "Acheté : Balayette");
		CHECK_TEXT(V.Frame().Toasts[2].Text, "Achat refusé : fonds insuffisants");

		// Fin de la slice : bandeau.
		Ev = Ct::GameEvent();
		Ev.Type = Ct::GameEventType::MachineUnlocked;
		Ev.Ref = static_cast<uint64_t>(Ct::MachineId::RideOnScrubber);
		V.OnGameEvent(Ev);
		V.Update(In);
		CHECK(V.Frame().EndBanner.bVisible);
		CHECK_TEXT(V.Frame().EndBanner.Text, "Autolaveuse débloquée : l'équipe a terminé l'ère 0");

		// Sous-titre de P.É.N.É.L.O.P.E. pendant la ligne, puis plus rien.
		In.bHasLine = true;
		In.Line.TextKey = "pen_accueil";
		In.Line.StartMs = In.NowMs;
		In.Line.DurationMs = 5000;
		V.Update(In);
		CHECK(V.Frame().Line.bVisible);
		CHECK_TEXT(V.Frame().Line.Speaker, "P.É.N.É.L.O.P.E.");
		CHECK(!Vz::HasMissingKey(V.Frame().Line.Text, Vz::UiStrings::French(), &Resolver()));
		In.NowMs += 5000;
		V.Update(In);
		CHECK(!V.Frame().Line.bVisible);
	}

	void TestCells()
	{
		const Ct::Vec3d Where = Ct::FromLatLonHeight(0.67409, 23.47298, 0.0);
		const Ct::CellId Cell = Ct::CellIdAt(Where);
		const Ct::Vec3d Center = Vz::CellCenter(Cell);
		CHECK(Ct::CellIdAt(Center) == Cell);
		CHECK(std::fabs(std::sqrt(Center.X * Center.X + Center.Y * Center.Y + Center.Z * Center.Z) - Ct::kMoonRadiusM) < 1e-3);
		Ct::CellId Ids[8];
		int Dirs[8];
		const int Count = Vz::NeighborCellIds(Center, Cell, 1300.0, Ids, Dirs);
		CHECK(Count == 8);
		for (int I = 0; I < Count; ++I)
		{
			CHECK(Ids[I] != Cell);
			for (int J = 0; J < I; ++J) CHECK(Ids[I] != Ids[J]);
		}
		// La voisine du nord a une latitude plus grande.
		double Lat0, Lon0, H0, Lat1, Lon1, H1;
		Ct::ToLatLonHeight(Center, Lat0, Lon0, H0);
		Ct::ToLatLonHeight(Vz::CellCenter(Ids[0]), Lat1, Lon1, H1);
		CHECK(Dirs[0] == 0 && Lat1 > Lat0);

		// En ère 0 tout est sale autour : la ligne « voisine » reste cachée ; m², pas de %.
		Vz::VisorModel V(1);
		Vz::VisorInputs In;
		In.bHasTeam = true;
		In.TeamCleanedCm2 = 482000;
		In.bHasCell = true;
		In.Cell.Cell = Cell;
		In.Cell.CleanedCm2 = 482000;
		In.Cell.TotalCm2 = 15200000000LL;
		In.NumNeighbors = Count;
		for (int I = 0; I < Count; ++I)
		{
			In.Neighbors[I].View.Cell = Ids[I];
			In.Neighbors[I].View.TotalCm2 = 15200000000LL;
			In.Neighbors[I].Direction = Dirs[I];
		}
		V.Update(In);
		CHECK_TEXT(V.Frame().Team.Cell, "Cellule : 48,2 m² nettoyés sur 1,52 km²");
		CHECK(V.Frame().Team.Neighbor.IsEmpty());
		// Plus tard (ères suivantes) : cellule à 40 %, voisine de l'est à 0 %.
		In.Cell.CleanedCm2 = 15200000000LL * 4 / 10;
		for (int I = 0; I < Count; ++I) In.Neighbors[I].View.CleanedCm2 = Dirs[I] == 2 ? 0 : In.Cell.CleanedCm2;
		V.Update(In);
		CHECK_TEXT(V.Frame().Team.Neighbor, "Cellule voisine la plus sale : à l'est");
	}

	void TestAllKeysResolve()
	{
		// Une trame chargée de tout ce qui peut s'afficher : aucune clé manquante.
		Pan::Economy::EconomyAuthority E(Catalog());
		uint32_t Seq = 1;
		Sell(E, Seq, 5000);
		Vz::VisorModel V(1);
		const Pan::Heritage::HeritageCatalog Cat = Pan::Heritage::HeritageCatalog::LoadBuiltIn();
		std::vector<Ct::ForbiddenZone> Zones;
		std::vector<Ct::HeritageSite> Sites;
		std::vector<Ct::HeritageObject> Objects;
		Cat.GetForbiddenZones(Zones);
		Cat.GetSites(Sites);
		Cat.GetObjects(Objects);
		V.SetHeritage(Zones, Sites, Objects);
		Vz::VisorInputs In;
		FillFromEconomy(E, In);
		In.bHasPosition = true;
		In.Position = Zones[0].Center;
		In.Objective.bValid = true;
		In.Objective.View.Objective = Ct::KeyToId("obj_aspirateur");
		In.Objective.View.TitleKey = "obj_aspirateur";
		In.Objective.Marker = Vz::ObjectiveMarker::Matrix;
		In.Objective.TargetTool = Ct::ToolId::BackpackVacuum;
		In.bHasLine = true;
		In.Line.TextKey = "pen_accueil";
		In.bHasTeam = true;
		In.NumPlayers = 3;
		In.TeamCleanedCm2 = 1;
		In.bHasTool = true;
		In.Tool.Equipped = Ct::ToolId::Toothbrush;
		In.Tool.ReserveG = 40;
		In.Tool.ReserveCapacityG = 40;
		for (Ct::GameEventType T : { Ct::GameEventType::FirstSquareMeter, Ct::GameEventType::MachineUnlocked, Ct::GameEventType::PlayerJoined })
		{
			Ct::GameEvent Ev;
			Ev.Type = T;
			Ev.Value = 3;
			Ev.Ref = 1;
			V.OnGameEvent(Ev);
		}
		Ct::GameEvent Scan;
		Scan.Type = Ct::GameEventType::HeritageScanned;
		Scan.Player = 1;
		Scan.Value = 1;
		Scan.Ref = Objects[0].Object;
		V.OnGameEvent(Scan);
		V.ToggleMatrix();
		V.Update(In);
		std::vector<const Vz::VisorText*> Texts;
		CollectTexts(V.Frame(), Texts);
		CHECK(Texts.size() > 60);
		for (const Vz::VisorText* T : Texts)
		{
			if (Vz::HasMissingKey(*T, Vz::UiStrings::French(), &Resolver()))
			{
				++Failures;
				std::printf("ÉCHEC : clé manquante dans « %s »\n", Vz::Render(*T, Vz::UiStrings::French(), &Resolver()).c_str());
			}
		}
		CHECK(V.Frame().Matrix.bOpen && V.Frame().Codex.bVisible && V.Frame().HeritageBanner.bVisible && V.Frame().EndBanner.bVisible);
	}

	void TestUpdateCost()
	{
		// Critère : l'interface coûte moins de 0,5 ms par trame. Le cœur est mis à
		// jour 10 fois par seconde ; on mesure ici une mise à jour complète, Matrice ouverte.
		Pan::Economy::EconomyAuthority E(Catalog());
		Vz::VisorModel V(1);
		const Pan::Heritage::HeritageCatalog Cat = Pan::Heritage::HeritageCatalog::LoadBuiltIn();
		std::vector<Ct::ForbiddenZone> Zones;
		std::vector<Ct::HeritageSite> Sites;
		std::vector<Ct::HeritageObject> Objects;
		Cat.GetForbiddenZones(Zones);
		Cat.GetSites(Sites);
		Cat.GetObjects(Objects);
		V.SetHeritage(Zones, Sites, Objects);
		Vz::VisorInputs In;
		FillFromEconomy(E, In);
		In.bHasPosition = true;
		In.Position = Zones[0].Center;
		In.bHasTeam = true;
		In.bHasTool = true;
		In.Objective.bValid = true;
		In.Objective.Marker = Vz::ObjectiveMarker::Matrix;
		V.ToggleMatrix();
		// Meilleur de 5 lots : la mesure ne doit pas dépendre de la charge de la machine de CI.
		const int Runs = 400;
		double Ms = 1e9;
		for (int Batch = 0; Batch < 5; ++Batch)
		{
			const auto T0 = std::chrono::steady_clock::now();
			for (int I = 0; I < Runs; ++I)
			{
				const int64_t Step = Batch * Runs + I;
				In.NowMs = Step * 100;
				In.TeamCleanedCm2 = Step * 50;
				V.Update(In);
			}
			const double BatchMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - T0).count() / Runs;
			if (BatchMs < Ms) Ms = BatchMs;
		}
		std::printf("Mise à jour du cœur de la visière (Matrice ouverte) : %.4f ms\n", Ms);
		CHECK(Ms < 0.25);  // budget du cœur : la moitié des 0,5 ms de l'interface, le reste pour Slate
	}
}

int main()
{
	TestTexts();
	TestFormats();
	TestRateMeter();
	TestNextPurchaseAndMatrix();
	TestEndOfMatrix();
	TestObjectiveAndTeam();
	TestFirstMinuteHint();
	TestHeritage();
	TestToasts();
	TestCells();
	TestAllKeysResolve();
	TestUpdateCost();
	std::printf("%d vérifications, %d échecs\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
