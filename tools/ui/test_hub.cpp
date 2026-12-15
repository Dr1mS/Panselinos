// Pansélinos - Visière du hub (lot E0-20) : tests hors moteur.
//
// Vérifie, branchés sur les vrais cœurs : économie (E0-4) et Data/Balance/ere0.json
// (E0-5), QG évolutif (E0-18) et Data/Hq/qg_ere0.json, chiffres de la carte
// (E0-19), patrimoine (E0-8), et le pas de tir (E0-16) s'il est sur la branche :
// - formats (comptes à rebours, Crédits attendus, pourcentage de la Lune, caps) ;
// - boussole : graduations, repères dans le champ, au bord ou masqués, étiquettes
//   sans chevauchement, point de vente qui clignote quand la réserve est pleine,
//   objectif sur la boussole au lieu du texte « 230 m au nord-est » ;
// - achat au mur d'équipement : Tab consulte et marque partout, on n'achète
//   qu'au mur, en 2 actions (E, Acheter) ; le mur suit le QG (capsule de
//   l'équipe, puis hall) ;
// - livraison en route, jauge du pas de tir, silo engorgé, messages ;
// - mur d'équipement (silhouettes avec prix, améliorations sous l'outil) ;
// - écran de l'Indice (m², % de la Lune, reste, contrats, collaborateur du mois) ;
// - aucune clé de texte manquante dans tout ce qui s'affiche.
//
//   test_visor_hub [--trames f.json]   écrit aussi des trames pour tools/ui/maquette_hub.py
#include "visor_test_support.h"

