// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Données du récit de l'ère 0 : chaîne d'objectifs et lignes de P.É.N.É.L.O.P.E.
//
// Source : PanselinosPOC/Data/Narrative/ere0.json (forme décrite dans
// tools/narrative/README.md). C++17 pur, aucun en-tête Unreal.
//
// GDD v0.10 : ton et exemples de lignes (§1.4), patrimoine (§2.3), jalons (§3.5),
// aucun gag à moins de 50 m d'un site (§6), radio et bips Apollo (§6).
// Ce que le GDD ne fixe pas (chaîne d'objectifs, règles du sélecteur, la plupart
// des lignes) est une Proposition, marquée comme telle dans les données.
#pragma once

#include "Contracts/PanContracts.h"

#include <string>
#include <vector>

namespace Pan::Narrative
{
	namespace Ct = Pan::Contracts;

	/** Version de la forme de ere0.json lue par ce code. */
	constexpr int kNarrativeFormatVersion = 1;

	/** Ton d'une ligne. Une ligne humoristique ne joue jamais près d'un site
	 *  historique (GDD §6). */
	enum class LineTone : uint8_t
	{
		Sober = 0,      // "sobre" : information, consigne, patrimoine
		Humorous = 1,   // "humour" : satire de l'entreprise (GDD §1.4)
	};

	/** Priorité dans la file (0 = la plus haute). */
	enum class LinePriority : uint8_t
	{
		Objective = 0,  // "objectif" : annonce ou fin d'un objectif
		Help = 1,       // "aide" : consigne utile maintenant (réserve pleine, relance)
		Comment = 2,    // "commentaire" : réaction à un événement
		Ambient = 3,    // "ambiance" : quand la radio est silencieuse depuis longtemps
	};

	/** À qui l'événement déclencheur doit appartenir. */
	enum class Audience : uint8_t
	{
		Anyone = 0,  // "equipe" : tout événement, quel que soit le joueur
		Me = 1,      // "moi" : seulement le joueur local
		Others = 2,  // "autres" : un autre joueur que le joueur local
	};

	enum class TriggerKind : uint8_t
	{
		Event = 0,         // un événement du bus (contrat 6)
		Reminder = 1,      // relance d'un objectif resté actif trop longtemps
		SiteApproach = 2,  // le joueur local passe sous une distance d'un site
		Silence = 3,       // la radio est muette depuis longtemps (lignes d'ambiance)
	};

	struct LineTrigger
	{
		TriggerKind Kind = TriggerKind::Event;

		// Event
		Ct::GameEventType Event = Ct::GameEventType::None;
		bool bHasRef = false;
		uint64_t Ref = 0;
		bool bHasValue = false;
		int64_t Value = 0;
		bool bHasMinValue = false;
		int64_t MinValue = 0;
		Audience Who = Audience::Anyone;

		// Reminder : objectifs concernés
		std::vector<Ct::ObjectiveId> Objectives;

		// SiteApproach
		Ct::SiteId Site = 0;
		std::string SiteKey;
		double RadiusM = 0.0;
	};

	struct LineDef
	{
		std::string Key;          // "pen_..." : clé de la table de chaînes et de la voix (E0-9)
		Ct::LineId Id = 0;         // KeyToId(Key)
		std::string Text;         // sous-titre français
		std::string SpokenText;   // forme dite si elle diffère (sinon vide)
		LineTone Tone = LineTone::Sober;
		LinePriority Priority = LinePriority::Comment;
		bool bOnce = false;               // au plus une fois par partie et par joueur
		Ct::GameTimeMs CooldownMs = 0;     // délai minimal entre deux passages de la même ligne
		Ct::GameTimeMs TtlMs = 0;          // durée de validité dans la file (0 = réglage par priorité)
		bool bFromGdd = false;            // reprise d'un exemple du GDD (sinon Proposition)
		std::string Group;                // "groupe" : variantes d'une même réaction ; la première
		                                  // disponible est dite, le réarmement vaut pour le groupe
		std::vector<LineTrigger> Triggers;

		// Conditions d'état (lot E0-23, Proposition) : vérifiées à la mise en file
		// et, pour les lignes d'ambiance, au moment de parler.
		std::vector<uint64_t> RequiredFlags;   // "si" : drapeaux qui doivent être levés (KeyToId)
		std::vector<std::string> RequiredFlagKeys;
		std::vector<uint64_t> ExcludedFlags;   // "sauf" : drapeaux qui doivent être baissés (KeyToId)
		std::vector<std::string> ExcludedFlagKeys;
		bool bHasAfter = false;               // "apres" : au moins AfterCount événements AfterEvent reçus
		Ct::GameEventType AfterEvent = Ct::GameEventType::None;
		int64_t AfterCount = 0;
	};

