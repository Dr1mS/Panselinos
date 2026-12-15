// Pansélinos - Art et son du hub (lot E0-21)
// Lecteur JSON minimal (voir PanHubArtJson.h), repris du lecteur du lot E0-3. Aucun flottant.
#include "PanHubArtJson.h"

#include <cstring>
#include <utility>

namespace Pan::HubArt::Json
{
	const Value* Value::Find(const char* Key) const
	{
		if (Kind != Type::Object) return nullptr;
		for (size_t I = 0; I < MemberKeys.size(); ++I)
		{
			if (MemberKeys[I] == Key) return &MemberValues[I];
		}
		return nullptr;
	}

	namespace
	{
		class Parser
		{
		public:
			explicit Parser(const std::string& InText) : Text(InText) {}

			bool Run(Value& Out, std::string& OutError)
			{
				SkipSpace();
				if (!ParseValue(Out, 0)) { OutError = Error; return false; }
				SkipSpace();
				if (Pos != Text.size()) { Fail("texte en trop après la valeur"); OutError = Error; return false; }
				return true;
			}

		private:
			const std::string& Text;
			size_t Pos = 0;
			std::string Error;

			bool Fail(const char* Why)
			{
				if (Error.empty())
				{
					size_t Line = 1;
					for (size_t I = 0; I < Pos && I < Text.size(); ++I) if (Text[I] == '\n') ++Line;
					Error = std::string("JSON invalide, ligne ") + std::to_string(Line) + " : " + Why;
				}
				return false;
			}

			char Peek() const { return Pos < Text.size() ? Text[Pos] : '\0'; }

			void SkipSpace()
			{
				while (Pos < Text.size())
				{
					const char C = Text[Pos];
					if (C == ' ' || C == '\t' || C == '\n' || C == '\r') ++Pos;
					else break;
				}
			}

			bool Expect(const char* Word)
			{
				const size_t N = std::strlen(Word);
				if (Text.compare(Pos, N, Word) != 0) return Fail("mot inconnu");
				Pos += N;
				return true;
			}

			bool ParseValue(Value& Out, int Depth)
			{
				if (Depth > 64) return Fail("imbrication trop profonde");
				const char C = Peek();
				if (C == '{') return ParseObject(Out, Depth);
				if (C == '[') return ParseArray(Out, Depth);
				if (C == '"') { Out.Kind = Type::String; return ParseString(Out.Text); }
				if (C == 't') { Out.Kind = Type::Bool; Out.Bool = true; return Expect("true"); }
				if (C == 'f') { Out.Kind = Type::Bool; Out.Bool = false; return Expect("false"); }
				if (C == 'n') { Out.Kind = Type::Null; return Expect("null"); }
				if (C == '-' || (C >= '0' && C <= '9')) return ParseNumber(Out);
				return Fail("valeur attendue");
			}

			bool ParseObject(Value& Out, int Depth)
			{
				Out.Kind = Type::Object;
				++Pos;  // {
				SkipSpace();
				if (Peek() == '}') { ++Pos; return true; }
				for (;;)
				{
					SkipSpace();
					if (Peek() != '"') return Fail("clé attendue");
					std::string Key;
					if (!ParseString(Key)) return false;
					SkipSpace();
					if (Peek() != ':') return Fail("« : » attendu");
					++Pos;
					SkipSpace();
					Value Member;
					if (!ParseValue(Member, Depth + 1)) return false;
					for (const std::string& Existing : Out.MemberKeys)
					{
						if (Existing == Key) return Fail("clé en double dans un objet");
					}
					Out.MemberKeys.push_back(std::move(Key));
					Out.MemberValues.push_back(std::move(Member));
					SkipSpace();
					if (Peek() == ',') { ++Pos; continue; }
					if (Peek() == '}') { ++Pos; return true; }
					return Fail("« , » ou « } » attendu");
				}
			}

			bool ParseArray(Value& Out, int Depth)
			{
				Out.Kind = Type::Array;
				++Pos;  // [
				SkipSpace();
				if (Peek() == ']') { ++Pos; return true; }
				for (;;)
				{
					SkipSpace();
					Value Item;
					if (!ParseValue(Item, Depth + 1)) return false;
					Out.Items.push_back(std::move(Item));
					SkipSpace();
					if (Peek() == ',') { ++Pos; continue; }
					if (Peek() == ']') { ++Pos; return true; }
					return Fail("« , » ou « ] » attendu");
				}
			}

