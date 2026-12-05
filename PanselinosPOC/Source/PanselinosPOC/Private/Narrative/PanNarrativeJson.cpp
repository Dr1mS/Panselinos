// Pansélinos - P.É.N.É.L.O.P.E. et objectifs (lot E0-6)
// Lecteur JSON minimal (voir PanNarrativeJson.h).
#include "PanNarrativeJson.h"

#include <cstring>

namespace Pan::Narrative::Json
{
	const Value* Value::Find(const char* Key) const
	{
		if (Type != Kind::Object) return nullptr;
		for (size_t I = 0; I < MemberKeys.size(); ++I)
		{
			if (MemberKeys[I] == Key) return &MemberValues[I];
		}
		return nullptr;
	}

	namespace
	{
		constexpr int kMaxDepth = 64;

		class JsonReader
		{
		public:
			JsonReader(const std::string& InText, std::string& InError) : Text(InText), Error(InError) {}

			bool ReadDocument(Value& Out)
			{
				// Marque d'ordre des octets UTF-8 tolérée en tête de fichier.
				if (Text.size() >= 3 && static_cast<unsigned char>(Text[0]) == 0xEF && static_cast<unsigned char>(Text[1]) == 0xBB
					&& static_cast<unsigned char>(Text[2]) == 0xBF)
				{
					Pos = 3;
				}
				SkipSpace();
				if (!ReadValue(Out, 0)) return false;
				SkipSpace();
				if (Pos != Text.size()) return Fail("texte en trop après la valeur");
				return true;
			}

		private:
			const std::string& Text;
			std::string& Error;
			size_t Pos = 0;

			bool Fail(const char* What)
			{
				size_t Line = 1;
				size_t Column = 1;
				for (size_t I = 0; I < Pos && I < Text.size(); ++I)
				{
					if (Text[I] == '\n')
					{
						++Line;
						Column = 1;
					}
					else
					{
						++Column;
					}
				}
				Error = std::string("JSON, ligne ") + std::to_string(Line) + ", colonne " + std::to_string(Column) + " : " + What;
				return false;
			}

			bool AtEnd() const { return Pos >= Text.size(); }
			char Peek() const { return AtEnd() ? '\0' : Text[Pos]; }

			void SkipSpace()
			{
				while (!AtEnd())
				{
					const char C = Text[Pos];
					if (C == ' ' || C == '\t' || C == '\n' || C == '\r') ++Pos;
					else break;
				}
			}

			bool Expect(const char* Word)
			{
				const size_t Len = std::strlen(Word);
				if (Text.compare(Pos, Len, Word) != 0) return Fail("mot inconnu");
				Pos += Len;
				return true;
			}

			bool ReadValue(Value& Out, int Depth)
			{
				if (Depth > kMaxDepth) return Fail("imbrication trop profonde");
				Out = Value();
				switch (Peek())
				{
				case '{': return ReadObject(Out, Depth);
				case '[': return ReadArray(Out, Depth);
				case '"':
					Out.Type = Kind::String;
					return ReadString(Out.String);
				case 't':
					Out.Type = Kind::Bool;
					Out.Bool = true;
					return Expect("true");
				case 'f':
					Out.Type = Kind::Bool;
					Out.Bool = false;
					return Expect("false");
				case 'n':
					Out.Type = Kind::Null;
					return Expect("null");
				default:
					return ReadNumber(Out);
				}
			}

			bool ReadObject(Value& Out, int Depth)
			{
				Out.Type = Kind::Object;
				++Pos;  // {
				SkipSpace();
				if (Peek() == '}')
				{
					++Pos;
					return true;
				}
				for (;;)
				{
					SkipSpace();
					if (Peek() != '"') return Fail("clé attendue");
					std::string Key;
					if (!ReadString(Key)) return false;
					for (const std::string& Existing : Out.MemberKeys)
					{
						if (Existing == Key) return Fail("clé en double dans un objet");
					}
					SkipSpace();
					if (Peek() != ':') return Fail("« : » attendu");
					++Pos;
					SkipSpace();
					Value Member;
					if (!ReadValue(Member, Depth + 1)) return false;
					Out.MemberKeys.push_back(std::move(Key));
					Out.MemberValues.push_back(std::move(Member));
					SkipSpace();
					if (Peek() == ',')
					{
						++Pos;
						continue;
					}
					if (Peek() == '}')
					{
						++Pos;
						return true;
					}
					return Fail("« , » ou « } » attendu");
				}
			}

			bool ReadArray(Value& Out, int Depth)
			{
				Out.Type = Kind::Array;
				++Pos;  // [
				SkipSpace();
				if (Peek() == ']')
				{
					++Pos;
					return true;
				}
				for (;;)
				{
					SkipSpace();
					Value Item;
					if (!ReadValue(Item, Depth + 1)) return false;
					Out.Items.push_back(std::move(Item));
					SkipSpace();
					if (Peek() == ',')
					{
						++Pos;
						continue;
					}
					if (Peek() == ']')
					{
						++Pos;
						return true;
					}
					return Fail("« , » ou « ] » attendu");
				}
			}

			static void AppendUtf8(std::string& Out, uint32_t Cp)
			{
				if (Cp < 0x80)
				{
					Out.push_back(static_cast<char>(Cp));
				}
				else if (Cp < 0x800)
				{
					Out.push_back(static_cast<char>(0xC0u | (Cp >> 6)));
					Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
				}
				else if (Cp < 0x10000)
				{
					Out.push_back(static_cast<char>(0xE0u | (Cp >> 12)));
					Out.push_back(static_cast<char>(0x80u | ((Cp >> 6) & 0x3Fu)));
					Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
				}
				else
				{
					Out.push_back(static_cast<char>(0xF0u | (Cp >> 18)));
					Out.push_back(static_cast<char>(0x80u | ((Cp >> 12) & 0x3Fu)));
					Out.push_back(static_cast<char>(0x80u | ((Cp >> 6) & 0x3Fu)));
					Out.push_back(static_cast<char>(0x80u | (Cp & 0x3Fu)));
				}
			}

