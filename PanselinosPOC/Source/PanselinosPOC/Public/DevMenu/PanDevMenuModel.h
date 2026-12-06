// Pansélinos - Menu de test (lot E0-13, Proposition) : modèle du menu.
//
// Sections, lignes, sélection au clavier, valeurs affichées et file des actions
// à exécuter. Aucun moteur : le widget Slate (SPanDevMenu) affiche ce modèle et
// lui renvoie les touches et les clics ; la colle (APanDevMenuRelay) lit les
// actions et les exécute, sur la machine du joueur ou en les envoyant à l'hôte.
//
// Clavier (Proposition) : F7 ouvre et ferme ; haut / bas choisit la ligne ;
// gauche / droite change la valeur (appliquée tout de suite si la ligne le dit) ;
// Entrée lance l'action ou applique le choix ; Échap ferme. La souris clique.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::DevMenu
{
	enum class EntryType : uint8_t
	{
		Action = 0,  // Entrée : lancer
		Toggle = 1,  // Entrée ou gauche / droite : basculer (appliqué tout de suite)
		Choice = 2,  // gauche / droite : choisir ; Entrée : appliquer (ou tout de suite si bApplyOnChange)
		Slider = 3,  // gauche / droite : pas de Step ; appliqué tout de suite
		Info = 4,    // texte seul, jamais sélectionné
	};

	struct Entry
	{
		std::string Id;      // « eco.credits_10k »… : la colle s'en sert pour savoir quoi faire
		std::string Label;
		std::string Hint;    // une ligne d'aide, affichée pour la ligne choisie
		EntryType Type = EntryType::Action;
		bool bOn = false;                      // Toggle
		int Index = 0;                         // Choice
		std::vector<std::string> Options;      // Choice
		std::vector<std::string> OptionIds;    // Choice : identifiant de chaque option (facultatif)
		double Value = 0.0, Min = 0.0, Max = 1.0, Step = 0.1;  // Slider
		const char* Format = "%.2f";           // Slider : printf d'une valeur double
		bool bApplyOnChange = false;           // Choice
		bool bHostOnly = false;                // passe par l'hôte (affiché « hôte »)
		bool bEnabled = true;                  // grisé et sauté sinon
		bool bModified = false;                // réglage changé par l'utilisateur (marqué dans le menu)
		bool bResettable = false;              // Slider : Entrée remet DefaultValue
		double DefaultValue = 0.0;
	};

	struct Section
	{
		std::string Id;
		std::string Title;
		std::vector<Entry> Entries;
	};

	/** Ce que la colle doit faire. */
	struct Activation
	{
		std::string Id;
		EntryType Type = EntryType::Action;
		bool bOn = false;
		int Index = 0;
		std::string OptionId;
		double Value = 0.0;
		bool bReset = false;   // Entrée sur un réglage : revenir au défaut
	};

	struct StatusLine
	{
		std::string Text;
		bool bError = false;
		int64_t TimeMs = 0;
	};

	class MenuModel
	{
	public:
		void SetSections(std::vector<Section> InSections);
		const std::vector<Section>& Sections() const { return SectionList; }
		std::vector<Section>& MutableSections() { return SectionList; }

		Entry* Find(const std::string& Id);
		const Entry* Find(const std::string& Id) const;
		/** Remplace les options d'un choix en gardant l'option choisie si elle existe encore. */
		void SetOptions(const std::string& Id, std::vector<std::string> Labels, std::vector<std::string> Ids);

		bool IsOpen() const { return bOpen; }
		void SetOpen(bool bInOpen) { bOpen = bInOpen; }
		void Toggle() { bOpen = !bOpen; }

		/** Ligne choisie : (section, ligne), ou (-1, -1) s'il n'y en a aucune. */
		int SelectedSection() const { return SelSection; }
		int SelectedEntry() const { return SelEntry; }
		const Entry* Selected() const;
		bool Select(int Section, int EntryIndex);

		/** Ligne suivante (Delta > 0) ou précédente, en sautant Info et les lignes grisées. Boucle. */
		bool Move(int Delta);
		/** Gauche (-1) / droite (+1) sur la ligne choisie. */
		bool Adjust(int Dir);
		/** Entrée sur la ligne choisie. */
		bool Activate();
		/** Clic sur une ligne : la choisit et l'active. */
		bool Click(int Section, int EntryIndex);
		/** Clic sur une flèche d'une ligne : la choisit et ajuste. */
		bool ClickAdjust(int Section, int EntryIndex, int Dir);

		/** Actions en attente, dans l'ordre (vidées). */
		void TakeActivations(std::vector<Activation>& Out);

		/** Messages en bas du menu (les 6 derniers). */
		void PushStatus(const std::string& Text, bool bError, int64_t NowMs);
		const std::vector<StatusLine>& Status() const { return StatusLines; }

		/** Valeur affichée à droite d'une ligne (« Oui », « ×5 », « 12,0° »…). */
		static std::string ValueText(const Entry& E);

	private:
		std::vector<Section> SectionList;
		std::vector<Activation> Pending;
		std::vector<StatusLine> StatusLines;
		int SelSection = -1;
		int SelEntry = -1;
		bool bOpen = false;

		static bool Selectable(const Entry& E) { return E.bEnabled && E.Type != EntryType::Info; }
		void Queue(const Entry& E);
		void FixSelection();
	};

	// ------------------------------------------------------------------------
	// Menu par défaut (Proposition : liste et libellés à revoir à l'usage)
	// ------------------------------------------------------------------------

	struct ChoiceItem
	{
		std::string Id;
		std::string Label;
	};

	struct MenuContext
	{
		bool bIsHost = true;      // solo ou hôte : tout est local ; client : les lignes « hôte » partent à l'hôte
		bool bCoop = false;       // au moins un autre joueur
		std::vector<ChoiceItem> TeleportTargets;
		std::vector<ChoiceItem> MatrixNodes;   // Id = identifiant du nœud en décimal
		std::vector<ChoiceItem> Tools;         // Id = ToolId en décimal
		double LunarHour = 6.8;
		std::vector<ChoiceItem> ExtraToggles;  // variables « pan.* » de la console (booléens)

		/** Réglages (PanDevMenuTuning.h) vus par la colle. Vide : valeurs de repli, tous disponibles. */
		struct TuningView
		{
			std::string Id;
			double Value = 0.0;
			double Default = 0.0;
			bool bOverridden = false;
			bool bAvailable = true;
		};
		std::vector<TuningView> Tunings;
		int TuningsChanged = 0;      // réglages changés (les deux portées)
	};

	/** Identifiants des lignes (utilisés par la colle et les tests). */
	namespace Ids
	{
		inline constexpr const char* Credits10k = "eco.credits_10k";
		inline constexpr const char* Credits100k = "eco.credits_100k";
		inline constexpr const char* Points100 = "eco.points_100";
		inline constexpr const char* Dossier1 = "eco.dossier_1";
		inline constexpr const char* KeepFunds = "eco.fonds_a_volonte";
		inline constexpr const char* BuyNode = "eco.acheter";
		inline constexpr const char* BuyAll = "eco.matrice";
		inline constexpr const char* BuyScrubber = "eco.autolaveuse";
		inline constexpr const char* Equip = "outil.equiper";
		inline constexpr const char* Preview = "outil.apercu";
		inline constexpr const char* Fill = "outil.remplir";
		inline constexpr const char* Empty = "outil.vider";
		inline constexpr const char* Endless = "outil.sans_fin";
		inline constexpr const char* GoTo = "aller.vers";
		inline constexpr const char* WalkSpeed = "aller.vitesse_pied";
		inline constexpr const char* FlySpeed = "aller.vitesse_vol";
		inline constexpr const char* ModeFoot = "aller.a_pied";
		inline constexpr const char* ModeFly = "aller.vol";
		inline constexpr const char* SunHour = "soleil.heure";
		inline constexpr const char* SunPreset = "soleil.prereglage";
		inline constexpr const char* SunRun = "soleil.course";
		inline constexpr const char* Collision = "rendu.collisions";
		inline constexpr const char* Fps = "rendu.fps";
		inline constexpr const char* Unit = "rendu.temps";
		inline constexpr const char* Wireframe = "rendu.fil_de_fer";
		inline constexpr const char* Measures = "rendu.mesures";
		inline constexpr const char* CVarPrefix = "cvar:";   // + nom de la variable
		inline constexpr const char* Reset10 = "sol.neuf_10";
		inline constexpr const char* Reset30 = "sol.neuf_30";
		inline constexpr const char* Player2 = "coop.joueur2";
		inline constexpr const char* Player2Hidden = "coop.joueur2_cache";
		inline constexpr const char* TuningPrefix = "regl:";   // + identifiant du réglage
		inline constexpr const char* TuningResetLocal = "regl.defaut_machine";
		inline constexpr const char* TuningResetGame = "regl.defaut_partie";
	}

	/** Sections des réglages seules (en tête du menu), et mise à jour de leurs valeurs sans tout reconstruire. */
	std::vector<Section> BuildTuningSections(const MenuContext& Ctx);
	void RefreshTuningEntries(MenuModel& Model, const MenuContext& Ctx);

	std::vector<Section> BuildDefaultSections(const MenuContext& Ctx);

	/** Préréglages du Soleil : heure lunaire de chacun (Proposition). */
	struct SunPreset
	{
		const char* Id;
		const char* Label;
		double ElevationDeg;
		bool bAfternoon;
	};
	inline constexpr SunPreset kSunPresets[] = {
		{ "lever", "Lever (2°)", 2.0, false },
		{ "rasant", "Rasant du matin (12°, défaut du POC)", 12.0, false },
		{ "matin", "Matin (30°)", 30.0, false },
		{ "midi", "Midi", 90.0, false },
		{ "soir", "Rasant du soir (12°)", 12.0, true },
		{ "nuit", "Nuit (clair de Terre)", -30.0, true },
	};
	constexpr int kNumSunPresets = 6;

	/** Vitesse de la course du Soleil (compression du temps ; GDD §2.6 : ×60 par défaut). */
	inline constexpr double kSunRunCompression[] = { 0.0, 60.0, 3600.0, 86400.0 };
	inline constexpr double kWalkSpeedFactors[] = { 1.0, 2.0, 5.0, 10.0, 30.0 };
	inline constexpr double kFlySpeedFactors[] = { 1.0, 5.0, 20.0 };

	/** Heure lunaire d'un préréglage à cette latitude. */
	double LunarHourForPreset(const SunPreset& Preset, double LatitudeDeg);
}
