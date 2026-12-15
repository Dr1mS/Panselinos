// Pansélinos - QG évolutif (lot E0-18)
// Données du QG : plan des emplacements, modules, aires de capsules, capsules
// des achats, dépôts avancés, casiers. Lues dans PanselinosPOC/Data/Hq/qg_ere0.json.
//
// Sources : plan « Hub de l'ère 0 : le QG du Groupe Albédo » (validé par Adrien
// le 15 décembre 2026, section « Découpage en lots »), GDD v0.10 §1.4 (Indice
// affiché au QG), §3.6 (aucun plafond arbitraire), §3.8 (les achats de la
// Matrice descendent en capsule depuis la station Albédo). Tout le reste est
// une Proposition du lot E0-18, réglable dans le fichier de données.
//
// Entiers seulement dans le fichier (cm, degrés entiers, ms, millièmes) : le
// plan du QG est le même sur chaque PC. Les coûts (dépôt avancé, vestiaire)
// sont des valeurs d'équilibrage : le lot E0-17 les reprendra dans
// Data/Balance/ (seul écrivain de ce dossier) ; ils restent ici en attendant.
#pragma once

#include "Contracts/PanContracts.h"

#include <string>
#include <vector>

namespace Pan::Hq
{
	using namespace Pan::Contracts;

	/** Clé texte -> identifiant (KeyToId) : modules, emplacements, aires, QG. */
	using HqKey = uint32_t;

	/** Les quatre états du QG (plan du hub, « Le QG vu de dehors »). Valeurs stables. */
	enum class HqStage : uint8_t
	{
		None = 0,
		Landing = 1,       // capsule de l'équipe, pylône, trémie, petit pas de tir
		Prefab = 2,        // 1re capsule de la station devenue le hall (mur d'équipement, écran de l'Indice)
		Base = 3,          // globe, casiers, aire de capsules, lumières la nuit
		Headquarters = 4,  // garage, hologramme du PDG, ouverture sur l'ère 1
	};

	constexpr int kNumStages = 4;

	/** Clé stable de l'état (Data/Narrative/, journaux). */
	const char* StageKey(HqStage Stage);

	/** Un type de module. Le cœur ne connaît que ce qui change les règles ; le
	 *  reste (forme, lumières, hologramme) est l'affaire de la colle et de l'art. */
	struct ModuleDef
	{
		std::string Key;          // « hall », « salle_du_globe »…
		HqKey Id = 0;             // KeyToId(Key)
		HqStage Stage = HqStage::Landing;  // état du QG atteint quand ce module est construit
		uint32_t Lockers = 0;     // casiers ajoutés au QG (vestiaire : 16)
	};

	/** Un emplacement du plan, en repère local du QG (est, nord depuis l'origine). */
	struct SlotDef
	{
		std::string Key;
		HqKey Id = 0;
		HqKey Module = 0;         // ModuleDef::Id construit ici
		int32_t EastCm = 0;
		int32_t NorthCm = 0;
		int32_t HeadingDeg = 0;   // cap de la façade, 0 = nord, 90 = est
		int32_t RadiusCm = 0;     // empreinte au sol : disque qui doit être propre
		bool bInitial = false;    // présent dès l'atterrissage (pas de capsule)
	};

	/** Une aire où se posent les capsules de la station. */
	struct PadDef
	{
		std::string Key;
		HqKey Id = 0;
		int32_t EastCm = 0;
		int32_t NorthCm = 0;
		HqStage MinStage = HqStage::Landing;  // l'aire n'existe qu'à partir de cet état
	};

	/** Achat de la Matrice qui descend en capsule (GDD §3.8) et module que devient sa coque. */
	struct CapsuleDef
	{
		std::string NodeKey;      // clé du nœud dans Data/Balance/ (« balayette »)
		MatrixNodeId Node = 0;    // KeyToId(NodeKey)
		HqKey Module = 0;         // module que devient la coque vide
	};

	/** Ce qu'on achète pour bâtir (hors Matrice : achats répétables). Valeurs stables. */
	enum class BuildKind : uint8_t
	{
		None = 0,
		ForwardDepot = 1,  // dépôt avancé : pylône, trémie et petit pas de tir posés sur la balise
		Changing = 2,      // vestiaire : 16 casiers de plus au QG
	};

	const char* BuildKindKey(BuildKind Kind);

	struct HqData
	{
		std::string HqKeyText;               // clé du premier QG (« qg_tranquillite »)
		std::vector<ModuleDef> Modules;
		std::vector<SlotDef> Slots;
		std::vector<PadDef> Pads;
		int32_t PadRadiusCm = 300;           // rayon de chaque aire de capsules
		std::vector<CapsuleDef> Capsules;

		// Descente des capsules (Proposition : la station détache la capsule dès l'achat).
		int32_t DescentAltitudeM = 3000;
		GameTimeMs DescentMs = 20000;
		/** Vrai : l'outil n'est utilisable qu'à l'atterrissage de sa capsule.
		 *  Faux : il l'est dès l'achat, la capsule n'est qu'un spectacle. */
		bool bToolOnLanding = true;

		// Construction sur du propre.
		Permil BuildCleanPermil = 750;       // part de l'empreinte qui doit être propre
		GameTimeMs CheckEveryMs = 1000;      // fréquence de la mesure par l'hôte

		// Casiers.
		uint32_t LockersPerHq = 16;
		HqStage LockersVisibleStage = HqStage::Base;
		HqStage NightLightsStage = HqStage::Base;

		// Dépôts avancés.
		HqStage DepotMinStage = HqStage::Base;
		int32_t DepotRadiusCm = 500;
		Permil DepotCleanPermil = 750;
		int32_t DepotMinSpacingM = 200;
		CurrencyAmounts DepotCost;           // à reprendre par E0-17
		CurrencyAmounts ChangingCost;        // à reprendre par E0-17

		const ModuleDef* FindModule(HqKey Id) const;
		const SlotDef* FindSlot(HqKey Id) const;
		const CapsuleDef* FindCapsule(MatrixNodeId Node) const;
		/** Rang de l'emplacement dans Slots, -1 s'il est inconnu. */
		int SlotIndexOf(HqKey Slot) const;
	};

	/** Lit et vérifie le fichier (clés uniques, références connues, une seule
	 *  capsule par nœud, chaque capsule a au moins un emplacement de son module,
	 *  empreintes initiales et emplacements qui ne se chevauchent pas, tout dans
	 *  un rayon de MaxRadiusCm). Erreur en français. */
	bool LoadHqData(const std::string& JsonText, HqData& Out, std::string& OutError);

	/** Rayon du QG (plan du hub : « tout tient dans un rayon d'environ 40 m »). */
	constexpr int32_t kMaxHqRadiusCm = 4000;
}
