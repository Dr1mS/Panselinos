// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
#include "PsJson.h"

#include <fstream>
#include <limits>
#include <sstream>

namespace Pan::ProgSim
{
	const JsonValue& JsonValue::operator[](const std::string& Key) const
	{
		static const JsonValue Null;
		if (Kind != Type::Object)
			return Null;
		auto It = Members.find(Key);
		return It == Members.end() ? Null : It->second;
	}

	namespace
	{
		struct Parser
		{
			const std::string& S;
			size_t P = 0;
			std::string Error;

			bool Fail(const std::string& Msg)
			{
				if (Error.empty())
				{
					int Line = 1;
					for (size_t I = 0; I < P && I < S.size(); ++I)
						if (S[I] == '\n')
							++Line;
					Error = "ligne " + std::to_string(Line) + " : " + Msg;
				}
				return false;
			}

			void SkipWs()
			{
				while (P < S.size() && (S[P] == ' ' || S[P] == '\t' || S[P] == '\n' || S[P] == '\r'))
					++P;
			}

			bool Literal(const char* Word)
			{
				size_t N = 0;
				while (Word[N])
					++N;
				if (S.compare(P, N, Word) != 0)
					return Fail(std::string("attendu ") + Word);
				P += N;
				return true;
			}

			bool ParseString(std::string& Out)
			{
				if (P >= S.size() || S[P] != '"')
					return Fail("chaîne attendue");
				++P;
				while (P < S.size() && S[P] != '"')
				{
					char C = S[P++];
					if (C == '\\')
					{
						if (P >= S.size())
							return Fail("échappement incomplet");
						char E = S[P++];
						switch (E)
						{
						case '"': Out += '"'; break;
						case '\\': Out += '\\'; break;
						case '/': Out += '/'; break;
						case 'n': Out += '\n'; break;
						case 't': Out += '\t'; break;
						case 'r': Out += '\r'; break;
						case 'b': Out += '\b'; break;
						case 'f': Out += '\f'; break;
						case 'u':
						{
							if (P + 4 > S.size())
								return Fail("\\u incomplet");
							unsigned Code = 0;
							for (int I = 0; I < 4; ++I)
							{
								char H = S[P++];
								Code <<= 4;
								if (H >= '0' && H <= '9') Code |= unsigned(H - '0');
								else if (H >= 'a' && H <= 'f') Code |= unsigned(H - 'a' + 10);
								else if (H >= 'A' && H <= 'F') Code |= unsigned(H - 'A' + 10);
								else return Fail("\\u invalide");
							}
							// UTF-8 (plan multilingue de base seulement : suffisant pour des commentaires)
							if (Code < 0x80) Out += char(Code);
							else if (Code < 0x800) { Out += char(0xC0 | (Code >> 6)); Out += char(0x80 | (Code & 0x3F)); }
							else { Out += char(0xE0 | (Code >> 12)); Out += char(0x80 | ((Code >> 6) & 0x3F)); Out += char(0x80 | (Code & 0x3F)); }
							break;
						}
						default: return Fail("échappement inconnu");
						}
					}
					else
						Out += C;
				}
				if (P >= S.size())
					return Fail("chaîne non terminée");
				++P;
				return true;
			}

			bool ParseNumber(JsonValue& Out)
			{
				bool Neg = false;
				if (S[P] == '-')
				{
					Neg = true;
					++P;
				}
				if (P >= S.size() || S[P] < '0' || S[P] > '9')
					return Fail("nombre invalide");
				uint64_t V = 0;
				while (P < S.size() && S[P] >= '0' && S[P] <= '9')
				{
					uint64_t D = uint64_t(S[P] - '0');
					if (V > (uint64_t(std::numeric_limits<int64_t>::max()) - D) / 10)
						return Fail("entier trop grand");
					V = V * 10 + D;
					++P;
				}
				if (P < S.size() && (S[P] == '.' || S[P] == 'e' || S[P] == 'E'))
					return Fail("nombre non entier : les données d'équilibrage sont en entiers");
				Out.Kind = JsonValue::Type::Int;
				Out.Int = Neg ? -int64_t(V) : int64_t(V);
				return true;
			}

			bool ParseValue(JsonValue& Out, int Depth)
			{
				if (Depth > 64)
					return Fail("imbrication trop profonde");
				SkipWs();
				if (P >= S.size())
					return Fail("valeur attendue");
				char C = S[P];
				if (C == '{')
				{
					Out.Kind = JsonValue::Type::Object;
					++P;
					SkipWs();
					if (P < S.size() && S[P] == '}')
					{
						++P;
						return true;
					}
					for (;;)
					{
						SkipWs();
						std::string Key;
						if (!ParseString(Key))
							return false;
						if (Out.Members.count(Key))
							return Fail("clé en double : " + Key);
						SkipWs();
						if (P >= S.size() || S[P] != ':')
							return Fail("':' attendu");
						++P;
						if (!ParseValue(Out.Members[Key], Depth + 1))
							return false;
						SkipWs();
						if (P < S.size() && S[P] == ',')
						{
							++P;
							continue;
						}
						if (P < S.size() && S[P] == '}')
						{
							++P;
							return true;
						}
						return Fail("',' ou '}' attendu");
					}
				}
				if (C == '[')
				{
					Out.Kind = JsonValue::Type::Array;
					++P;
					SkipWs();
					if (P < S.size() && S[P] == ']')
					{
						++P;
						return true;
					}
					for (;;)
					{
						Out.Items.emplace_back();
						if (!ParseValue(Out.Items.back(), Depth + 1))
							return false;
						SkipWs();
						if (P < S.size() && S[P] == ',')
						{
							++P;
							continue;
						}
						if (P < S.size() && S[P] == ']')
						{
							++P;
							return true;
						}
						return Fail("',' ou ']' attendu");
					}
				}
				if (C == '"')
				{
					Out.Kind = JsonValue::Type::String;
					return ParseString(Out.Str);
				}
				if (C == 't')
				{
					Out.Kind = JsonValue::Type::Bool;
					Out.Bool = true;
					return Literal("true");
				}
				if (C == 'f')
				{
					Out.Kind = JsonValue::Type::Bool;
					Out.Bool = false;
					return Literal("false");
				}
				if (C == 'n')
				{
					Out.Kind = JsonValue::Type::Null;
					return Literal("null");
				}
				return ParseNumber(Out);
			}
		};
	}

	bool ParseJson(const std::string& Text, JsonValue& Out, std::string& Error)
	{
		Parser Ps{ Text, 0, std::string() };
		Out = JsonValue();
		// Marque d'ordre des octets UTF-8 éventuelle.
		if (Text.size() >= 3 && static_cast<unsigned char>(Text[0]) == 0xEF && static_cast<unsigned char>(Text[1]) == 0xBB && static_cast<unsigned char>(Text[2]) == 0xBF)
			Ps.P = 3;
		if (!Ps.ParseValue(Out, 0))
		{
			Error = Ps.Error;
			return false;
		}
		Ps.SkipWs();
		if (Ps.P != Text.size())
		{
			Ps.Fail("texte après la valeur");
			Error = Ps.Error;
			return false;
		}
		return true;
	}

	bool ReadTextFile(const std::string& Path, std::string& Out)
	{
		std::ifstream F(Path, std::ios::binary);
		if (!F)
			return false;
		std::ostringstream Ss;
		Ss << F.rdbuf();
		Out = Ss.str();
		return true;
	}
}
