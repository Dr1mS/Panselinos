// Pansélinos - Visière (lot E0-7)
// Textes de la visière : clés de tables de chaînes et nombres, rendus au dernier moment.
//
// C++17 pur, aucun en-tête Unreal : testé hors moteur (tools/ui/).
//
// Règle 6 des contrats : les vues portent des clés, jamais des phrases. La
// visière garde cette règle jusqu'au bout : le modèle produit des VisorText
// (une clé de table et ses arguments, eux-mêmes des VisorText), et seule la
// colle les rend en texte, avec la table de la langue du joueur. Les nombres
// restent des entiers jusqu'au rendu, qui pose la virgule et les espaces des
// milliers de la langue (« 12 480,5 » en français).
//
// Tables :
// - Ui        : la table de la visière, tools/ui/textes_fr.csv, compilée dans
//               le module (Private/UI/PanVisorTexts.inl) ;
// - Narrative : la table de P.É.N.É.L.O.P.E. (E0-6, Data/Narrative/textes_fr.csv) ;
// - Heritage  : les textes de la Base Tranquillité (E0-8, Data/Heritage/textes_fr.json).
// Les deux dernières sont lues par la colle (ITextResolver).
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Pan::Visor
{
	enum class TextTable : uint8_t
	{
		Literal = 0,    // Key est le texte lui-même (rare : noms propres venus des données)
		Number = 1,     // nombre entier Number / 10^Decimals, formaté au rendu
		Ui = 2,         // table de la visière (ce lot)
		Narrative = 3,  // table de P.É.N.É.L.O.P.E. (E0-6)
		Heritage = 4,   // textes du patrimoine (E0-8)
	};

	/** Ton d'un texte ou d'un repère : la colle en tire la couleur (palette de SPanVisor.h). */
	enum class Tone : uint8_t
	{
		Normal = 0,
		Dim = 1,
		Good = 2,
		Warning = 3,
		Heritage = 4,  // sobre : musée en plein air (GDD §6)
		Accent = 5,
		Amber = 6,     // ambre du réseau Albédo : QG, dépôts, pylônes (plan du hub, E0-20)
	};

	/** Texte à afficher : une clé et ses arguments ({0}, {1}... dans le texte de la clé). */
	struct VisorText
	{
		TextTable Table = TextTable::Ui;
		std::string Key;
		std::vector<VisorText> Args;
		int64_t Number = 0;
		uint8_t Decimals = 0;
		bool bTrimZeros = false;  // « 1,5 » plutôt que « 1,500 »

		bool IsEmpty() const { return Table != TextTable::Number && Key.empty(); }
		bool operator==(const VisorText& O) const;
		bool operator!=(const VisorText& O) const { return !(*this == O); }
	};

	VisorText Ui(const char* Key);
	VisorText Ui(const char* Key, std::vector<VisorText> Args);
	VisorText FromTable(TextTable Table, std::string Key);
	VisorText Literal(std::string Text);
	/** Scaled / 10^Decimals, par exemple Num(3125, 2) = « 31,25 ». */
	VisorText Num(int64_t Scaled, int Decimals);
	/** Comme Num, sans les zéros inutiles après la virgule (« 1,5 », « 2 »). */
	VisorText NumTrim(int64_t Scaled, int Decimals);

	/** Textes des tables tenues par d'autres lots (E0-6, E0-8), fournis par la colle. */
	class ITextResolver
	{
	public:
		virtual ~ITextResolver() = default;
		/** Vrai et Out rempli (UTF-8) si la clé existe dans la table. */
		virtual bool Resolve(TextTable Table, const std::string& Key, std::string& Out) const = 0;
	};

	namespace Detail
	{
		struct TextEntry
		{
			const char* Key;
			const char* Text;
		};
	}

	/** Table de chaînes de la visière. */
	class UiStrings
	{
	public:
		/** Table française compilée (tools/ui/textes_fr.csv). */
		static const UiStrings& French();

		UiStrings(const Detail::TextEntry* InEntries, size_t InCount);

		bool Find(const std::string& Key, std::string& Out) const;
		bool Has(const std::string& Key) const;
		size_t Size() const { return Count; }
		const Detail::TextEntry& At(size_t I) const { return Entries[I]; }

		/** Séparateur décimal et séparateur des milliers (clés _decimal et _milliers). */
		const std::string& DecimalSeparator() const { return Decimal; }
		const std::string& ThousandsSeparator() const { return Thousands; }

	private:
		const Detail::TextEntry* Entries = nullptr;
		size_t Count = 0;
		std::string Decimal = ".";
		std::string Thousands = ",";
	};

	/** Remplace {0}, {1}... par Args. Une marque sans argument reste telle quelle. */
	std::string Substitute(const std::string& Pattern, const std::vector<std::string>& Args);

	/** Nombre formaté avec les séparateurs de la table. */
	std::string FormatNumber(int64_t Scaled, int Decimals, bool bTrimZeros, const UiStrings& Strings);

	/** Texte final en UTF-8. Une clé introuvable s'affiche « [clé] » : visible en
	 *  jeu comme en test, jamais une ligne vide silencieuse. External peut être nul
	 *  (les clés Narrative et Heritage s'affichent alors « [clé] »). */
	std::string Render(const VisorText& Text, const UiStrings& Strings, const ITextResolver* External);

	/** Vrai si le rendu contient une clé introuvable (tests). */
	bool HasMissingKey(const VisorText& Text, const UiStrings& Strings, const ITextResolver* External);
}