#include "Heritage/PanHeritageCatalog.h"
#include "Hq/PanHq.h"
#include "Map/PanMapText.h"
#include "UI/PanHubScreens.h"
#include "UI/PanHubVisorLaunch.h"
#include "UI/PanHubVisorSources.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace
{
	namespace Ct = Pan::Contracts;
	namespace Vz = Pan::Visor;
	namespace Hq = Pan::Hq;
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

	std::string SpacesOnly(const std::string& In)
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

	const TableResolver& Resolver()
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

	std::string Txt(const Vz::VisorText& T)
	{
		return SpacesOnly(Vz::Render(T, Vz::UiStrings::French(), &Resolver()));
	}

#define CHECK_TEXT(Text, Expected) \
	do \
	{ \
		++Checks; \
		const std::string Got_ = Txt(Text); \
		if (Got_ != std::string(Expected)) \
		{ \
			++Failures; \
			std::printf("ÉCHEC %s:%d : « %s » au lieu de « %s »\n", __FILE__, __LINE__, Got_.c_str(), std::string(Expected).c_str()); \
		} \
	} while (0)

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

	const Hq::HqData& HqConfig()
	{
		static Hq::HqData D;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			bLoaded = true;
			std::string Text;
			std::string Error;
			if (!ReadFile(VISOR_HQ, Text) || !Hq::LoadHqData(Text, D, Error)) std::printf("ÉCHEC : QG illisible (%s)\n", Error.c_str());
		}
		return D;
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

	const Ct::Vec3d& Apollo11()
	{
		static const Ct::Vec3d P = Ct::FromLatLonHeight(0.67416, 23.47314, 0.0);
		return P;
	}

	/** Point à East, North mètres d'Origin dans son plan tangent. */
	Ct::Vec3d Offset(const Ct::Vec3d& Origin, double EastM, double NorthM)
	{
		Ct::Vec3d E, N, U;
		Ct::LocalFrameAt(Origin, E, N, U);
		return { Origin.X + EastM * E.X + NorthM * N.X, Origin.Y + EastM * E.Y + NorthM * N.Y, Origin.Z + EastM * E.Z + NorthM * N.Z };
	}

	/** Sonde qui dit tout propre (le QG pose ses modules dès que la coque est là). */
	struct CleanProbe final : Hq::IFootprintProbe
	{
		Ct::Permil CleanPermil(const Ct::Vec3d&, double) const override { return 1000; }
	};

	/** Tous les textes d'une trame, hub compris. */
	void CollectAll(const Vz::VisorFrame& F, std::vector<const Vz::VisorText*>& Out)
	{
		CollectTexts(F, Out);
		auto Add = [&Out](const Vz::VisorText& T) { if (!T.IsEmpty()) Out.push_back(&T); };
		Add(F.Team.MoonShare);
		for (const Vz::CompassTick& T : F.Compass.Ticks) Add(T.Label);
		for (const Vz::CompassMark& M : F.Compass.Marks) Add(M.Label);
		Add(F.Delivery.Label); Add(F.Delivery.Flight); Add(F.Delivery.Eta); Add(F.Delivery.More); Add(F.Delivery.Pad); Add(F.Delivery.Silo);
		Add(F.Matrix.WallHint); Add(F.Matrix.MarkLabel);
	}

	int MissingKeys(const std::vector<const Vz::VisorText*>& Texts)
	{
		int Missing = 0;
		for (const Vz::VisorText* T : Texts)
		{
			if (Vz::HasMissingKey(*T, Vz::UiStrings::French(), &Resolver()))
			{
				++Missing;
				std::printf("clé manquante : %s\n", Vz::Render(*T, Vz::UiStrings::French(), &Resolver()).c_str());
			}
		}
		return Missing;
	}

	const Vz::CompassMark* FindMark(const Vz::VisorFrame& F, Vz::CompassKind Kind, uint64_t Id = 0)
	{
		for (const Vz::CompassMark& M : F.Compass.Marks)
		{
			if (M.Kind == Kind && (Id == 0 || M.Id == Id)) return &M;
		}
		return nullptr;
	}

	// ------------------------------------------------------------------------
	// Trames pour la maquette (JSON très simple, textes déjà rendus).
	// ------------------------------------------------------------------------

	std::string Json(const std::string& S)
	{
		std::string O = "\"";
		for (char C : S)
		{
			if (C == '"' || C == '\\') { O += '\\'; O += C; }
			else if (C == '\n') O += "\\n";
			else O += C;
		}
		return O + "\"";
	}

	std::string J(const Vz::VisorText& T) { return Json(T.IsEmpty() ? std::string() : Vz::Render(T, Vz::UiStrings::French(), &Resolver())); }

	const char* ToneName(Vz::Tone T)
	{
		switch (T)
		{
		case Vz::Tone::Dim: return "dim";
		case Vz::Tone::Good: return "bon";
		case Vz::Tone::Warning: return "alerte";
		case Vz::Tone::Heritage: return "patrimoine";
		case Vz::Tone::Accent: return "accent";
		case Vz::Tone::Amber: return "ambre";
		default: return "normal";
		}
	}

	std::string FrameJson(const char* Name, const Vz::VisorFrame& F)
	{
		std::string O = "{\"nom\":" + Json(Name);
		O += ",\"objectif\":{\"visible\":" + std::string(F.Objective.bVisible ? "true" : "false") + ",\"titre\":" + J(F.Objective.Title)
			+ ",\"progression\":" + J(F.Objective.Progress) + ",\"barre\":" + (F.Objective.bProgressBar ? "true" : "false")
			+ ",\"permil\":" + std::to_string(F.Objective.ProgressPermil) + ",\"repere\":" + J(F.Objective.Marker)
			+ ",\"ton_repere\":" + Json(ToneName(F.Objective.MarkerTone)) + "}";
		O += ",\"equipe\":{\"titre\":" + J(F.Team.Label) + ",\"debit\":" + J(F.Team.TeamRate) + ",\"vous\":" + J(F.Team.OwnRate)
			+ ",\"total\":" + J(F.Team.TeamTotal) + ",\"lune\":" + J(F.Team.MoonShare) + "}";
		O += ",\"outil\":{\"nom\":" + J(F.ToolPanel.ToolName) + ",\"titre\":" + J(F.ToolPanel.Label) + ",\"reserve\":" + J(F.ToolPanel.Reserve)
			+ ",\"permil\":" + std::to_string(F.ToolPanel.ReservePermil) + ",\"ton\":" + Json(ToneName(F.ToolPanel.ReserveTone))
			+ ",\"aide\":" + J(F.ToolPanel.Hint) + "}";
		O += ",\"portefeuille\":{\"credits\":" + J(F.Wallet.Credits) + ",\"autres\":" + J(F.Wallet.Others) + ",\"achat\":" + J(F.Wallet.NextPurchase)
			+ ",\"ton_achat\":" + Json(ToneName(F.Wallet.NextTone)) + "}";
		O += ",\"livraison\":{\"visible\":" + std::string(F.Delivery.bVisible ? "true" : "false") + ",\"titre\":" + J(F.Delivery.Label)
			+ ",\"fusee\":" + J(F.Delivery.Flight) + ",\"arrivee\":" + J(F.Delivery.Eta) + ",\"autres\":" + J(F.Delivery.More)
			+ ",\"pas_de_tir\":" + J(F.Delivery.Pad) + ",\"jauge\":" + (F.Delivery.bPadGauge ? "true" : "false")
			+ ",\"permil\":" + std::to_string(F.Delivery.PadPermil) + ",\"silo\":" + J(F.Delivery.Silo) + "}";
		O += ",\"sous_titre\":{\"visible\":" + std::string(F.Line.bVisible ? "true" : "false") + ",\"qui\":" + J(F.Line.Speaker) + ",\"texte\":" + J(F.Line.Text) + "}";
		O += ",\"aide\":" + J(F.KeyHint);
		O += ",\"messages\":[";
		for (size_t I = 0; I < F.Toasts.size(); ++I)
			O += (I ? "," : "") + std::string("{\"texte\":") + J(F.Toasts[I].Text) + ",\"ton\":" + Json(ToneName(F.Toasts[I].ToastTone)) + "}";
		O += "]";
		O += ",\"boussole\":{\"visible\":" + std::string(F.Compass.bVisible ? "true" : "false") + ",\"cap\":" + std::to_string(F.Compass.HeadingDeg)
			+ ",\"graduations\":[";
		for (size_t I = 0; I < F.Compass.Ticks.size(); ++I)
		{
			const Vz::CompassTick& T = F.Compass.Ticks[I];
			O += (I ? "," : "") + std::string("{\"x\":") + std::to_string(T.X) + ",\"cardinal\":" + (T.bCardinal ? "true" : "false")
				+ ",\"texte\":" + J(T.Label) + "}";
		}
		O += "],\"reperes\":[";
		for (size_t I = 0; I < F.Compass.Marks.size(); ++I)
		{
			const Vz::CompassMark& M = F.Compass.Marks[I];
			O += (I ? "," : "") + std::string("{\"type\":") + std::to_string(static_cast<int>(M.Kind)) + ",\"x\":" + std::to_string(M.X)
				+ ",\"bord\":" + (M.bClamped ? "true" : "false") + ",\"texte\":" + J(M.Label) + ",\"ton\":" + Json(ToneName(M.MarkTone))
				+ ",\"couleur\":" + std::to_string(M.ColorIndex) + ",\"gros\":" + (M.bLarge ? "true" : "false")
				+ ",\"clignote\":" + (M.bPulse ? "true" : "false") + ",\"etiquette\":" + (M.bLabel ? "true" : "false")
				+ ",\"ligne\":" + std::to_string(M.Row) + "}";
		}
		O += "]}";
		const Vz::MatrixScreen& M = F.Matrix;
		O += ",\"matrice\":{\"ouverte\":" + std::string(M.bOpen ? "true" : "false") + ",\"titre\":" + J(M.Title) + ",\"solde\":" + J(M.Balance)
			+ ",\"mur\":" + J(M.WallHint) + ",\"consulter\":" + (M.bConsultOnly ? "true" : "false") + ",\"acheter\":" + J(M.BuyLabel)
			+ ",\"peut_acheter\":" + (M.bCanBuySelected ? "true" : "false") + ",\"marquer\":" + J(M.MarkLabel)
			+ ",\"fermer\":" + J(M.CloseHint) + ",\"lignes\":[";
		for (size_t I = 0; I < M.Rows.size(); ++I)
		{
			const Vz::MatrixRow& R = M.Rows[I];
			O += (I ? "," : "") + std::string("{\"nom\":") + J(R.Name) + ",\"effet\":" + J(R.Effect) + ",\"cout\":" + J(R.Cost)
				+ ",\"etat\":" + J(R.Status) + ",\"ton\":" + Json(ToneName(R.StatusTone)) + ",\"conseille\":" + (R.bHighlighted ? "true" : "false")
				+ ",\"choisi\":" + (R.bSelected ? "true" : "false") + ",\"marque\":" + (R.bMarked ? "true" : "false")
				+ ",\"acquis\":" + (R.State == Ct::MatrixNodeState::Purchased ? "true" : "false") + "}";
		}
		O += "]}}";
		return O;
	}

	std::string WallJson(const Vz::WallFrame& W)
	{
		std::string O = "{\"titre\":" + J(W.Title) + ",\"sous_titre\":" + J(W.Subtitle) + ",\"solde\":" + J(W.Balance) + ",\"pied\":" + J(W.Footer)
			+ ",\"groupes\":[" + J(W.GroupTitles[0]) + "," + J(W.GroupTitles[1]) + "," + J(W.GroupTitles[2]) + "],\"crochets\":[";
		for (size_t I = 0; I < W.Items.size(); ++I)
		{
			const Vz::WallItem& It = W.Items[I];
			O += (I ? "," : "") + std::string("{\"cle\":") + Json(It.Key) + ",\"groupe\":" + std::to_string(static_cast<int>(It.Group))
				+ ",\"nom\":" + J(It.Name) + ",\"prix\":" + J(It.Price) + ",\"etat\":" + J(It.Status) + ",\"ton\":" + Json(ToneName(It.StatusTone))
				+ ",\"silhouette\":" + (It.bSilhouette ? "true" : "false") + ",\"conseille\":" + (It.bHighlighted ? "true" : "false")
				+ ",\"service\":" + (It.bInService ? "true" : "false") + ",\"ameliorations\":[";
			for (size_t K = 0; K < It.Upgrades.size(); ++K)
			{
				const Vz::WallUpgrade& U = It.Upgrades[K];
				O += (K ? "," : "") + std::string("{\"nom\":") + J(U.Name) + ",\"cout\":" + J(U.Cost) + ",\"etat\":" + J(U.Status)
					+ ",\"ton\":" + Json(ToneName(U.StatusTone)) + ",\"conseille\":" + (U.bHighlighted ? "true" : "false") + "}";
			}
			O += "]}";
		}
		return O + "]}";
	}

	std::string IndexJson(const Vz::IndexFrame& F)
	{
		return "{\"titre\":" + J(F.Title) + ",\"aire\":" + J(F.Area) + ",\"lune\":" + J(F.MoonShare) + ",\"reste\":" + J(F.Remaining)
			+ ",\"debit\":" + J(F.Rate) + ",\"contrat_titre\":" + J(F.ObjectiveLabel) + ",\"contrat\":" + J(F.ObjectiveTitle)
			+ ",\"progression\":" + J(F.ObjectiveProgress) + ",\"permil\":" + std::to_string(F.ObjectivePermil) + ",\"contrats\":" + J(F.Contracts)
			+ ",\"investissement\":" + J(F.NextPurchase) + ",\"fusees\":" + J(F.Rockets) + ",\"en_vol\":" + J(F.RocketsInFlight)
			+ ",\"collaborateur_titre\":" + J(F.EmployeeLabel) + ",\"collaborateur\":" + J(F.EmployeeName) + ",\"detail\":" + J(F.EmployeeDetail)
			+ ",\"rh\":" + J(F.EmployeeQuip) + ",\"slogan\":" + J(F.Slogan) + ",\"asterisque\":" + J(F.Disclaimer) + "}";
	}

	std::vector<std::string> FramesOut;
	std::string WallOut;
	std::string IndexOut;

	// ------------------------------------------------------------------------

	void TestFormats()
	{
		CHECK_TEXT(Vz::DurationText(88000), "1:28");
		CHECK_TEXT(Vz::DurationText(87001), "1:28");  // compte à rebours : seconde supérieure
		CHECK_TEXT(Vz::DurationText(5000), "0:05");
		CHECK_TEXT(Vz::DurationText(0), "0:00");
		CHECK_TEXT(Vz::DurationText(-300), "0:00");
		CHECK_TEXT(Vz::DurationText(725000), "12:05");
		CHECK_TEXT(Vz::CreditsForPayload(25, 100), "2,5 CA");
		CHECK_TEXT(Vz::CreditsForPayload(10000, 100), "1 000 CA");
		CHECK_TEXT(Vz::CreditsForPayload(500, 100), "50 CA");
		CHECK_TEXT(Vz::RocketName("fusee_gros_porteur"), "Gros-porteur");
		CHECK_TEXT(Vz::RocketName("fusee_colis"), "Colis");
		CHECK_TEXT(Vz::MachineName(static_cast<Ct::MachineId>(3)), "Fusée Cargo");
		// Pourcentage de la Lune : mêmes chiffres que la carte (E0-19).
		const Ct::AreaCm2 TenThousandM2 = 10000LL * Ct::kCm2PerM2;
		CHECK(Txt(Vz::MoonShareText(TenThousandM2)) == SpacesOnly(Pan::Map::FormatMoonPercent(TenThousandM2)));
		CHECK_TEXT(Vz::MoonShareText(TenThousandM2), "0,000 000 026 362 %");
		CHECK_TEXT(Vz::MoonShareText(0), "0,000 000 000 000 %");
		// Caps.
		const Ct::Vec3d O = Apollo11();
		CHECK(std::fabs(Vz::BearingDeg(O, Offset(O, 0, 100)) - 0.0) < 0.01);
		CHECK(std::fabs(Vz::BearingDeg(O, Offset(O, 100, 0)) - 90.0) < 0.01);
		CHECK(std::fabs(Vz::BearingDeg(O, Offset(O, 0, -100)) - 180.0) < 0.01);
		CHECK(std::fabs(Vz::BearingDeg(O, Offset(O, -100, 0)) - 270.0) < 0.01);
		CHECK(std::fabs(Vz::WrapDeg(270.0) - (-90.0)) < 1e-9);
		CHECK(std::fabs(Vz::WrapDeg(-180.0) - 180.0) < 1e-9);
		CHECK(std::fabs(Vz::WrapDeg(540.0) - 180.0) < 1e-9);
	}

	Vz::VisorInputs BaseInputs(const Ct::Vec3d& Where, double Heading)
	{
		Vz::VisorInputs In;
		In.NowMs = 600000;
		In.bHasPosition = true;
		In.Position = Where;
		In.bHasHeading = true;
		In.HeadingDeg = Heading;
		In.bHasTeam = true;
		In.TeamCleanedCm2 = 8400LL * Ct::kCm2PerM2;
		In.NumPlayers = 4;
		In.bHasTool = true;
		In.Tool.Equipped = Ct::ToolId::HandBroom;
		In.Tool.ReserveG = 120;
		In.Tool.ReserveCapacityG = 600;
		In.Tool.PlayerCleanedCm2 = 2000LL * Ct::kCm2PerM2;
		return In;
	}

	void TestCompass()
	{
		const Ct::Vec3d O = Apollo11();
		Vz::VisorModel V(1);

		// QG à 14 m au nord-est, dépôt avancé à 390 m au sud-est, Léa devant, Malik derrière.
		Vz::VisorInputs In = BaseInputs(O, 0.0);
		Vz::CompassMarkerInput HqM;
		HqM.Kind = Vz::CompassKind::Hq;
		HqM.Id = 11;
		HqM.Where = Offset(O, 9.9, 9.9);
		In.Markers.push_back(HqM);
		Vz::CompassMarkerInput Dep;
		Dep.Kind = Vz::CompassKind::ForwardDepot;
		Dep.Id = 12;
		Dep.Where = Offset(O, 275.8, -275.8);
		In.Markers.push_back(Dep);
		Vz::CompassMarkerInput Lea;
		Lea.Kind = Vz::CompassKind::Teammate;
		Lea.Id = 2;
		Lea.Where = Offset(O, -30, 40);
		Lea.Name = Vz::Literal("Léa");
		Lea.ColorIndex = 1;
		In.Markers.push_back(Lea);
		Vz::CompassMarkerInput Malik = Lea;
		Malik.Id = 3;
		Malik.Name = Vz::Literal("Malik");
		Malik.Where = Offset(O, 0, -50);
		In.Markers.push_back(Malik);
		Vz::CompassMarkerInput Far = Lea;
		Far.Id = 4;
		Far.Name = Vz::Literal("Yuki");
		Far.Where = Offset(O, -300, 300);
		In.Markers.push_back(Far);
		V.Update(In);
		const Vz::VisorFrame& F = V.Frame();
		CHECK(F.Compass.bVisible);
		CHECK(F.Compass.Ticks.size() == 13);  // -90° à +90° tous les 15°
		bool bNorthCentered = false;
		for (const Vz::CompassTick& T : F.Compass.Ticks)
		{
			if (T.BearingDeg == 0) bNorthCentered = std::fabs(T.X) < 1e-9 && T.bCardinal && Txt(T.Label) == "N";
		}
		CHECK(bNorthCentered);
		const Vz::CompassMark* H = FindMark(F, Vz::CompassKind::Hq);
		CHECK(H && std::fabs(H->X - 0.5) < 0.01 && !H->bClamped);
		CHECK(H && Txt(H->Label) == "QG · 14 m");
		CHECK(H && H->MarkTone == Vz::Tone::Amber);
		const Vz::CompassMark* D = FindMark(F, Vz::CompassKind::ForwardDepot);
		CHECK(!D);  // au sud-est, hors du champ de 180° : seul le QG reste au bord
		const Vz::CompassMark* L = FindMark(F, Vz::CompassKind::Teammate, 2);
		CHECK(L && Txt(L->Label) == "Léa" && L->ColorIndex == 1 && L->X < 0.0);
		CHECK(!FindMark(F, Vz::CompassKind::Teammate, 3));  // derrière : masqué
		const Vz::CompassMark* Y = FindMark(F, Vz::CompassKind::Teammate, 4);
		CHECK(Y && Txt(Y->Label) == "Yuki · 420 m");  // loin : la distance s'ajoute au nom

		// Demi-tour : le QG reste collé au bord, le dépôt avancé entre dans le champ.
		In.HeadingDeg = 180.0;
		V.Update(In);
		H = FindMark(V.Frame(), Vz::CompassKind::Hq);
		CHECK(H && H->bClamped && H->X == -1.0);
		D = FindMark(V.Frame(), Vz::CompassKind::ForwardDepot);
		CHECK(D && Txt(D->Label) == "Dépôt avancé · 390 m" && std::fabs(D->X - (-0.5)) < 0.01);
		CHECK(FindMark(V.Frame(), Vz::CompassKind::Teammate, 3));

		// Réserve pleine : le point de vente le plus proche grossit et clignote, la consigne ne donne plus de distance.
		In.HeadingDeg = 0.0;
		In.Tool.ReserveG = 600;
		V.Update(In);
		H = FindMark(V.Frame(), Vz::CompassKind::Hq);
		CHECK(H && H->bPulse && H->bLarge);
		CHECK_TEXT(V.Frame().ToolPanel.Hint, "Réserve pleine : videz-la dans la trémie (E)");
		In.Tool.ReserveG = 120;

		// Étiquettes : deux repères presque au même endroit ne se chevauchent pas.
		Vz::VisorInputs Crowd = BaseInputs(O, 0.0);
		for (int I = 0; I < 3; ++I)
		{
			Vz::CompassMarkerInput M;
			M.Kind = Vz::CompassKind::Teammate;
			M.Id = 20u + static_cast<uint64_t>(I);
			M.Name = Vz::Literal(I == 0 ? "Sam" : I == 1 ? "Léa" : "Yuki");
			M.Where = Offset(O, 1.0 * I, 60.0);
			Crowd.Markers.push_back(M);
		}
		V.Update(Crowd);
		int Row0 = 0, Row1 = 0, Hidden = 0;
		for (const Vz::CompassMark& M : V.Frame().Compass.Marks)
		{
			if (!M.bLabel) ++Hidden;
			else if (M.Row == 0) ++Row0;
			else ++Row1;
		}
		CHECK(Row0 == 1 && Row1 == 1 && Hidden == 1);

		// Capsule en approche : compte à rebours.
		Vz::VisorInputs Cap = BaseInputs(O, 0.0);
		Vz::CompassMarkerInput C;
		C.Kind = Vz::CompassKind::Capsule;
		C.Id = 1;
		C.Where = Offset(O, -20, 30);
		C.EtaMs = Cap.NowMs + 160000;
		Cap.Markers.push_back(C);
		Vz::CompassMarkerInput St;
		St.Kind = Vz::CompassKind::Station;
		St.Id = 99;
		St.Where = Offset(O, 0, 5000);
		St.Where.Z += 0.0;
		St.bNoDistance = true;
		Cap.Markers.push_back(St);
		V.Update(Cap);
		const Vz::CompassMark* CM = FindMark(V.Frame(), Vz::CompassKind::Capsule);
		CHECK(CM && Txt(CM->Label) == "Capsule · 2:40" && CM->MarkTone == Vz::Tone::Accent);
		const Vz::CompassMark* SM = FindMark(V.Frame(), Vz::CompassKind::Station);
		CHECK(SM && Txt(SM->Label) == "Station Albédo");

		// Sans cap (POC sans boussole) : pas de boussole, comme la visière d'E0-7.
		Vz::VisorInputs NoHeading = In;
		NoHeading.bHasHeading = false;
		V.Update(NoHeading);
		CHECK(!V.Frame().Compass.bVisible);
	}

	void TestObjectiveOnCompass()
	{
		const Ct::Vec3d O = Apollo11();
		Vz::VisorModel V(1);
		Vz::VisorInputs In = BaseInputs(O, 45.0);
		In.Objective.bValid = true;
		In.Objective.View.Objective = 7;
		In.Objective.View.TitleKey = "obj_premier_depot";
		In.Objective.View.bHasMarker = true;
		In.Objective.View.Marker = Offset(O, 162.6, 162.6);
		In.Objective.Marker = Vz::ObjectiveMarker::World;
		V.Update(In);
		CHECK(V.Frame().Objective.Marker.IsEmpty());  // la boussole remplace « 230 m au nord-est »
		CHECK(V.Frame().Objective.bWorldMarker);
		const Vz::CompassMark* M = FindMark(V.Frame(), Vz::CompassKind::Objective);
		CHECK(M && std::fabs(M->X) < 0.01 && M->bLarge && M->MarkTone == Vz::Tone::Accent);
		CHECK(M && Txt(M->Label) == "Objectif · 230 m");
		// Derrière soi : l'objectif reste au bord.
		In.HeadingDeg = 225.0;
		V.Update(In);
		M = FindMark(V.Frame(), Vz::CompassKind::Objective);
		CHECK(M && M->bClamped);
		// Sans boussole : le texte d'E0-7 revient.
		In.bHasHeading = false;
		V.Update(In);
		CHECK_TEXT(V.Frame().Objective.Marker, "Repère : 230 m au nord-est");
	}

	void TestHeritageOnCompass()
	{
		const Pan::Heritage::HeritageCatalog Cat = Pan::Heritage::HeritageCatalog::LoadBuiltIn();
		std::vector<Ct::ForbiddenZone> Zones;
		std::vector<Ct::HeritageSite> Sites;
		std::vector<Ct::HeritageObject> Objects;
		Cat.GetForbiddenZones(Zones);
		Cat.GetSites(Sites);
		Cat.GetObjects(Objects);
		CHECK(!Sites.empty());
		if (Sites.empty()) return;
		Vz::VisorModel V(1);
		V.SetHeritage(Zones, Sites, Objects);
		const Ct::Vec3d From = Offset(Sites[0].Center, 0, -600);
		V.Update(BaseInputs(From, 0.0));
		const Vz::CompassMark* M = FindMark(V.Frame(), Vz::CompassKind::Heritage);
		CHECK(M && M->MarkTone == Vz::Tone::Heritage && std::fabs(M->X) < 0.01);
		CHECK(M && Txt(M->Label) == "Base Tranquillité (Apollo 11) · 600 m");
		// Au-delà de 3 km : rien.
		V.Update(BaseInputs(Offset(Sites[0].Center, 0, -3500), 0.0));
		CHECK(!FindMark(V.Frame(), Vz::CompassKind::Heritage));
	}

	void TestWallPurchase()
	{
		const Ct::Vec3d O = Apollo11();
		const Hq::HqData& D = HqConfig();
		Hq::HqAuthority Q(D, nullptr);
		const Hq::DepotId MainDepot = Ct::KeyToId("depot_tranquillite");
		const Hq::HqId QgId = Q.AddHq(D.HqKeyText, O, MainDepot, 0);
		CHECK(QgId != 0);
		CleanProbe Probe;
		Q.Tick(0, Probe);

		// Avant le hall : le mur est le panneau de la capsule de l'équipe.
		Ct::Vec3d Wall;
		CHECK(Vz::WallPointOf(Q, QgId, Wall));
		const Hq::HqSite* Site = Q.FindHq(QgId);
		const Hq::SlotDef* TeamCap = D.FindSlot(Ct::KeyToId("capsule_equipe"));
		CHECK(Site && TeamCap && Ct::DistanceM(Wall, Q.SlotWorld(*Site, *TeamCap)) < 0.01);
		CHECK(Vz::HomeHqOf(Q, 1) == QgId);

		std::vector<Vz::CompassMarkerInput> Markers;
		Vz::AppendHqMarkers(Q, Markers);
		CHECK(Markers.size() == 1 && Markers[0].Kind == Vz::CompassKind::Hq && Markers[0].Id == MainDepot);

		Pan::Economy::EconomyAuthority E(Catalog());
		uint32_t Seq = 1;
		CHECK(Sell(E, Seq, 1600).IsAccepted());  // 160 CA : la balayette (150 CA) est payable

		Vz::VisorModel V(1);
		auto Inputs = [&](const Ct::Vec3d& Where, Ct::GameTimeMs Now)
		{
			Vz::VisorInputs In = BaseInputs(Where, 0.0);
			In.NowMs = Now;
			FillFromEconomy(E, In);
			In.Markers.clear();
			Vz::AppendHqMarkers(Q, In.Markers);
			In.bHasWall = Vz::WallPointOf(Q, Vz::HomeHqOf(Q, 1), In.Wall);
			return In;
		};

		// Loin du mur (230 m) : la Matrice se consulte et se marque, mais ne s'achète pas.
		const Ct::Vec3d Away = Offset(Wall, 0, -230);
		V.Update(Inputs(Away, 1000));
		CHECK(!V.IsAtWall() && V.HasWall());
		CHECK_TEXT(V.Frame().Wallet.NextPurchase, "Prochain achat : Balayette · disponible au QG");
		CHECK_TEXT(V.Frame().KeyHint, "Tab : consulter la Matrice (Balayette disponible au QG)");
		V.ToggleMatrix();
		V.Update(Inputs(Away, 1100));
		const Vz::MatrixScreen& M = V.Frame().Matrix;
		CHECK(M.bOpen && M.bConsultOnly && !M.bCanBuySelected && M.bCanMarkSelected);
		CHECK_TEXT(M.WallHint, "Achat au mur d'équipement du QG · 230 m");
		CHECK_TEXT(M.MarkLabel, "Marquer");
		Ct::TxRequest Tx;
		CHECK(!V.ConfirmPurchase(Seq, Tx));

		// Marquer un autre nœud (le balai-brosse, encore verrouillé) : il devient le prochain achat affiché.
		CHECK(V.SelectNode(Ct::KeyToId("balai_brosse")));
		CHECK(V.MarkSelected());
		V.Update(Inputs(Away, 1200));
		CHECK(V.GetMarkedNode() == Ct::KeyToId("balai_brosse"));
		CHECK_TEXT(V.Frame().Matrix.MarkLabel, "Retirer la marque");
		bool bRowMarked = false;
		for (const Vz::MatrixRow& R : V.Frame().Matrix.Rows) bRowMarked = bRowMarked || (R.bMarked && R.Node == Ct::KeyToId("balai_brosse"));
		CHECK(bRowMarked);
		FramesOut.push_back(FrameJson("consulter", V.Frame()));
		CHECK(Txt(V.Frame().Wallet.NextPurchase).rfind("Achat marqué : Balai-brosse industriel · il manque", 0) == 0);
		// Le retirer : le conseil d'E0-7 revient.
		CHECK(V.MarkSelected());
		V.Update(Inputs(Away, 1300));
		CHECK(V.GetMarkedNode() == 0);
		V.CloseMatrix();

		// Au mur : E ouvre la Matrice prête à acheter, « Acheter » achète. 2 actions.
		V.Update(Inputs(Away, 1400));
		CHECK(!V.OpenAtWall());
		const Ct::Vec3d AtWall = Offset(Wall, 2.0, 0.0);
		V.Update(Inputs(AtWall, 2000));
		CHECK(V.IsAtWall());
		CHECK_TEXT(V.Frame().KeyHint, "E : mur d'équipement");
		CHECK(V.OpenAtWall());
		V.Update(Inputs(AtWall, 2100));
		CHECK(V.Frame().Matrix.bOpen && !V.Frame().Matrix.bConsultOnly && V.Frame().Matrix.bCanBuySelected);
		CHECK_TEXT(V.Frame().Matrix.WallHint, "Mur d'équipement : achat possible");
		CHECK(V.ConfirmPurchase(Seq, Tx));
		CHECK(V.ActionsSinceOpen() == 2);
		CHECK(Tx.Kind == Ct::TxKind::Purchase && Tx.Target == Ct::KeyToId("balayette") && Tx.Id.Player == 1);
		CHECK(E.Submit(Tx).IsAccepted());
		++Seq;

		// La capsule descend (compte à rebours sur la boussole), puis sa coque devient le hall : le mur y passe.
		const uint32_t CapsuleNo = Q.OnMatrixPurchase(Tx.Target, 1, 2200);
		CHECK(CapsuleNo != 0);
		Q.Tick(2300, Probe);
		Markers.clear();
		Vz::AppendHqMarkers(Q, Markers);
		bool bCapsule = false;
		for (const Vz::CompassMarkerInput& Mk : Markers) bCapsule = bCapsule || (Mk.Kind == Vz::CompassKind::Capsule && Mk.EtaMs > 2300);
		CHECK(bCapsule);
		V.Update(Inputs(AtWall, 2400));
		FramesOut.push_back(FrameJson("capsule", V.Frame()));
		for (Ct::GameTimeMs T = 2400; T <= 60000; T += 1000) Q.Tick(T, Probe);
		CHECK(Q.TeamStage() == Hq::HqStage::Prefab);
		Ct::Vec3d Hall;
		CHECK(Vz::WallPointOf(Q, QgId, Hall));
		const Hq::SlotDef* HallSlot = D.FindSlot(Ct::KeyToId("hall"));
		CHECK(HallSlot && Ct::DistanceM(Hall, Q.SlotWorld(*Q.FindHq(QgId), *HallSlot)) < 0.01);
		V.Update(Inputs(AtWall, 61000));
		CHECK(!V.IsAtWall());  // le mur a déménagé dans le hall

		// Plus d'argent : l'écran du mur et de l'Indice.
		CHECK(Sell(E, Seq, 120000).IsAccepted());
		Vz::WallInputs WI;
		E.GetMatrix(WI.Matrix);
		WI.Wallet = E.GetWallet();
		WI.StartingRocketKey = "fusee_colis";
		WI.ServiceRocketKey = "fusee_colis";
		WI.Highlight = Ct::KeyToId("balayette_bac");
		const Vz::WallFrame W = Vz::BuildEquipmentWall(WI);
		CHECK(W.Items.size() >= 6);
		CHECK(!W.Items.empty() && W.Items[0].Key == "brosse_a_dents" && W.Items[0].State == Vz::WallItemState::Provided);
		CHECK_TEXT(W.Items[0].Status, "Fourni au départ");
		const Vz::WallItem* Broom = nullptr;
		const Vz::WallItem* Vacuum = nullptr;
		const Vz::WallItem* Scrubber = nullptr;
		const Vz::WallItem* Colis = nullptr;
		for (const Vz::WallItem& It : W.Items)
		{
			if (It.Key == "balayette") Broom = &It;
			if (It.Key == "aspirateur_dorsal") Vacuum = &It;
			if (It.Key == "autolaveuse") Scrubber = &It;
			if (It.Key == "fusee_colis") Colis = &It;
		}
		CHECK(Broom && !Broom->bSilhouette && Broom->State == Vz::WallItemState::Owned && Broom->Price.IsEmpty());
		CHECK(Broom && !Broom->Upgrades.empty() && Broom->Upgrades[0].bHighlighted);
		CHECK(Vacuum && Vacuum->bSilhouette && Vacuum->State == Vz::WallItemState::Locked && !Vacuum->Price.IsEmpty());
		CHECK(Vacuum && Vacuum->Upgrades.empty());  // les améliorations n'apparaissent qu'une fois l'outil à l'équipe
		CHECK(Vacuum && Txt(Vacuum->Status) == "Nécessite : Balai-brosse industriel");
		CHECK(Scrubber && Scrubber->Group == Vz::WallGroup::Machines);
		CHECK(Colis && Colis->bInService && Colis->Group == Vz::WallGroup::Rockets);
		CHECK_TEXT(W.Footer, "E : acheter ici · Tab : consulter partout");
		std::vector<const Vz::VisorText*> Texts{ &W.Title, &W.Subtitle, &W.Balance, &W.Footer, &W.GroupTitles[0], &W.GroupTitles[1], &W.GroupTitles[2] };
		for (const Vz::WallItem& It : W.Items)
		{
			Texts.push_back(&It.Name);
			if (!It.Price.IsEmpty()) Texts.push_back(&It.Price);
			Texts.push_back(&It.Status);
			for (const Vz::WallUpgrade& U : It.Upgrades) { Texts.push_back(&U.Name); Texts.push_back(&U.Status); }
		}
		CHECK(MissingKeys(Texts) == 0);
		// Même mur, même signature ; un achat la change.
		CHECK(Vz::BuildEquipmentWall(WI).Signature == W.Signature);
		WI.Highlight = 0;
		CHECK(Vz::BuildEquipmentWall(WI).Signature != W.Signature);
		WI.Highlight = Ct::KeyToId("balayette_bac");
		WallOut = WallJson(W);
	}

	Vz::LaunchInput SampleLaunch(Ct::GameTimeMs Now, const Ct::Vec3d& Pad)
	{
		Vz::LaunchInput L;
		L.bValid = true;
		L.Pad = Pad;
		L.RocketKey = "fusee_gros_porteur";
		L.Phase = Vz::PadPhaseInput::Loading;
		L.PayloadG = 10000;
		L.LoadedG = 1200;
		L.PricePerKg = 100;
		Vz::FlightInput F1;
		F1.Number = 7;
		F1.RocketKey = "fusee_gros_porteur";
		F1.PayloadG = 10000;
		F1.LaunchMs = Now - 2000;
		F1.ArrivalMs = Now + 88000;
		L.InFlight.push_back(F1);
		L.FlightsLaunched = 7;
		L.FlightsPaid = 6;
		L.DeliveredG = 42000;
		L.CreditsEarned = 4200;
		return L;
	}

	void TestDelivery()
	{
		const Ct::Vec3d O = Apollo11();
		Vz::VisorModel V(1);
		Vz::VisorInputs In = BaseInputs(Offset(O, 0, -10), 0.0);
		Vz::CompassMarkerInput HqM;
		HqM.Kind = Vz::CompassKind::Hq;
		HqM.Id = 11;
		HqM.Where = O;
		In.Markers.push_back(HqM);
		In.Launch = SampleLaunch(In.NowMs, Offset(O, 0, 15));
		V.Update(In);
		const Vz::DeliveryBlock& D = V.Frame().Delivery;
		CHECK(D.bVisible);
		CHECK_TEXT(D.Label, "LIVRAISON EN ROUTE");
		CHECK_TEXT(D.Flight, "Gros-porteur · 10,0 kg · +1 000 CA à l'arrivée");
		CHECK_TEXT(D.Eta, "Arrivée sur Terre dans 1:28");
		CHECK(D.More.IsEmpty());
		CHECK_TEXT(D.Pad, "Pas de tir : Gros-porteur · 1,2 / 10 kg");
		CHECK(D.bPadGauge && D.PadPermil == 120);
		CHECK(V.Frame().Toasts.empty());  // le premier regard sur le pas de tir n'annonce rien

		// Une fusée de plus part : message ; deux en vol : « + 1 autre fusée en vol ».
		In.NowMs += 3000;
		Vz::FlightInput F2 = In.Launch.InFlight[0];
		F2.Number = 8;
		F2.ArrivalMs = In.NowMs + 90000;
		In.Launch.InFlight.push_back(F2);
		In.Launch.FlightsLaunched = 8;
		In.Launch.Phase = Vz::PadPhaseInput::Preparing;
		In.Launch.LoadedG = 0;
		V.Update(In);
		CHECK(!V.Frame().Toasts.empty());
		if (!V.Frame().Toasts.empty()) CHECK_TEXT(V.Frame().Toasts[0].Text, "Fusée partie vers la Terre : Gros-porteur · 10,0 kg");
		CHECK_TEXT(V.Frame().Delivery.More, "+ 1 autre fusée en vol");
		CHECK_TEXT(V.Frame().Delivery.Pad, "Pas de tir : fusée suivante en préparation (Gros-porteur)");
		CHECK(!V.Frame().Delivery.bPadGauge);

		// Livraison : la vente du canal du pas de tir s'annonce comme une livraison reçue.
		Ct::GameEvent Ev;
		Ev.Type = Ct::GameEventType::SaleCompleted;
		Ev.Player = 0xFF000000u;
		Ev.Value = 1000;
		V.OnGameEvent(Ev);
		V.Update(In);
		CHECK(!V.Frame().Toasts.empty());
		if (!V.Frame().Toasts.empty()) CHECK_TEXT(V.Frame().Toasts[0].Text, "Livraison reçue sur Terre : +1 000 CA");
		// Une vente au dépôt d'un joueur garde son message d'E0-7.
		Ev.Player = 2;
		Ev.Value = 12;
		V.OnGameEvent(Ev);
		V.Update(In);
		if (!V.Frame().Toasts.empty()) CHECK_TEXT(V.Frame().Toasts[0].Text, "Vente : +12 CA");

		// Silo engorgé ; loin de tout point de vente, pas de jauge.
		In.Launch.bBacklog = true;
		In.Launch.SiloG = 21500;
		In.Position = Offset(O, 0, -400);
		V.Update(In);
		CHECK_TEXT(V.Frame().Delivery.Silo, "Silo engorgé : 21,5 kg en attente");
		CHECK(V.Frame().Delivery.Pad.IsEmpty());

		// Trame de la maquette launch.jpg : au pied du pas de tir, 4 joueurs, fusée qui part.
		{
			Vz::VisorModel S(1);
			Vz::VisorInputs Sc = BaseInputs(Offset(O, -6, 4), 70.0);
			Sc.Tool.Equipped = Ct::ToolId::BackpackVacuum;
			Sc.Tool.ReserveG = 0;
			Sc.Tool.ReserveCapacityG = 8000;
			Sc.NumPlayers = 4;
			Sc.Objective.bValid = true;
			Sc.Objective.View.TitleKey = "obj_autolaveuse";
			Sc.Objective.View.Progress = 0;
			Sc.Objective.View.Target = 1;
			Sc.Objective.Marker = Vz::ObjectiveMarker::Matrix;
			Sc.Objective.TargetMachine = Ct::MachineId::RideOnScrubber;
			Sc.Markers.push_back(HqM);
			Sc.Markers.back().Where = Offset(O, 8, 2);
			Sc.bHasWall = true;
			Sc.Wall = Offset(O, 8, 2);
			Vz::CompassMarkerInput Dep;
			Dep.Kind = Vz::CompassKind::ForwardDepot;
			Dep.Id = 12;
			Dep.Where = Offset(Sc.Position, 340, -190);
			Sc.Markers.push_back(Dep);
			const char* Names[3] = { "Léa", "Malik", "Yuki" };
			const double Pos[3][2] = { { 120, 160 }, { 400, -60 }, { -200, 300 } };
			for (int I = 0; I < 3; ++I)
			{
				Vz::CompassMarkerInput Mk;
				Mk.Kind = Vz::CompassKind::Teammate;
				Mk.Id = 2u + static_cast<uint64_t>(I);
				Mk.Name = Vz::Literal(Names[I]);
				Mk.ColorIndex = I + 1;
				Mk.Where = Offset(Sc.Position, Pos[I][0], Pos[I][1]);
				Sc.Markers.push_back(Mk);
			}
			Vz::CompassMarkerInput Cp;
			Cp.Kind = Vz::CompassKind::Capsule;
			Cp.Id = 3;
			Cp.Where = Offset(Sc.Position, 20, 25);
			Cp.EtaMs = Sc.NowMs + 160000;
			Sc.Markers.push_back(Cp);
			// Économie de la maquette : l'aspirateur est acquis, l'équipe épargne pour l'autolaveuse.
			Pan::Economy::EconomyAuthority Eco(Catalog());
			uint32_t EcoSeq = 1;
			Sell(Eco, EcoSeq, 900000);
			for (const char* Key : { "balayette", "balai_brosse", "aspirateur_dorsal" })
			{
				Ct::TxRequest Buy;
				Buy.Id.Player = 1;
				Buy.Id.Seq = EcoSeq++;
				Buy.Kind = Ct::TxKind::Purchase;
				Buy.Target = Ct::KeyToId(Key);
				Buy.Quantity = 1;
				Eco.Submit(Buy);
			}
			Sc.bHasEconomy = true;
			Sc.Wallet = Eco.GetWallet();
			Eco.GetMatrix(Sc.Matrix);
			Sc.Launch = SampleLaunch(Sc.NowMs, Offset(O, 0, 15));
			Sc.Launch.FlightsLaunched = 6;
			// Une minute de nettoyage à 4 : 12 m²/s pour l'équipe, 3,5 m²/s pour soi.
			for (int I = 0; I < 120; ++I)
			{
				S.Update(Sc);
				Sc.NowMs += 500;
				Sc.TeamCleanedCm2 += 6LL * Ct::kCm2PerM2;
				Sc.Tool.PlayerCleanedCm2 += 17500LL;
			}
			Sc.Launch = SampleLaunch(Sc.NowMs, Offset(O, 0, 15));
			Sc.Launch.FlightsLaunched = 7;
			S.Update(Sc);
			FramesOut.push_back(FrameJson("decollage", S.Frame()));
			std::vector<const Vz::VisorText*> Texts;
			CollectAll(S.Frame(), Texts);
			CHECK(MissingKeys(Texts) == 0);
		}
	}

	void TestIndexBoard()
	{
		Vz::IndexBoard B;
		Vz::IndexInputs In;
		In.NowMs = 0;
		In.TeamCleanedCm2 = 8400LL * Ct::kCm2PerM2;
		In.NumPlayers = 2;
		In.Objective.bValid = true;
		In.Objective.View.TitleKey = "obj_cent_m2";
		In.Objective.Unit = Vz::ObjectiveUnit::Area;
		In.Objective.View.Progress = 5000LL * Ct::kCm2PerM2;
		In.Objective.View.Target = 10000LL * Ct::kCm2PerM2;
		In.ContractsDone = 4;
		In.ContractsTotal = 9;
		In.Players.push_back({ 1, Vz::Literal("Sam"), 1000LL * Ct::kCm2PerM2 });
		In.Players.push_back({ 2, Vz::Literal("Léa"), 3000LL * Ct::kCm2PerM2 });
		Pan::Economy::EconomyAuthority E(Catalog());
		In.bHasEconomy = true;
		E.GetMatrix(In.Matrix);
		In.Wallet = E.GetWallet();
		In.Launch = SampleLaunch(0, Ct::Vec3d());
		const Vz::IndexFrame& F0 = B.Update(In);
		CHECK_TEXT(F0.Title, "INDICE D'ALBÉDO CORPORATE");
		CHECK_TEXT(F0.Area, "8 400 m²");
		CHECK_TEXT(F0.MoonShare, "soit 0,000 000 022 144 % de la Lune");
		CHECK_TEXT(F0.Remaining, "Reste à blanchir : 37 932 328 090 981 m²");
		CHECK_TEXT(F0.Contracts, "Contrats remplis : 4 / 9");
		CHECK_TEXT(F0.ObjectiveProgress, "5 000 m² / 10 000 m²");
		CHECK(F0.bObjectiveBar && F0.ObjectivePermil == 500);
		// Le prix vient de l'équilibrage (E0-17 le recale) : seul le libellé est vérifié.
		CHECK(Txt(F0.NextPurchase).rfind("Prochain investissement : Balayette · il manque ", 0) == 0);
		CHECK_TEXT(F0.Rockets, "Fusées livrées : 6 · 42,0 kg · 4 200 CA");
		CHECK_TEXT(F0.RocketsInFlight, "En vol : 1");
		CHECK_TEXT(F0.EmployeeName, "Évaluation en cours");
		CHECK_TEXT(F0.EmployeeDetail, "Résultats dans 10:00");
		CHECK(B.EmployeeOfTheMonth() == Ct::kNoPlayer);

		// Fin du premier mois : Sam a nettoyé 600 m², Léa 200 m² (Léa a plus au total, mais c'est le mois qui compte).
		In.NowMs = 600000;
		In.Players[0].CleanedCm2 += 600LL * Ct::kCm2PerM2;
		In.Players[1].CleanedCm2 += 200LL * Ct::kCm2PerM2;
		In.TeamCleanedCm2 += 800LL * Ct::kCm2PerM2;
		const Vz::IndexFrame& F1 = B.Update(In);
		CHECK(B.EmployeeOfTheMonth() == 1);
		CHECK_TEXT(F1.EmployeeName, "Sam");
		CHECK_TEXT(F1.EmployeeDetail, "600,0 m² ce mois-ci");
		CHECK_TEXT(F1.EmployeeQuip, "Ce titre n'ouvre droit à aucune prime, mais à toute notre reconnaissance.");
		CHECK(F1.Rate.Key == "indice.debit");

		// Un joueur qui arrive ne compte qu'à partir de son arrivée.
		In.Players.push_back({ 3, Vz::Literal("Yuki"), 50000LL * Ct::kCm2PerM2 });
		In.NowMs = 900000;
		B.Update(In);
		In.NowMs = 1200000;
		In.Players[1].CleanedCm2 += 10LL * Ct::kCm2PerM2;
		const Vz::IndexFrame& F2 = B.Update(In);
		CHECK(B.EmployeeOfTheMonth() == 2);
		CHECK_TEXT(F2.EmployeeQuip, "Sa photo restera affichée jusqu'au prochain audit.");

		std::vector<const Vz::VisorText*> Texts{ &F2.Title, &F2.Area, &F2.MoonShare, &F2.Remaining, &F2.Rate, &F2.ObjectiveLabel,
			&F2.ObjectiveTitle, &F2.ObjectiveProgress, &F2.Contracts, &F2.NextPurchase, &F2.Rockets, &F2.RocketsInFlight,
			&F2.EmployeeLabel, &F2.EmployeeName, &F2.EmployeeDetail, &F2.EmployeeQuip, &F2.Slogan, &F2.Disclaimer };
		CHECK(MissingKeys(Texts) == 0);
		CHECK_TEXT(F2.Disclaimer, "*Blancheur d'origine non garantie. La Lune n'a jamais été blanche.");
		for (int Q = 1; Q <= B.Settings.NumQuips; ++Q)
			CHECK(Vz::UiStrings::French().Has("rh.mois_" + std::to_string(Q)));
		// Écran de la maquette : une équipe de 4 en milieu d'ère 0, données cohérentes entre elles.
		{
			Vz::IndexBoard MB;
			Vz::IndexInputs MI;
			MI.NowMs = 0;
			MI.NumPlayers = 4;
			MI.TeamCleanedCm2 = 2400LL * Ct::kCm2PerM2;
			MI.Objective.bValid = true;
			MI.Objective.View.TitleKey = "obj_scan_base";
			MI.Objective.Unit = Vz::ObjectiveUnit::Count;
			MI.Objective.View.Progress = 0;
			MI.Objective.View.Target = 1;
			MI.ContractsDone = 7;
			MI.ContractsTotal = 9;
			const char* Names[4] = { "Sam", "Léa", "Malik", "Yuki" };
			for (uint32_t P = 0; P < 4; ++P) MI.Players.push_back({ P + 1, Vz::Literal(Names[P]), 400LL * Ct::kCm2PerM2 });
			Pan::Economy::EconomyAuthority ME(Catalog());
			uint32_t MSeq = 1;
			Sell(ME, MSeq, 900000);
			for (const char* Key : { "balayette", "balai_brosse", "aspirateur_dorsal" })
			{
				Ct::TxRequest Buy;
				Buy.Id.Player = 1;
				Buy.Id.Seq = MSeq++;
				Buy.Kind = Ct::TxKind::Purchase;
				Buy.Target = Ct::KeyToId(Key);
				Buy.Quantity = 1;
				ME.Submit(Buy);
			}
			MI.bHasEconomy = true;
			ME.GetMatrix(MI.Matrix);
			MI.Wallet = ME.GetWallet();
			MI.Launch = SampleLaunch(0, Ct::Vec3d());
			MB.Update(MI);
			// Fin du premier « mois » : Léa en tête ; puis 30 s à 12 m²/s pour le débit.
			MI.NowMs = 600000;
			const int64_t Month[4] = { 1900, 2600, 2100, 1400 };
			for (size_t P = 0; P < 4; ++P) MI.Players[P].CleanedCm2 += Month[P] * Ct::kCm2PerM2;
			MI.TeamCleanedCm2 += 8000LL * Ct::kCm2PerM2;
			MB.Update(MI);
			MI.NowMs = 630000;
			MI.TeamCleanedCm2 += 360LL * Ct::kCm2PerM2;
			IndexOut = IndexJson(MB.Update(MI));
		}
	}

	void TestEra0ToolsUnchanged()
	{
		// Sans boussole ni mur (POC actuel) : achat partout, consignes d'E0-7.
		Pan::Economy::EconomyAuthority E(Catalog());
		uint32_t Seq = 1;
		CHECK(Sell(E, Seq, 1600).IsAccepted());
		Vz::VisorModel V(1);
		Vz::VisorInputs In;
		In.NowMs = 1000;
		FillFromEconomy(E, In);
		V.Update(In);
		CHECK_TEXT(V.Frame().Wallet.NextPurchase, "Prochain achat : Balayette · disponible (Tab)");
		V.ToggleMatrix();
		V.Update(In);
		CHECK(!V.Frame().Matrix.bConsultOnly && V.Frame().Matrix.WallHint.IsEmpty());
		Ct::TxRequest Tx;
		CHECK(V.ConfirmPurchase(Seq, Tx));
		CHECK(V.ActionsSinceOpen() == 2);
		CHECK(!V.Frame().Compass.bVisible && !V.Frame().Delivery.bVisible);
	}

#ifdef VISOR_TEST_LAUNCH
	void TestLaunchAdapter()
	{
		std::string Text;
		std::string Error;
		Pan::Launch::LaunchBalance Bal;
		CHECK(ReadFile(VISOR_LAUNCH_DATA, Text) && Pan::Launch::ParseLaunchBalance(Text, Bal, Error));
		Pan::Launch::PadView View;
		View.Phase = Pan::Launch::PadPhase::Loading;
		View.Rocket = Ct::KeyToId("fusee_colis");
		View.PayloadG = 25;
		View.LoadedG = 10;
		Pan::Launch::Flight Fl;
		Fl.Number = 1;
		Fl.Rocket = Ct::KeyToId("fusee_colis");
		Fl.PayloadG = 25;
		Fl.ArrivalMs = 90000;
		View.InFlight.push_back(Fl);
		View.FlightsLaunched = 1;
		const Vz::LaunchInput L = Vz::LaunchFromPad(View, Bal, Apollo11(), 100);
		CHECK(L.bValid && L.RocketKey == "fusee_colis" && L.Phase == Vz::PadPhaseInput::Loading && L.LoadedG == 10);
		CHECK(L.InFlight.size() == 1 && L.InFlight[0].RocketKey == "fusee_colis" && L.InFlight[0].ArrivalMs == 90000);
		CHECK(Vz::StartingRocketKey(Bal) == "fusee_colis");
		for (const Pan::Launch::RocketDef& R : Bal.Rockets) CHECK(Vz::UiStrings::French().Has("fusee." + R.Key));
		std::printf("pas de tir (E0-16) présent : adaptateur vérifié\n");
	}
#endif
}

