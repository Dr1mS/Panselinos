// Pansélinos - Économie de l'ère 0 (lot E0-4)
// Lecteur JSON minimal, privé au lot : juste ce qu'il faut pour lire
// Data/Balance/ere0.json sans dépendre d'Unreal (FJsonObject) ni d'une
// bibliothèque tierce. C++17 pur, sans exception (Unreal compile sans).
//
// Accepte le JSON standard (RFC 8259). Les nombres sont gardés en texte et
// convertis en entier à la demande : un nombre à virgule ou en notation
// exponentielle n'est jamais un entier valide (les données d'équilibrage sont
// en entiers, voir docs/contrats/ere0.md, règle 3).
#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace Pan::Economy::Json
{
	enum class Kind : uint8_t
	{
		Null,
		Bool,
		Number,
		String,
		Array,
		Object,
	};

	struct Value
	{
		Kind Type = Kind::Null;
		bool Bool = false;
		std::string Text;                                      // chaîne décodée (UTF-8), ou texte du nombre
		std::vector<Value> Items;                              // tableau, ou valeurs des membres d'un objet
		std::vector<std::string> Keys;                         // objet : clés, dans l'ordre du fichier (Keys[i] -> Items[i])
		// Deux tableaux parallèles plutôt qu'un vector<pair<string, Value>> :
		// pair exige un type complet, ce que C++20 (Unreal 5) vérifie.

		bool IsObject() const { return Type == Kind::Object; }
		bool IsArray() const { return Type == Kind::Array; }
		bool IsString() const { return Type == Kind::String; }
		bool IsBool() const { return Type == Kind::Bool; }
		bool IsNumber() const { return Type == Kind::Number; }

		/** Membre d'un objet, nullptr s'il manque (ou si ce n'est pas un objet). */
		const Value* Find(const char* Name) const;

		/** Entier signé 64 bits si le nombre en est un (pas de « . », pas de « e »,
		 *  dans les bornes). */
		bool AsInt64(int64_t& Out) const;
	};

	/** Analyse Text. En cas d'erreur, renvoie false et décrit l'erreur (ligne,
	 *  colonne) dans OutError. Clés en double dans un objet : erreur. */
	bool Parse(const std::string& Text, Value& Out, std::string& OutError);
}