	/** Comment un objectif se termine. Les conditions ne lisent que des faits
	 *  connus de l'hôte (événements de portée Host, surface de l'équipe), pour que
	 *  l'hôte fasse autorité sur la chaîne (GDD §4.1). */
	enum class ConditionKind : uint8_t
	{
		TeamArea = 0,    // "surface_equipe" : surface nettoyée de l'équipe >= Target (cm²)
		EventCount = 1,  // "evenement" : nombre cumulé d'événements (filtrés) >= Target
	};

	enum class ObjectiveUnit : uint8_t
	{
		Count = 0,  // nombre d'événements
		Cm2 = 1,    // surface, à afficher en m²
	};

	/** Où pointe le marqueur de l'objectif. */
	enum class MarkerKind : uint8_t
	{
		Anchor = 0,        // "ancre" : un point du monde nommé (dépôt, site, chantier)
		MatrixScreen = 1,  // "matrice" : l'écran de la Matrice de Productivité sur la visière
	};

	struct ObjectiveDef
	{
		std::string Key;       // "obj_..." : clé de la table de chaînes (titre court)
		Ct::ObjectiveId Id = 0; // KeyToId(Key)
		std::string Title;     // titre français affiché sur la visière
		ConditionKind Condition = ConditionKind::EventCount;
		Ct::GameEventType Event = Ct::GameEventType::None;
		bool bHasRef = false;
		uint64_t Ref = 0;
		int64_t Target = 1;
		ObjectiveUnit Unit = ObjectiveUnit::Count;
		MarkerKind Marker = MarkerKind::Anchor;
		std::string AnchorKey;          // si Marker == Anchor
		Ct::GameTimeMs ReminderDelayMs = 0;  // 0 = jamais de relance
		int MaxReminders = 0;
	};

	/** Réglages du sélecteur (section "reglages" du fichier). */
	struct NarrativeSettings
	{
		Ct::GameTimeMs MinGapMs = 20000;          // écart minimal entre deux débuts de ligne (critère du lot)
		Ct::GameTimeMs MinPauseMs = 1000;         // silence minimal après la fin d'une ligne
		Ct::GameTimeMs SilenceMs = 300000;        // radio muette depuis ce temps : ligne d'ambiance
		Ct::GameTimeMs TtlObjectiveMs = 120000;   // validité dans la file, par priorité
		Ct::GameTimeMs TtlHelpMs = 45000;
		Ct::GameTimeMs TtlCommentMs = 45000;
		Ct::GameTimeMs TtlAmbientMs = 15000;
		double HumorBufferM = 30.0;              // marge ajoutée au rayon calme pour COMMENCER une ligne humoristique
		int MsPerChar = 70;                      // durée estimée sans fichier de voix : ~14 caractères/s
		Ct::GameTimeMs MinLineMs = 2500;
		Ct::GameTimeMs RadioMs = 600;             // bip d'ouverture et souffle, ajoutés à l'estimation
	};

	struct NarrativeData
	{
		int FormatVersion = 0;
		NarrativeSettings Settings;
		std::vector<ObjectiveDef> Objectives;  // dans l'ordre de la chaîne
		std::vector<LineDef> Lines;

		const LineDef* FindLine(Ct::LineId Id) const;
		const LineDef* FindLine(const std::string& Key) const;
		int FindObjectiveIndex(Ct::ObjectiveId Id) const;  // -1 si absent
	};

	/** Lit et valide ere0.json. Échoue (avec un message en français) si une clé
	 *  est inconnue, en double ou en collision de KeyToId, si un événement n'existe
	 *  pas dans le contrat 6, si un objectif n'a ni condition vérifiable ni
	 *  marqueur, ou si une ligne liée à un site ou à un scan n'est pas sobre. */
	bool LoadNarrativeData(const std::string& JsonText, NarrativeData& Out, std::string& OutError);

	/** Lit la table des durées de voix écrite par E0-9 (Data/Audio/voix_penelope.json) :
	 *  { "lignes": { "pen_xxx": { "duree_ms": 4200, ... }, ... } }.
	 *  Ajoute à Out une paire (LineId, durée) par ligne trouvée. */
	struct VoiceDuration
	{
		Ct::LineId Line = 0;
		uint32_t DurationMs = 0;
	};
	bool LoadVoiceDurations(const std::string& JsonText, std::vector<VoiceDuration>& Out, std::string& OutError);

	/** Nom stable d'un type d'événement (kGameEventInfos), nullptr si inconnu. */
	const char* EventName(Ct::GameEventType Type);

	/** Durée estimée d'une ligne sans fichier de voix (ms). */
	uint32_t EstimateLineDurationMs(const LineDef& Line, const NarrativeSettings& Settings);
}
