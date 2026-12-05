// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
// Lecteur JSON minimal (C++17 pur, sans dépendance), pour Data/Balance/ere0.json
// et tools/progsim/profils.json. Seuls les entiers sont acceptés comme nombres :
// les données d'équilibrage sont en entiers (contrats E0-0, règle 3).
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Pan::ProgSim
{
	class JsonValue
	{
	public:
		enum class Type { Null, Bool, Int, String, Array, Object };

		Type Kind = Type::Null;
		bool Bool = false;
		int64_t Int = 0;
		std::string Str;
		std::vector<JsonValue> Items;
		std::map<std::string, JsonValue> Members; // ordre des clés : alphabétique (sans importance ici)

		bool IsObject() const { return Kind == Type::Object; }
		bool IsArray() const { return Kind == Type::Array; }
		bool Has(const std::string& Key) const { return Kind == Type::Object && Members.count(Key) != 0; }
		/** Membre d'un objet ; une valeur nulle si absent. */
		const JsonValue& operator[](const std::string& Key) const;
	};

	/** Analyse un texte JSON. Renvoie false et remplit Error (avec la ligne) en cas d'erreur. */
	bool ParseJson(const std::string& Text, JsonValue& Out, std::string& Error);

	/** Lit un fichier entier. */
	bool ReadTextFile(const std::string& Path, std::string& Out);
}