			bool ReadHex4(uint32_t& Out)
			{
				Out = 0;
				for (int I = 0; I < 4; ++I)
				{
					if (AtEnd()) return Fail("échappement \\u incomplet");
					const char C = Text[Pos++];
					uint32_t Digit = 0;
					if (C >= '0' && C <= '9') Digit = static_cast<uint32_t>(C - '0');
					else if (C >= 'a' && C <= 'f') Digit = static_cast<uint32_t>(C - 'a' + 10);
					else if (C >= 'A' && C <= 'F') Digit = static_cast<uint32_t>(C - 'A' + 10);
					else return Fail("chiffre hexadécimal attendu");
					Out = (Out << 4) | Digit;
				}
				return true;
			}

			bool ReadString(std::string& Out)
			{
				++Pos;  // "
				Out.clear();
				for (;;)
				{
					if (AtEnd()) return Fail("chaîne non terminée");
					const char C = Text[Pos++];
					if (C == '"') return true;
					if (static_cast<unsigned char>(C) < 0x20) return Fail("caractère de contrôle dans une chaîne");
					if (C != '\\')
					{
						Out.push_back(C);
						continue;
					}
					if (AtEnd()) return Fail("échappement incomplet");
					const char E = Text[Pos++];
					switch (E)
					{
					case '"': Out.push_back('"'); break;
					case '\\': Out.push_back('\\'); break;
					case '/': Out.push_back('/'); break;
					case 'b': Out.push_back('\b'); break;
					case 'f': Out.push_back('\f'); break;
					case 'n': Out.push_back('\n'); break;
					case 'r': Out.push_back('\r'); break;
					case 't': Out.push_back('\t'); break;
					case 'u':
					{
						uint32_t Cp = 0;
						if (!ReadHex4(Cp)) return false;
						if (Cp >= 0xD800 && Cp <= 0xDBFF)
						{
							if (Text.compare(Pos, 2, "\\u") != 0) return Fail("paire de substitution incomplète");
							Pos += 2;
							uint32_t Low = 0;
							if (!ReadHex4(Low)) return false;
							if (Low < 0xDC00 || Low > 0xDFFF) return Fail("paire de substitution invalide");
							Cp = 0x10000u + ((Cp - 0xD800u) << 10) + (Low - 0xDC00u);
						}
						else if (Cp >= 0xDC00 && Cp <= 0xDFFF)
						{
							return Fail("substitution basse isolée");
						}
						AppendUtf8(Out, Cp);
						break;
					}
					default: return Fail("échappement inconnu");
					}
				}
			}

			static bool IsDigit(char C) { return C >= '0' && C <= '9'; }

			bool ReadNumber(Value& Out)
			{
				Out.Type = Kind::Number;
				const size_t Start = Pos;
				bool bNegative = false;
				if (Peek() == '-')
				{
					bNegative = true;
					++Pos;
				}
				if (!IsDigit(Peek())) return Fail("valeur attendue");
				if (Peek() == '0' && Pos + 1 < Text.size() && IsDigit(Text[Pos + 1])) return Fail("zéro en tête d'un nombre");

				// Partie entière, en entier exact tant qu'elle tient.
				bool bOverflow = false;
				uint64_t Magnitude = 0;
				double Approx = 0.0;
				while (IsDigit(Peek()))
				{
					const uint64_t Digit = static_cast<uint64_t>(Text[Pos] - '0');
					if (Magnitude > (UINT64_MAX - Digit) / 10u) bOverflow = true;
					else Magnitude = Magnitude * 10u + Digit;
					Approx = Approx * 10.0 + static_cast<double>(Digit);
					++Pos;
				}
				bool bFraction = false;
				if (Peek() == '.')
				{
					bFraction = true;
					++Pos;
					if (!IsDigit(Peek())) return Fail("chiffre attendu après la virgule");
					double Scale = 0.1;
					while (IsDigit(Peek()))
					{
						Approx += static_cast<double>(Text[Pos] - '0') * Scale;
						Scale *= 0.1;
						++Pos;
					}
				}
				if (Peek() == 'e' || Peek() == 'E')
				{
					bFraction = true;
					++Pos;
					bool bNegExp = false;
					if (Peek() == '+' || Peek() == '-')
					{
						bNegExp = Peek() == '-';
						++Pos;
					}
					if (!IsDigit(Peek())) return Fail("exposant invalide");
					int Exp = 0;
					while (IsDigit(Peek()))
					{
						if (Exp < 10000) Exp = Exp * 10 + (Text[Pos] - '0');
						++Pos;
					}
					for (int I = 0; I < Exp; ++I) Approx = bNegExp ? Approx / 10.0 : Approx * 10.0;
				}
				Out.Number = bNegative ? -Approx : Approx;
				const uint64_t Limit = bNegative ? (uint64_t(INT64_MAX) + 1u) : uint64_t(INT64_MAX);
				if (!bFraction && !bOverflow && Magnitude <= Limit)
				{
					Out.bIsInteger = true;
					Out.Integer = bNegative ? (Magnitude == uint64_t(INT64_MAX) + 1u ? INT64_MIN : -static_cast<int64_t>(Magnitude))
											: static_cast<int64_t>(Magnitude);
				}
				return Pos > Start;
			}
		};
	}

	bool Parse(const std::string& Text, Value& Out, std::string& OutError)
	{
		OutError.clear();
		JsonReader Reader(Text, OutError);
		return Reader.ReadDocument(Out);
	}
}