int main(int Argc, char** Argv)
{
	const char* FramesPath = nullptr;
	for (int I = 1; I + 1 < Argc; ++I)
	{
		if (std::strcmp(Argv[I], "--trames") == 0) FramesPath = Argv[I + 1];
	}
	TestFormats();
	TestCompass();
	TestObjectiveOnCompass();
	TestHeritageOnCompass();
	TestWallPurchase();
	TestDelivery();
	TestIndexBoard();
	TestEra0ToolsUnchanged();
#ifdef VISOR_TEST_LAUNCH
	TestLaunchAdapter();
#endif
	if (FramesPath)
	{
		std::FILE* Fp = std::fopen(FramesPath, "wb");
		if (Fp)
		{
			std::string O = "{\"trames\":[";
			for (size_t I = 0; I < FramesOut.size(); ++I) O += (I ? "," : "") + FramesOut[I];
			O += "],\"mur\":" + (WallOut.empty() ? std::string("null") : WallOut) + ",\"indice\":" + (IndexOut.empty() ? std::string("null") : IndexOut) + "}";
			std::fwrite(O.data(), 1, O.size(), Fp);
			std::fclose(Fp);
		}
	}
	std::printf("visière du hub : %d vérifications, %d échecs\n", Checks, Failures);
	return Failures == 0 ? 0 : 1;
}
