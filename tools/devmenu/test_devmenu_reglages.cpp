// Pansélinos - lot E0-13 (menu de test) : réglages en direct (PanDevMenuTuning).
// Liste, bornes, fichier de l'utilisateur, liste de la partie envoyée par l'hôte,
// et lignes du menu (curseurs, Entrée = défaut, lignes en attente).
#include "DevMenu/PanDevMenuModel.h"
#include "DevMenu/PanDevMenuTuning.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>

using namespace Pan::DevMenu;

namespace
{
	int GChecks = 0;
	int GFailures = 0;

	void Check(bool bOk, const char* What)
	{
		++GChecks;
		if (!bOk)
		{
			++GFailures;
			std::printf("ECHEC : %s\n", What);
		}
	}

	void TestDefs()
	{
		std::set<std::string> Ids, Groups;
		for (const TuningGroup& G : TuningGroups()) Groups.insert(G.Id);
		bool bIdsOk = true, bGroupsOk = true, bRangesOk = true, bTextOk = true, bGdd = true;
		for (const TuningDef& D : TuningDefs())
		{
			bIdsOk = bIdsOk && Ids.insert(D.Id).second && std::string(D.Id).find('=') == std::string::npos;
			bGroupsOk = bGroupsOk && Groups.count(D.Group) == 1;
			bRangesOk = bRangesOk && D.Min < D.Max && D.Step > 0.0 && D.Fallback >= D.Min && D.Fallback <= D.Max;
			bTextOk = bTextOk && D.Label && *D.Label && D.Hint && D.TargetName && *D.TargetName && D.Owner && *D.Owner;
			// GDD §6 : les écarts au réel sont fixés par le créateur, identiques pour tous, 0 = réel.
			if (std::string(D.Group) == "ecarts") bGdd = bGdd && D.Scope == TuningScope::Game && D.Fallback == 0.0 && D.Min == 0.0;
		}
		Check(bIdsOk, "identifiants uniques, sans « = »");
		Check(bGroupsOk, "chaque réglage dans un groupe connu");
		Check(bRangesOk, "bornes, pas et repli cohérents");
		Check(bTextOk, "libellés, aides, cibles et propriétaires remplis");
		Check(bGdd, "écarts au réel : partie, 0 = réel");
		Check(TuningDefs().size() >= 15, "au moins 15 réglages");
		Check(FindTuning("nettoyage.profondeur") && FindTuning("nettoyage.profondeur")->Fallback == 1.0, "profondeur du creusé : 1 cm (décision du 6 décembre)");
		Check(FindTuning("nettoyage.profondeur")->Scope == TuningScope::Local, "profondeur : visuelle, locale");
		Check(FindTuning("brosse.largeur_min")->Scope == TuningScope::Game, "brosse : la partie");
		Check(FindTuning("inconnu") == nullptr, "réglage inconnu");
	}

	void TestState()
	{
		TuningState S;
		Check(S.Value("nettoyage.profondeur") == 1.0, "valeur de repli avant lecture du jeu");
		S.CaptureDefault("nettoyage.profondeur", 3.0);   // -ProfondeurNettoyage=3 au lancement
		Check(S.Default("nettoyage.profondeur") == 3.0 && S.Value("nettoyage.profondeur") == 3.0, "défaut lu sur le jeu");
		S.CaptureDefault("nettoyage.profondeur", 7.0);
		Check(S.Default("nettoyage.profondeur") == 3.0, "défaut lu une seule fois (pas la valeur écrite par le menu)");
		Check(!S.IsOverridden("nettoyage.profondeur"), "pas changé tant que l'utilisateur n'y touche pas");

		const uint64_t R0 = S.Revision();
		Check(S.Set("nettoyage.profondeur", 2.5) && S.IsOverridden("nettoyage.profondeur") && S.Value("nettoyage.profondeur") == 2.5, "réglage changé");
		Check(S.Revision() > R0, "révision avancée");
		const uint64_t R1 = S.Revision();
		Check(S.Set("nettoyage.profondeur", 2.5) && S.Revision() == R1, "même valeur : pas de révision");
		Check(S.Set("nettoyage.profondeur", 99.0) && S.Value("nettoyage.profondeur") == 10.0, "borné au maximum");
		Check(S.Set("nettoyage.profondeur", -5.0) && S.Value("nettoyage.profondeur") == 0.0, "borné au minimum");
		double Nan = 0.0;
		const uint64_t NanBits = 0x7FF8000000000000ull;   // construit au bit près (fast-math)
		std::memcpy(&Nan, &NanBits, sizeof(Nan));
		Check(!S.Set("nettoyage.profondeur", Nan) && S.Value("nettoyage.profondeur") == 0.0, "valeur non finie refusée");
		Check(!S.Set("inconnu", 1.0), "réglage inconnu refusé");
		Check(S.Set("nettoyage.relief", 0.3) && S.Value("nettoyage.relief") == 0.0, "bascule : 0,3 -> Non");
		Check(S.Set("nettoyage.relief", 0.7) && S.Value("nettoyage.relief") == 1.0, "bascule : 0,7 -> Oui");

		Check(S.Reset("nettoyage.profondeur") && S.Value("nettoyage.profondeur") == 3.0, "retour au défaut lu");
		Check(!S.Reset("nettoyage.profondeur"), "retour au défaut : rien à faire la 2e fois");

		S.Set("ecarts.terre", 0.5);
		S.Set("brosse.angle", 20.0);
		Check(S.CountOverridden(TuningScope::Local) == 1 && S.CountOverridden(TuningScope::Game) == 2, "comptes par portée");
		Check(S.ResetScope(TuningScope::Local) == 1 && S.CountOverridden(TuningScope::Game) == 2, "remise de la machine : la partie reste");
		Check(S.ResetScope(TuningScope::Game) == 2 && S.CountOverridden(TuningScope::Game) == 0, "remise de la partie");
	}

