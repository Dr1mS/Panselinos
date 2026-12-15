// Pansélinos - Art et son du hub (lot E0-21)
// Lecteur JSON minimal, C++17 pur, pour Data/HubArt/hub_art.json (copie du lecteur du lot E0-3, dans l'espace de noms du lot :
// chaque lot garde le sien, comme E0-4 et E0-6).
//
// Interne au lot : les entiers sont lus exactement (int64), sans passer par un
// double, pour que les valeurs d'équilibrage restent identiques sur chaque PC.
// Les nombres à virgule sont acceptés par le lecteur mais rejetés par le
// chargeur des réglages (PanHubArtSettings : le schéma n'a que des entiers).
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::HubArt::Json
{
	enum class Type : uint8_t
	{
		Null,
		Bool,
		Integer,   // entier exact (int64)
		Fraction,  // nombre avec virgule ou exposant (texte gardé tel quel)
		String,
		Array,
		Object,
	};

	struct Value
	{
		Type Kind = Type::Null;
		bool Bool = false;
		int64_t Integer = 0;
		std::string Text;  // chaîne, ou texte d'un nombre à virgule
		std::vector<Value> Items;
		// Membres d'un objet, en deux tableaux parallèles : un vector<pair<string,
		// Value>> dans Value ne compile pas sous clang en C++20 (Unreal 5).
		std::vector<std::string> MemberKeys;
		std::vector<Value> MemberValues;

		/** Membre d'un objet, nullptr s'il manque (ou si ce n'est pas un objet). */
		const Value* Find(const char* Key) const;
		bool IsObject() const { return Kind == Type::Object; }
		bool IsArray() const { return Kind == Type::Array; }
		bool IsInteger() const { return Kind == Type::Integer; }
		bool IsString() const { return Kind == Type::String; }
		bool IsBool() const { return Kind == Type::Bool; }
	};

	/** Analyse Text. Renvoie false et une erreur en français (avec la ligne) si le
	 *  texte n'est pas du JSON valide. Profondeur limitée à 64. */
	bool Parse(const std::string& Text, Value& Out, std::string& OutError);
}
