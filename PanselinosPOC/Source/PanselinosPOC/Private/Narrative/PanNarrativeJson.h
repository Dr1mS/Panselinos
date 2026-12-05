// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Lecteur JSON minimal, en C++17 pur, sans exceptions (Unreal les désactive).
//
// Il ne sert qu'aux fichiers de Data/Narrative/ et à la table des durées de voix
// écrite par E0-9 (Data/Audio/voix_penelope.json). Il accepte le JSON standard
// (RFC 8259) : objets, tableaux, chaînes UTF-8 avec échappements \uXXXX (paires
// de substitution comprises), nombres, true, false, null. Les entiers sont lus
// exactement (int64) ; les autres nombres en double, sans dépendre de la locale.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Pan::Narrative::Json
{
	enum class Kind : uint8_t
	{
		Null = 0,
		Bool = 1,
		Number = 2,
		String = 3,
		Array = 4,
		Object = 5,
	};

	struct Value
	{
		Kind Type = Kind::Null;
		bool Bool = false;
		bool bIsInteger = false;  // nombre sans partie décimale ni exposant, qui tient dans un int64
		int64_t Integer = 0;
		double Number = 0.0;
		std::string String;
		std::vector<Value> Items;             // tableau
		std::vector<std::string> MemberKeys;  // objet : clés, dans l'ordre du fichier
		std::vector<Value> MemberValues;      // objet : valeurs, même ordre

		bool IsNull() const { return Type == Kind::Null; }
		bool IsObject() const { return Type == Kind::Object; }
		bool IsArray() const { return Type == Kind::Array; }
		bool IsString() const { return Type == Kind::String; }
		bool IsInteger() const { return Type == Kind::Number && bIsInteger; }
		bool IsBool() const { return Type == Kind::Bool; }

		/** Membre d'un objet, nullptr s'il n'existe pas (ou si ce n'est pas un objet). */
		const Value* Find(const char* Key) const;
	};

	/** Lit Text. En cas d'erreur, renvoie false et décrit l'erreur (ligne, colonne). */
	bool Parse(const std::string& Text, Value& Out, std::string& OutError);
}