			static void AppendUtf8(std::string& Out, uint32_t Code)
			{
				if (Code < 0x80) Out += static_cast<char>(Code);
				else if (Code < 0x800)
				{
					Out += static_cast<char>(0xC0 | (Code >> 6));
					Out += static_cast<char>(0x80 | (Code & 0x3F));
				}
				else if (Code < 0x10000)
				{
					Out += static_cast<char>(0xE0 | (Code >> 12));
					Out += static_cast<char>(0x80 | ((Code >> 6) & 0x3F));
					Out += static_cast<char>(0x80 | (Code & 0x3F));
				}
				else
				{
					Out += static_cast<char>(0xF0 | (Code >> 18));
					Out += static_cast<char>(0x80 | ((Code >> 12) & 0x3F));
					Out += static_cast<char>(0x80 | ((Code >> 6) & 0x3F));
					Out += static_cast<char>(0x80 | (Code & 0x3F));
				}
			}

			bool ParseHex4(uint32_t& Out)
			{
				Out = 0;
				for (int I = 0; I < 4; ++I)
				{
					const char C = Peek();
					uint32_t Digit = 0;
					if (C >= '0' && C <= '9') Digit = uint32_t(C - '0');
					else if (C >= 'a' && C <= 'f') Digit = uint32_t(C - 'a' + 10);
					else if (C >= 'A' && C <= 'F') Digit = uint32_t(C - 'A' + 10);
					else return Fail("échappement \\u invalide");
					Out = Out * 16u + Digit;
					++Pos;
				}
				return true;
			}

			bool ParseString(std::string& Out)
			{
				++Pos;  // "
				Out.clear();
				while (Pos < Text.size())
				{
					const char C = Text[Pos++];
					if (C == '"') return true;
					if (static_cast<unsigned char>(C) < 0x20) return Fail("caractère de contrôle dans une chaîne");
					if (C != '\\') { Out += C; continue; }
					const char E = Peek();
					++Pos;
					switch (E)
					{
					case '"': Out += '"'; break;
					case '\\': Out += '\\'; break;
					case '/': Out += '/'; break;
					case 'b': Out += '\b'; break;
					case 'f': Out += '\f'; break;
					case 'n': Out += '\n'; break;
					case 'r': Out += '\r'; break;
					case 't': Out += '\t'; break;
					case 'u':
					{
						uint32_t Code = 0;
						if (!ParseHex4(Code)) return false;
						if (Code >= 0xD800 && Code <= 0xDBFF)
						{
							uint32_t Low = 0;
							if (!Expect("\\u") || !ParseHex4(Low) || Low < 0xDC00 || Low > 0xDFFF) return Fail("paire de substitution invalide");
							Code = 0x10000 + ((Code - 0xD800) << 10) + (Low - 0xDC00);
						}
						AppendUtf8(Out, Code);
						break;
					}
					default: return Fail("échappement inconnu");
					}
				}
				return Fail("chaîne non terminée");
			}

			bool ParseNumber(Value& Out)
			{
				const size_t Start = Pos;
				bool bNegative = false;
				if (Peek() == '-') { bNegative = true; ++Pos; }
				if (!(Peek() >= '0' && Peek() <= '9')) return Fail("chiffre attendu");
				if (Peek() == '0' && Pos + 1 < Text.size() && Text[Pos + 1] >= '0' && Text[Pos + 1] <= '9') return Fail("zéro initial interdit");
				// Partie entière, accumulée en négatif pour couvrir INT64_MIN.
				int64_t Acc = 0;
				bool bOverflow = false;
				while (Peek() >= '0' && Peek() <= '9')
				{
					const int64_t Digit = Peek() - '0';
					if (Acc < (INT64_MIN + Digit) / 10) bOverflow = true;
					else Acc = Acc * 10 - Digit;
					++Pos;
				}
				bool bFraction = false;
				if (Peek() == '.')
				{
					bFraction = true;
					++Pos;
					if (!(Peek() >= '0' && Peek() <= '9')) return Fail("chiffre attendu après la virgule");
					while (Peek() >= '0' && Peek() <= '9') ++Pos;
				}
				if (Peek() == 'e' || Peek() == 'E')
				{
					bFraction = true;
					++Pos;
					if (Peek() == '+' || Peek() == '-') ++Pos;
					if (!(Peek() >= '0' && Peek() <= '9')) return Fail("exposant invalide");
					while (Peek() >= '0' && Peek() <= '9') ++Pos;
				}
				if (bFraction)
				{
					Out.Kind = Type::Fraction;
					Out.Text = Text.substr(Start, Pos - Start);
					return true;
				}
				if (bOverflow || (!bNegative && Acc == INT64_MIN)) return Fail("entier hors de l'intervalle 64 bits");
				Out.Kind = Type::Integer;
				Out.Integer = bNegative ? Acc : -Acc;
				return true;
			}
		};
	}

	bool Parse(const std::string& Text, Value& Out, std::string& OutError)
	{
		Out = Value{};
		Parser P(Text);
		return P.Run(Out, OutError);
	}
}