	void TestFile()
	{
		TuningState A;
		A.Set("nettoyage.profondeur", 3.0);
		A.Set("lumiere.exposition", -0.75);
		A.Set("ecarts.etoiles", 0.35);
		A.Set("confort.souris", 22.0);
		const std::string Local = A.Serialize(TuningScope::Local, true);
		const std::string Game = A.Serialize(TuningScope::Game, false);
		Check(Local.find("nettoyage.profondeur=3\n") != std::string::npos, "fichier : une ligne id=valeur");
		Check(Local.find("lumiere.exposition=-0.75\n") != std::string::npos, "fichier : point décimal");
		Check(Local.find("ecarts.etoiles") == std::string::npos && Game.find("ecarts.etoiles=0.35\n") != std::string::npos, "fichier : portées séparées");
		Check(Local.find("lumiere.debouchage") == std::string::npos, "fichier : seulement les réglages changés");
		Check(Local[0] == '#', "fichier : en-tête en commentaire");

		TuningState B;
		TuningParseReport R = B.Parse(Local + Game, TuningScope::Local, false);
		Check(R.Applied == 3 && R.OtherScope == 1 && R.Unknown == 0 && R.Malformed == 0, "relecture de la portée locale");
		R = B.Parse(Local + Game, TuningScope::Game, false);
		Check(R.Applied == 1 && R.OtherScope == 3, "relecture de la portée partie");
		Check(B.Hash() == A.Hash(), "relecture : mêmes valeurs au bit près");

		// Fichier édité à la main, ancien ou abîmé.
		TuningState C;
		R = C.Parse("# commentaire\r\n\n  lumiere.exposition = +1,5 \r\nreglage.retire=3\nnettoyage.profondeur=beaucoup\nsans_egal\nnettoyage.profondeur=40\n", TuningScope::Local, false);
		Check(R.Applied == 2 && R.Unknown == 1 && R.Malformed == 2 && R.Clamped == 1, "fichier abîmé : bilan");
		Check(C.Value("lumiere.exposition") == 1.5, "virgule décimale et espaces acceptés");
		Check(C.Value("nettoyage.profondeur") == 10.0, "valeur hors bornes ramenée");
		R = C.Parse("", TuningScope::Local, false);
		Check(R.Applied == 0 && C.CountOverridden(TuningScope::Local) == 2, "fichier vide sans remplacement : rien ne change");
	}

	void TestHostSnapshot()
	{
		// L'hôte tient la partie ; un client reçoit la liste complète et la remplace.
		TuningState Host, Client;
		Client.Set("ecarts.terre", 1.0);       // vient du fichier du client : remplacé par la liste de l'hôte
		Client.Set("nettoyage.profondeur", 4.0);  // local : jamais touché par l'hôte
		Host.Set("ecarts.couleurs", 0.4);
		Host.Set("brosse.largeur_min", 5.0);
		TuningParseReport R = Client.Parse(Host.Serialize(TuningScope::Game, false), TuningScope::Game, true);
		Check(R.Applied == 2, "liste de l'hôte appliquée");
		Check(!Client.IsOverridden("ecarts.terre"), "réglage de partie absent chez l'hôte : défaut");
		Check(Client.Value("ecarts.couleurs") == 0.4 && Client.Value("brosse.largeur_min") == 5.0, "valeurs de l'hôte");
		Check(Client.Value("nettoyage.profondeur") == 4.0, "réglage local du client gardé");
		Host.ResetScope(TuningScope::Game);
		Client.Parse(Host.Serialize(TuningScope::Game, false), TuningScope::Game, true);
		Check(Client.CountOverridden(TuningScope::Game) == 0, "partie remise par défaut chez le client aussi");
	}

