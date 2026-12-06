// Pansélinos - Menu de test (lot E0-13, PROPOSITION) : réglages en direct.
//
// Demande d'Adrien (6 décembre 2026) : « surtout un menu pour que je puisse faire
// des réglages », au lieu d'un .bat par option de lancement. Chaque réglage est
// un curseur (ou une bascule) du menu F7, appliqué tout de suite, gardé d'un
// lancement à l'autre dans un fichier de l'utilisateur (Saved/, jamais Config/).
//
// Deux portées :
// - Local : visuel ou confort, propre à chaque machine (profondeur du creusé,
//   exposition, souris...).
// - Partie : ce qui touche au jeu, et les « écarts au réel » que le GDD §6 veut
//   « fixés par le créateur de la partie, identiques pour tous les joueurs,
//   0 = réel ». L'hôte les tient ; un client qui les change passe par l'hôte,
//   qui renvoie la liste complète à tout le monde.
//
// Défaut d'un réglage : la valeur que le jeu avait avant que le menu y touche
// (lue sur la cible au premier contact, donc options de lancement comprises).
// Le fichier ne garde que les réglages changés par l'utilisateur : si le POC
// change un défaut, il s'applique à tous ceux qui n'y ont pas touché.
//
// C++17 pur, sans moteur. La colle (UPanDevMenuSubsystem) trouve les cibles et
// y écrit les valeurs.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::DevMenu
{
	enum class TuningScope : uint8_t
	{
		Local = 0,   // cette machine seulement
		Game = 1,    // la partie : tenu par l'hôte, le même pour tous
	};

	enum class TuningTarget : uint8_t
	{
		ConsoleVar = 0,     // variable de console : « pan.Nettoyage.ProfondeurCm »
		Property = 1,       // propriété (UPROPERTY) d'un acteur : « PanWorldSetup.ExposureBias »
		MaterialParam = 2,  // paramètre scalaire de MPC_Lune : « CleanFeelRelief »
		Special = 3,        // traité à la main par la colle : « cesium_sse »
	};

	struct TuningDef
	{
		const char* Id;          // stable : clé du fichier et du réseau
		const char* Group;       // section du menu
		const char* Label;
		const char* Hint;
		TuningScope Scope;
		TuningTarget Target;
		const char* TargetName;
		double Fallback;         // défaut si la cible ne donne pas sa valeur
		double Min;
		double Max;
		double Step;
		const char* Format;      // printf d'un double (« %.1f cm ») ; nullptr : bascule Oui / Non
		const char* Owner;       // qui doit fournir la cible quand elle manque (affiché grisé)
	};

	/** Groupes, dans l'ordre du menu. */
	struct TuningGroup
	{
		const char* Id;
		const char* Title;
	};
	const std::vector<TuningGroup>& TuningGroups();

	/** Tous les réglages (Proposition : liste à revoir à l'usage). */
	const std::vector<TuningDef>& TuningDefs();
	const TuningDef* FindTuning(const std::string& Id);
	inline bool IsToggle(const TuningDef& D) { return D.Format == nullptr; }

	/** Valeur bornée et, pour une bascule, ramenée à 0 ou 1. Faux si non finie. */
	bool ClampTuning(const TuningDef& D, double In, double& Out);

	/** Bilan d'une lecture de fichier ou d'une liste reçue de l'hôte. */
	struct TuningParseReport
	{
		int Applied = 0;     // valeurs prises
		int Clamped = 0;     // dont ramenées dans les bornes
		int Unknown = 0;     // clés inconnues (réglage retiré ou renommé) : ignorées
		int Malformed = 0;   // lignes illisibles : ignorées
		int OtherScope = 0;  // réglages de l'autre portée : ignorés
	};

	class TuningState
	{
	public:
		TuningState();

		/** Défaut lu sur la cible (une seule fois : les lectures suivantes sont ignorées). */
		void CaptureDefault(const std::string& Id, double Value);
		bool HasCapturedDefault(const std::string& Id) const;
		double Default(const std::string& Id) const;

		/** Valeur voulue : celle de l'utilisateur, sinon le défaut. */
		double Value(const std::string& Id) const;
		bool IsOverridden(const std::string& Id) const;

		/** Change un réglage (borné). Faux si l'identifiant est inconnu ou la valeur non finie. */
		bool Set(const std::string& Id, double Value);
		/** Revient au défaut. Faux si rien n'était changé. */
		bool Reset(const std::string& Id);
		/** Revient au défaut pour toute une portée ; renvoie le nombre de réglages touchés. */
		int ResetScope(TuningScope Scope);
		int CountOverridden(TuningScope Scope) const;

		/** « id=valeur » par ligne, dans l'ordre de la liste, point décimal. Seulement les réglages changés. */
		std::string Serialize(TuningScope Scope, bool bWithHeader) const;
		/** Lit ce que Serialize écrit (accepte aussi la virgule décimale). Avec bReplace,
		 *  les réglages de cette portée absents du texte reviennent au défaut. */
		TuningParseReport Parse(const std::string& Text, TuningScope Scope, bool bReplace);

		/** Compteur de changements (la colle sait ainsi quand écrire et sauver). */
		uint64_t Revision() const { return Rev; }
		/** Empreinte des valeurs voulues (tests). */
		uint64_t Hash() const;

	private:
		struct Slot
		{
			double Default = 0.0;
			double User = 0.0;
			bool bCaptured = false;
			bool bOverridden = false;
		};
		std::vector<Slot> Slots;  // dans l'ordre de TuningDefs()
		uint64_t Rev = 0;

		int IndexOf(const std::string& Id) const;
	};

	/** Nom du fichier, relatif au dossier Saved du projet. */
	inline constexpr const char* kTuningFileName = "Panselinos/Reglages.txt";
}
