// Pansélinos - Menu de test (lot E0-13, Proposition) : voir PanDevMenuModel.h.
#include "DevMenu/PanDevMenuModel.h"

#include "DevMenu/PanDevMenuCore.h"
#include "DevMenu/PanDevMenuTuning.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace Pan::DevMenu
{
	namespace
	{
		std::string FormatDouble(const char* Format, double V)
		{
			char Buf[64];
			std::snprintf(Buf, sizeof(Buf), Format, V);
			// Virgule décimale française.
			std::string S = Buf;
			for (char& C : S)
			{
				if (C == '.') C = ',';
			}
			return S;
		}

		Entry Action(const char* Id, const char* Label, const char* Hint, bool bHost = false)
		{
			Entry E;
			E.Id = Id;
			E.Label = Label;
			E.Hint = Hint;
			E.Type = EntryType::Action;
			E.bHostOnly = bHost;
			return E;
		}

		Entry ToggleEntry(const char* Id, const char* Label, const char* Hint, bool bHost = false)
		{
			Entry E = Action(Id, Label, Hint, bHost);
			E.Type = EntryType::Toggle;
			return E;
		}

		Entry ChoiceEntry(const char* Id, const char* Label, const char* Hint, const std::vector<ChoiceItem>& Items, bool bApply, bool bHost = false)
		{
			Entry E = Action(Id, Label, Hint, bHost);
			E.Type = EntryType::Choice;
			E.bApplyOnChange = bApply;
			for (const ChoiceItem& I : Items)
			{
				E.Options.push_back(I.Label);
				E.OptionIds.push_back(I.Id);
			}
			E.bEnabled = !E.Options.empty();
			return E;
		}

		std::vector<ChoiceItem> Factors(const double* Values, size_t N)
		{
			std::vector<ChoiceItem> Out;
			for (size_t I = 0; I < N; ++I)
			{
				char Buf[32];
				std::snprintf(Buf, sizeof(Buf), "\xC3\x97%g", Values[I]);  // ×5
				Out.push_back({ std::to_string(I), Buf });
			}
			return Out;
		}
	}

	// ------------------------------------------------------------------------
	// Modèle
	// ------------------------------------------------------------------------

	void MenuModel::SetSections(std::vector<Section> InSections)
	{
		std::string KeepId = Selected() ? Selected()->Id : std::string();
		SectionList = std::move(InSections);
		SelSection = SelEntry = -1;
		if (!KeepId.empty())
		{
			for (int S = 0; S < int(SectionList.size()) && SelSection < 0; ++S)
			{
				for (int I = 0; I < int(SectionList[size_t(S)].Entries.size()); ++I)
				{
					if (SectionList[size_t(S)].Entries[size_t(I)].Id == KeepId)
					{
						SelSection = S;
						SelEntry = I;
						break;
					}
				}
			}
		}
		FixSelection();
	}

	Entry* MenuModel::Find(const std::string& Id)
	{
		for (Section& S : SectionList)
		{
			for (Entry& E : S.Entries)
			{
				if (E.Id == Id) return &E;
			}
		}
		return nullptr;
	}

	const Entry* MenuModel::Find(const std::string& Id) const
	{
		return const_cast<MenuModel*>(this)->Find(Id);
	}

	void MenuModel::SetOptions(const std::string& Id, std::vector<std::string> Labels, std::vector<std::string> OptionIdList)
	{
		Entry* E = Find(Id);
		if (!E) return;
		const std::string Current = (E->Index >= 0 && size_t(E->Index) < E->OptionIds.size()) ? E->OptionIds[size_t(E->Index)] : std::string();
		E->Options = std::move(Labels);
		E->OptionIds = std::move(OptionIdList);
		E->Index = 0;
		for (size_t I = 0; I < E->OptionIds.size(); ++I)
		{
			if (E->OptionIds[I] == Current) E->Index = int(I);
		}
		E->bEnabled = !E->Options.empty();
		FixSelection();
	}

	const Entry* MenuModel::Selected() const
	{
		if (SelSection < 0 || size_t(SelSection) >= SectionList.size()) return nullptr;
		const Section& S = SectionList[size_t(SelSection)];
		if (SelEntry < 0 || size_t(SelEntry) >= S.Entries.size()) return nullptr;
		return &S.Entries[size_t(SelEntry)];
	}

	bool MenuModel::Select(int SectionIndex, int EntryIndex)
	{
		if (SectionIndex < 0 || size_t(SectionIndex) >= SectionList.size()) return false;
		const Section& S = SectionList[size_t(SectionIndex)];
		if (EntryIndex < 0 || size_t(EntryIndex) >= S.Entries.size() || !Selectable(S.Entries[size_t(EntryIndex)])) return false;
		SelSection = SectionIndex;
		SelEntry = EntryIndex;
		return true;
	}

	void MenuModel::FixSelection()
	{
		if (const Entry* E = Selected())
		{
			if (Selectable(*E)) return;
		}
		// Première ligne sélectionnable.
		for (int S = 0; S < int(SectionList.size()); ++S)
		{
			for (int I = 0; I < int(SectionList[size_t(S)].Entries.size()); ++I)
			{
				if (Selectable(SectionList[size_t(S)].Entries[size_t(I)]))
				{
					SelSection = S;
					SelEntry = I;
					return;
				}
			}
		}
		SelSection = SelEntry = -1;
	}

	bool MenuModel::Move(int Delta)
	{
		// Liste à plat des lignes sélectionnables.
		std::vector<std::pair<int, int>> Flat;
		int Current = -1;
		for (int S = 0; S < int(SectionList.size()); ++S)
		{
			for (int I = 0; I < int(SectionList[size_t(S)].Entries.size()); ++I)
			{
				if (!Selectable(SectionList[size_t(S)].Entries[size_t(I)])) continue;
				if (S == SelSection && I == SelEntry) Current = int(Flat.size());
				Flat.emplace_back(S, I);
			}
		}
		if (Flat.empty() || Delta == 0) return false;
		const int N = int(Flat.size());
		int Next = Current < 0 ? (Delta > 0 ? 0 : N - 1) : ((Current + Delta) % N + N) % N;
		SelSection = Flat[size_t(Next)].first;
		SelEntry = Flat[size_t(Next)].second;
		return true;
	}

	void MenuModel::Queue(const Entry& E)
	{
		Activation A;
		A.Id = E.Id;
		A.Type = E.Type;
		A.bOn = E.bOn;
		A.Index = E.Index;
		A.OptionId = (E.Index >= 0 && size_t(E.Index) < E.OptionIds.size()) ? E.OptionIds[size_t(E.Index)] : std::string();
		A.Value = E.Value;
		Pending.push_back(A);
	}

	bool MenuModel::Adjust(int Dir)
	{
		if (SelSection < 0 || Dir == 0) return false;
		Entry& E = SectionList[size_t(SelSection)].Entries[size_t(SelEntry)];
		if (!Selectable(E)) return false;
		switch (E.Type)
		{
		case EntryType::Toggle:
		{
			const bool bWant = Dir > 0;
			if (E.bOn == bWant) return false;
			E.bOn = bWant;
			Queue(E);
			return true;
		}
		case EntryType::Choice:
		{
			const int N = int(E.Options.size());
			if (N == 0) return false;
			E.Index = ((E.Index + (Dir > 0 ? 1 : -1)) % N + N) % N;
			if (E.bApplyOnChange) Queue(E);
			return true;
		}
		case EntryType::Slider:
		{
			const double V = std::min(E.Max, std::max(E.Min, E.Value + (Dir > 0 ? E.Step : -E.Step)));
			if (V == E.Value) return false;
			E.Value = V;
			Queue(E);
			return true;
		}
		default:
			return false;
		}
	}

	bool MenuModel::Activate()
	{
		if (SelSection < 0) return false;
		Entry& E = SectionList[size_t(SelSection)].Entries[size_t(SelEntry)];
		if (!Selectable(E)) return false;
		switch (E.Type)
		{
		case EntryType::Action:
		case EntryType::Choice:
			Queue(E);
			return true;
		case EntryType::Toggle:
			E.bOn = !E.bOn;
			Queue(E);
			return true;
		case EntryType::Slider:
			if (!E.bResettable) return false;
			E.Value = E.DefaultValue;
			Queue(E);
			Pending.back().bReset = true;
			return true;
		default:
			return false;
		}
	}

	bool MenuModel::Click(int SectionIndex, int EntryIndex)
	{
		if (!Select(SectionIndex, EntryIndex)) return false;
		// Clic sur un curseur : le choisir seulement (Entrée le remet par défaut, un clic ne doit pas).
		const Entry* E = Selected();
		if (E && E->Type == EntryType::Slider) return true;
		return Activate();
	}

	bool MenuModel::ClickAdjust(int SectionIndex, int EntryIndex, int Dir)
	{
		return Select(SectionIndex, EntryIndex) && Adjust(Dir);
	}

	void MenuModel::TakeActivations(std::vector<Activation>& Out)
	{
		Out.clear();
		Out.swap(Pending);
	}

	void MenuModel::PushStatus(const std::string& Text, bool bError, int64_t NowMs)
	{
		StatusLines.push_back({ Text, bError, NowMs });
		if (StatusLines.size() > 6) StatusLines.erase(StatusLines.begin());
	}

	std::string MenuModel::ValueText(const Entry& E)
	{
		switch (E.Type)
		{
		case EntryType::Toggle: return E.bOn ? "Oui" : "Non";
		case EntryType::Choice:
			return (E.Index >= 0 && size_t(E.Index) < E.Options.size()) ? E.Options[size_t(E.Index)] : std::string("—");
		case EntryType::Slider: return FormatDouble(E.Format, E.Value);
		default: return std::string();
		}
	}

	// ------------------------------------------------------------------------
	// Menu par défaut
	// ------------------------------------------------------------------------

	double LunarHourForPreset(const SunPreset& Preset, double LatitudeDeg)
	{
		if (Preset.ElevationDeg >= 89.0) return 12.0;
		if (Preset.ElevationDeg < 0.0) return 0.0;  // minuit lunaire
		const double Morning = MorningHourForElevation(Preset.ElevationDeg, LatitudeDeg);
		return Preset.bAfternoon ? 24.0 - Morning : Morning;
	}

	std::vector<Section> BuildDefaultSections(const MenuContext& Ctx)
	{
		const bool bRemote = !Ctx.bIsHost;
		std::vector<Section> Out = BuildTuningSections(Ctx);

		{
			Section S{ "eco", "Économie (passe par l'hôte)", {} };
			S.Entries.push_back(Action(Ids::Credits10k, "+10 000 Crédits Albédo", "Vente de poussière émise par l'hôte : entre au registre, comme une vraie vente.", true));
			S.Entries.push_back(Action(Ids::Credits100k, "+100 000 Crédits Albédo", "Assez pour la Matrice entière sauf l'autolaveuse.", true));
			S.Entries.push_back(Action(Ids::Points100, "+100 Points de Certification", "Certification de 1 000 m² émise par l'hôte.", true));
			S.Entries.push_back(Action(Ids::Dossier1, "+1 Dossier Patrimoine", "Scanne un objet de la Base Tranquillité pas encore scanné.", true));
			S.Entries.push_back(ToggleEntry(Ids::KeepFunds, "Crédits et Points à volonté", "L'hôte remonte les soldes sous 1 000 000 Crédits et 10 000 Points.", true));
			S.Entries.push_back(ChoiceEntry(Ids::BuyNode, "Acheter dans la Matrice", "Gauche / droite : nœud ; Entrée : l'acheter, prérequis et fonds compris.", Ctx.MatrixNodes, false, true));
			S.Entries.push_back(Action(Ids::BuyAll, "Toute la Matrice sauf l'autolaveuse", "Tous les outils et améliorations de l'ère 0.", true));
			S.Entries.push_back(Action(Ids::BuyScrubber, "Acheter l'autolaveuse (fin de la slice)", "Déclenche la fin de la slice comme un vrai achat.", true));
			Out.push_back(std::move(S));
		}
		{
			Section S{ "outil", "Outils et réserve", {} };
			S.Entries.push_back(ChoiceEntry(Ids::Equip, "Outil en main", "Entrée : débloquer (par l'hôte) si besoin, puis équiper.", Ctx.Tools, false));
			std::vector<ChoiceItem> Previews{ { "aucun", "Aucun" } };
			for (const ToolPreset& P : kToolPresets) Previews.push_back({ P.Key, P.Label });
			Entry Preview = ChoiceEntry(Ids::Preview, "Aperçu d'un outil de l'ère 1", "L'aspirateur dorsal prend la largeur et la vitesse du GDD §3.4.1 : débit et masque seulement, pas de conduite.", Previews, true, true);
			S.Entries.push_back(Preview);
			S.Entries.push_back(Action(Ids::Fill, "Remplir les réserves", "Pour essayer le dépôt tout de suite.", true));
			S.Entries.push_back(Action(Ids::Empty, "Vider les réserves (sans vendre)", "", true));
			S.Entries.push_back(ToggleEntry(Ids::Endless, "Réserve sans fin", "L'hôte vend la poussière de chacun à mesure, comme un dépôt sous les pieds.", true));
			Out.push_back(std::move(S));
		}
		{
			Section S{ "aller", "Déplacement", {} };
			S.Entries.push_back(ChoiceEntry(Ids::GoTo, "Aller à", "Gauche / droite : lieu ; Entrée : y aller à pied (le sol fin se charge d'abord).", Ctx.TeleportTargets, false));
			S.Entries.push_back(ChoiceEntry(Ids::WalkSpeed, "Vitesse à pied", "Marche et course multipliées (position décidée par le client : rien à demander à l'hôte).",
				Factors(kWalkSpeedFactors, sizeof(kWalkSpeedFactors) / sizeof(kWalkSpeedFactors[0])), true));
			S.Entries.push_back(ChoiceEntry(Ids::FlySpeed, "Vitesse en vol", "Vitesse du véhicule volant multipliée.",
				Factors(kFlySpeedFactors, sizeof(kFlySpeedFactors) / sizeof(kFlySpeedFactors[0])), true));
			S.Entries.push_back(Action(Ids::ModeFoot, "À pied ici", "Comme la touche 1."));
			S.Entries.push_back(Action(Ids::ModeFly, "Voler", "Comme la touche 3."));
			Out.push_back(std::move(S));
		}
		{
			Section S{ "soleil", "Soleil (sur ta machine seulement)", {} };
			Entry Hour;
			Hour.Id = Ids::SunHour;
			Hour.Label = "Heure lunaire";
			Hour.Hint = "6 h : lever à l'est ; 12 h : midi ; 18 h : coucher. Un jour lunaire dure 29,5 jours terrestres.";
			Hour.Type = EntryType::Slider;
			Hour.Value = Ctx.LunarHour;
			Hour.Min = 0.0;
			Hour.Max = 24.0;
			Hour.Step = 0.25;
			Hour.Format = "%.2f h";
			S.Entries.push_back(Hour);
			std::vector<ChoiceItem> Presets;
			for (const SunPreset& P : kSunPresets) Presets.push_back({ P.Id, P.Label });
			Entry Preset = ChoiceEntry(Ids::SunPreset, "Préréglage", "", Presets, true);
			Preset.Index = 1;  // rasant du matin, comme le POC
			S.Entries.push_back(Preset);
			S.Entries.push_back(ChoiceEntry(Ids::SunRun, "Course du Soleil", "×60 : compression par défaut du GDD §2.6.",
				{ { "0", "Arrêtée" }, { "60", "\xC3\x97" "60 (GDD)" }, { "3600", "\xC3\x97" "3 600" }, { "86400", "\xC3\x97" "86 400" } }, true));
			Out.push_back(std::move(S));
		}
		{
			Section S{ "rendu", "Rendu et mesures", {} };
			S.Entries.push_back(ToggleEntry(Ids::Collision, "Collisions visibles", "Commande « show Collision »."));
			S.Entries.push_back(ToggleEntry(Ids::Fps, "Images par seconde", "Commande « stat fps »."));
			S.Entries.push_back(ToggleEntry(Ids::Unit, "Temps de trame", "Commande « stat unit »."));
			S.Entries.push_back(ToggleEntry(Ids::Wireframe, "Fil de fer", "Commande « viewmode wireframe »."));
			S.Entries.push_back(ToggleEntry(Ids::Measures, "HUD de mesure du POC", "Comme F4."));
			for (const ChoiceItem& V : Ctx.ExtraToggles)
			{
				Entry E = ToggleEntry("", V.Label.c_str(), "Variable de la console déclarée par un lot.");
				E.Id = std::string(Ids::CVarPrefix) + V.Id;
				S.Entries.push_back(E);
			}
			if (Ctx.ExtraToggles.empty())
			{
				Entry Info;
				Info.Type = EntryType::Info;
				Info.Label = "Relief du creusé, masque : apparaîtront ici dès qu'un lot déclare « pan.* ».";
				S.Entries.push_back(Info);
			}
			Out.push_back(std::move(S));
		}
		{
			Section S{ "sol", "Sol", {} };
			S.Entries.push_back(Action(Ids::Reset10, "Sol à neuf autour de moi (10 m)", "Tuiles du masque (30 m de côté) remises à neuf sur l'hôte ; les m² déjà comptés restent comptés.", true));
			S.Entries.push_back(Action(Ids::Reset30, "Sol à neuf autour de moi (30 m)", "", true));
			Out.push_back(std::move(S));
		}
		{
			Section S{ "coop", "Coop", {} };
			Entry P2 = Action(Ids::Player2, "Lancer un 2e joueur (fenêtre)", "Nouvelle instance qui rejoint cette partie ; en solo, la carte se recharge d'abord en hôte.");
			P2.bEnabled = !bRemote;
			S.Entries.push_back(P2);
			Entry P2h = Action(Ids::Player2Hidden, "Lancer un 2e joueur sans fenêtre", "Même chose avec -RenderOffscreen : présent dans la partie, rien ne s'ouvre.");
			P2h.bEnabled = !bRemote;
			S.Entries.push_back(P2h);
			Entry Info;
			Info.Type = EntryType::Info;
			Info.Label = Ctx.bIsHost ? (Ctx.bCoop ? "Tu es l'hôte de cette partie." : "Partie solo.") : "Tu es client : les lignes « hôte » sont envoyées à l'hôte.";
			S.Entries.push_back(Info);
			Out.push_back(std::move(S));
		}
		return Out;
	}

	// ------------------------------------------------------------------------
	// Réglages
	// ------------------------------------------------------------------------

	namespace
	{
		const MenuContext::TuningView* FindView(const MenuContext& Ctx, const char* Id)
		{
			for (const MenuContext::TuningView& V : Ctx.Tunings)
			{
				if (V.Id == Id) return &V;
			}
			return nullptr;
		}

		void FillTuningEntry(Entry& E, const TuningDef& D, const MenuContext& Ctx)
		{
			const MenuContext::TuningView* V = FindView(Ctx, D.Id);
			const double Value = V ? V->Value : D.Fallback;
			const double Default = V ? V->Default : D.Fallback;
			const bool bAvailable = V ? V->bAvailable : true;
			E.Value = Value;
			E.bOn = Value >= 0.5;
			E.DefaultValue = Default;
			E.bModified = V && V->bOverridden;
			E.bEnabled = bAvailable;
			std::string Label = D.Label;
			if (!bAvailable) Label += " (en attente)";
			E.Label = Label;
			std::string Hint = D.Hint;
			if (!IsToggle(D))
			{
				Hint += " Entr\xC3\xA9" "e : d\xC3\xA9" "faut (" + FormatDouble(D.Format, Default) + ").";
			}
			if (!bAvailable)
			{
				Hint = std::string("En attente : ") + D.Owner + " (" + D.TargetName + ").";
			}
			E.Hint = Hint;
		}
	}

	std::vector<Section> BuildTuningSections(const MenuContext& Ctx)
	{
		std::vector<Section> Out;
		{
			Section S{ "reglages", "R\xC3\xA9glages (gard\xC3\xA9s d'un lancement \xC3\xA0 l'autre)", {} };
			Entry Info;
			Info.Type = EntryType::Info;
			char Buf[160];
			if (Ctx.TuningsChanged > 0)
			{
				std::snprintf(Buf, sizeof(Buf), "%d réglage(s) changé(s), marqué(s) ●, gardé(s) dans Saved/%s.", Ctx.TuningsChanged, kTuningFileName);
			}
			else
			{
				std::snprintf(Buf, sizeof(Buf), "Rien de changé : le jeu tourne avec ses défauts (fichier : Saved/%s).", kTuningFileName);
			}
			Info.Label = Buf;
			S.Entries.push_back(Info);
			S.Entries.push_back(Action(Ids::TuningResetLocal, "Remettre ma machine par d\xC3\xA9" "faut",
				"Tous les r\xC3\xA9glages \xC2\xAB ta machine \xC2\xBB reviennent aux valeurs du jeu."));
			S.Entries.push_back(Action(Ids::TuningResetGame, "Remettre la partie par d\xC3\xA9" "faut",
				"Brosse et \xC3\xA9" "carts au r\xC3\xA9" "el reviennent aux valeurs du jeu, pour tous les joueurs.", true));
			Out.push_back(std::move(S));
		}
		for (const TuningGroup& G : TuningGroups())
		{
			Section S{ std::string("reglages.") + G.Id, G.Title, {} };
			for (const TuningDef& D : TuningDefs())
			{
				if (std::string(D.Group) != G.Id) continue;
				Entry E = Action("", D.Label, D.Hint, D.Scope == TuningScope::Game);
				E.Id = std::string(Ids::TuningPrefix) + D.Id;
				if (IsToggle(D))
				{
					E.Type = EntryType::Toggle;
				}
				else
				{
					E.Type = EntryType::Slider;
					E.Min = D.Min;
					E.Max = D.Max;
					E.Step = D.Step;
					E.Format = D.Format;
					E.bResettable = true;
				}
				FillTuningEntry(E, D, Ctx);
				S.Entries.push_back(E);
			}
			Out.push_back(std::move(S));
		}
		return Out;
	}

	void RefreshTuningEntries(MenuModel& Model, const MenuContext& Ctx)
	{
		for (const TuningDef& D : TuningDefs())
		{
			if (Entry* E = Model.Find(std::string(Ids::TuningPrefix) + D.Id))
			{
				FillTuningEntry(*E, D, Ctx);
			}
		}
		// L'en-tête (nombre de réglages changés).
		std::vector<Section> Fresh = BuildTuningSections(Ctx);
		for (Section& S : Model.MutableSections())
		{
			if (S.Id != "reglages" || S.Entries.empty() || Fresh.empty() || Fresh[0].Entries.empty()) continue;
			S.Entries[0].Label = Fresh[0].Entries[0].Label;
		}
	}
}