	void TestMenu()
	{
		MenuContext Ctx;
		TuningState S;
		S.CaptureDefault("lumiere.exposition", 0.5);
		S.Set("nettoyage.profondeur", 3.0);
		for (const TuningDef& D : TuningDefs())
		{
			MenuContext::TuningView V;
			V.Id = D.Id;
			V.Value = S.Value(D.Id);
			V.Default = S.Default(D.Id);
			V.bOverridden = S.IsOverridden(D.Id);
			V.bAvailable = std::string(D.Id) != "nettoyage.teinte";   // cible absente
			Ctx.Tunings.push_back(V);
		}
		Ctx.TuningsChanged = 1;

		MenuModel M;
		M.SetSections(BuildDefaultSections(Ctx));
		Check(!M.Sections().empty() && M.Sections()[0].Id == "reglages", "réglages en tête du menu");
		Check(M.Selected() && M.Selected()->Id == Ids::TuningResetLocal, "première ligne choisie : remettre ma machine par défaut");
		const Entry* Depth = M.Find(std::string(Ids::TuningPrefix) + "nettoyage.profondeur");
		Check(Depth && Depth->Type == EntryType::Slider && Depth->Value == 3.0 && Depth->bModified, "curseur de profondeur, marqué changé");
		Check(MenuModel::ValueText(*Depth) == "3,0 cm", "valeur affichée en français");
		const Entry* Relief = M.Find(std::string(Ids::TuningPrefix) + "nettoyage.relief");
		Check(Relief && Relief->Type == EntryType::Toggle && Relief->bOn, "bascule du relief");
		const Entry* Tint = M.Find(std::string(Ids::TuningPrefix) + "nettoyage.teinte");
		Check(Tint && !Tint->bEnabled && Tint->Label.find("en attente") != std::string::npos, "cible absente : ligne en attente, grisée");
		const Entry* Earth = M.Find(std::string(Ids::TuningPrefix) + "ecarts.terre");
		Check(Earth && Earth->bHostOnly, "écart au réel : passe par l'hôte");
		const Entry* Expo = M.Find(std::string(Ids::TuningPrefix) + "lumiere.exposition");
		Check(Expo && Expo->Hint.find("+0,50 IL") != std::string::npos, "aide : défaut lu sur le jeu");

		// Curseur : droite = un pas, Entrée = défaut.
		bool bFound = false;
		for (int Sec = 0; Sec < int(M.Sections().size()) && !bFound; ++Sec)
			for (int E = 0; E < int(M.Sections()[size_t(Sec)].Entries.size()); ++E)
				if (M.Sections()[size_t(Sec)].Entries[size_t(E)].Id == std::string(Ids::TuningPrefix) + "nettoyage.profondeur")
				{
					bFound = M.Select(Sec, E);
					break;
				}
		Check(bFound, "ligne de profondeur choisie");
		std::vector<Activation> Acts;
		Check(M.Adjust(+1), "droite");
		M.TakeActivations(Acts);
		Check(Acts.size() == 1 && Acts[0].Value == 3.5 && !Acts[0].bReset, "droite : +0,5 cm, appliqué tout de suite");
		Check(M.Activate(), "Entrée sur un curseur");
		M.TakeActivations(Acts);
		Check(Acts.size() == 1 && Acts[0].bReset && Acts[0].Value == 1.0, "Entrée : retour au défaut");
		Check(M.Click(M.SelectedSection(), M.SelectedEntry()), "clic sur un curseur");
		M.TakeActivations(Acts);
		Check(Acts.empty(), "clic sur un curseur : choisi, pas remis par défaut");

		// La ligne grisée est sautée au clavier.
		bool bSkipped = true;
		M.Select(0, 1);
		for (int I = 0; I < 40; ++I)
		{
			M.Move(+1);
			if (M.Selected() && M.Selected()->Id == std::string(Ids::TuningPrefix) + "nettoyage.teinte") bSkipped = false;
		}
		Check(bSkipped, "ligne en attente jamais choisie");

		// Mise à jour en place (valeur venue de l'hôte) sans reconstruire le menu.
		for (MenuContext::TuningView& V : Ctx.Tunings)
		{
			if (V.Id == "ecarts.terre") { V.Value = 0.6; V.bOverridden = true; }
		}
		Ctx.TuningsChanged = 2;
		RefreshTuningEntries(M, Ctx);
		Earth = M.Find(std::string(Ids::TuningPrefix) + "ecarts.terre");
		Check(Earth && Earth->Value == 0.6 && Earth->bModified, "valeur de l'hôte affichée");
		Check(M.Sections()[0].Entries[0].Label.find("2 réglage") != std::string::npos, "en-tête : nombre de réglages changés");

		// Sans vue (colle absente) : valeurs de repli, toutes disponibles.
		MenuModel Bare;
		Bare.SetSections(BuildDefaultSections(MenuContext{}));
		const Entry* BareDepth = Bare.Find(std::string(Ids::TuningPrefix) + "nettoyage.profondeur");
		Check(BareDepth && BareDepth->Value == 1.0 && BareDepth->bEnabled && !BareDepth->bModified, "sans vue : repli");
	}
}

int main()
{
	TestDefs();
	TestState();
	TestFile();
	TestHostSnapshot();
	TestMenu();

	TuningState Ref;
	Ref.Set("nettoyage.profondeur", 3.0);
	Ref.Set("ecarts.couleurs", 0.25);
	Ref.Set("lumiere.exposition", -0.5);
	std::printf("EMPREINTE devmenu_reglages=%016llx\n", static_cast<unsigned long long>(Ref.Hash()));
	std::printf("%d vérifications, %d échec(s)\n", GChecks, GFailures);
	if (GFailures == 0) std::printf("OK\n");
	return GFailures == 0 ? 0 : 1;
}
