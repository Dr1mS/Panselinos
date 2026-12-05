// Pansélinos - Économie de l'ère 0 (lot E0-4)
// Lecteur JSON minimal (voir PanJsonLite.h). Entiers et texte seulement : aucun
// flottant, donc aucun piège de mode flottant sous Unreal.
#include "PanJsonLite.h"

#include <cstring>
#include <limits>
#include <utility>

namespace Pan::Economy::Json
{
	namespace
	{
		constexpr int kMaxDepth = 64;

		class Parser
		{
		public:
			explicit Parser(const std::string& InText) : Text(InText) {}

			bool Run(Value& Out, std::string& OutError)
			{
				// BOM UTF-8 éventuel (fichiers enregistrés sous Windows).
				if (Text.size() >= 3 && static_cast<unsigned char>(Text[0]) == 0xEF
					&& static_cast<unsigned char>(Text[1]) == 0xBB && static_cast<unsigned char>(Text[2]) == 0xBF)
				{
					Pos = 3;
				}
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

			bool Fail(const char* What)
			{
				if (!Error.empty()) return false;
				size_t Line = 1, Col = 1;
				for (size_t I = 0; I < Pos && I < Text.size(); ++I)
				{
					if (Text[I] == '\n') { ++Line; Col = 1; }
					else { ++Col; }
				}
				Error = "JSON ligne " + std::to_string(Line) + ", colonne " + std::to_string(Col) + " : " + What;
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

			bool Literal(const char* Word)
			{
				const size_t N = std::strlen(Word);
				if (Text.compare(Pos, N, Word) != 0) return Fail("littéral inconnu");
				Pos += N;
				return true;
			}

			bool ParseValue(Value& Out, int Depth)
			{
				if (Depth > kMaxDepth) return Fail("imbrication trop profonde");
				switch (Peek())
				{
				case '{': return ParseObject(Out, Depth);
				case '[': return ParseArray(Out, Depth);
				case '"': Out.Type = Kind::String; return ParseString(Out.Text);
				case 't': Out.Type = Kind::Bool; Out.Bool = true; return Literal("true");
				case 'f': Out.Type = Kind::Bool; Out.Bool = false; return Literal("false");
				case 'n': Out.Type = Kind::Null; return Literal("null");
				default: return ParseNumber(Out);
				}
			}

			bool ParseObject(Value& Out, int Depth)
			{
				Out.Type = Kind::Object;
				++Pos; // '{'
				SkipSpace();
				if (Peek() == '}') { ++Pos; return true; }
				for (;;)
				{
					SkipSpace();
					if (Peek() != '"') return Fail("clé attendue");
					std::string Key;
					if (!ParseString(Key)) return false;
					for (const std::string& Existing : Out.Keys)
					{
						if (Existing == Key) return Fail("clé en double dans un objet");
					}
					SkipSpace();
					if (Peek() != ':') return Fail("« : » attendu");
					++Pos;
					SkipSpace();
					Out.Keys.push_back(std::move(Key));
					Out.Items.emplace_back();
					if (!ParseValue(Out.Items.back(), Depth + 1)) return false;
					SkipSpace();
					if (Peek() == ',') { ++Pos; continue; }
					if (Peek() == '}') { ++Pos; return true; }
					return Fail("« , » ou « } » attendu");
				}
			}

			bool ParseArray(Value& Out, int Depth)
			{
				Out.Type = Kind::Array;
				++Pos; // '['
				SkipSpace();
				if (Peek() == ']') { ++Pos; return true; }
				for (;;)
				{
					SkipSpace();
					Out.Items.emplace_back();
					if (!ParseValue(Out.Items.back(), Depth + 1)) return false;
					SkipSpace();
					if (Peek() == ',') { ++Pos; continue; }
					if (Peek() == ']') { ++Pos; return true; }
					return Fail("« , » ou « ] » attendu");
				}
			}

			static bool IsDigit(char C) { return C >= '0' && C <= '9'; }

			bool ParseNumber(Value& Out)
			{
				const size_t Start = Pos;
				if (Peek() == '-') ++Pos;
				if (Peek() == '0') { ++Pos; }
				else if (IsDigit(Peek())) { while (IsDigit(Peek())) ++Pos; }
				else return Fail("valeur attendue");
				if (Peek() == '.')
				{
					++Pos;
					if (!IsDigit(Peek())) return Fail("chiffre attendu après « . »");
					while (IsDigit(Peek())) ++Pos;
				}
				if (Peek() == 'e' || Peek() == 'E')
				{
					++Pos;
					if (Peek() == '+' || Peek() == '-') ++Pos;
					if (!IsDigit(Peek())) return Fail("exposant invalide");
					while (IsDigit(Peek())) ++Pos;
				}
				Out.Type = Kind::Number;
				Out.Text = Text.substr(Start, Pos - Start);
				return true;
			}

			static int HexDigit(char C)
			{
				if (C >= '0' && C <= '9') return C - '0';
				if (C >= 'a' && C <= 'f') return C - 'a' + 10;
				if (C >= 'A' && C <= 'F') return C - 'A' + 10;
				return -1;
			}

			bool ReadHex4(uint32_t& Out)
			{
				if (Pos + 4 > Text.size()) return Fail("échappement \\u incomplet");
				Out = 0;
				for (int I = 0; I < 4; ++I)
				{
					const int D = HexDigit(Text[Pos++]);
					if (D < 0) return Fail("échappement \\u invalide");
					Out = (Out << 4) | static_cast<uint32_t>(D);
				}
				return true;
			}

			static void AppendUtf8(std::string& S, uint32_t Cp)
			{
				if (Cp < 0x80) { S += static_cast<char>(Cp); }
				else if (Cp < 0x800)
				{
					S += static_cast<char>(0xC0 | (Cp >> 6));
					S += static_cast<char>(0x80 | (Cp & 0x3F));
				}
				else if (Cp < 0x10000)
				{
					S += static_cast<char>(0xE0 | (Cp >> 12));
					S += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F));
					S += static_cast<char>(0x80 | (Cp & 0x3F));
				}
				else
				{
					S += static_cast<char>(0xF0 | (Cp >> 18));
					S += static_cast<char>(0x80 | ((Cp >> 12) & 0x3F));
					S += static_cast<char>(0x80 | ((Cp >> 6) & 0x3F));
					S += static_cast<char>(0x80 | (Cp & 0x3F));
				}
			}

			bool ParseString(std::string& Out)
			{
				++Pos; // '"'
				Out.clear();
				for (;;)
				{
					if (AtEnd()) return Fail("chaîne non terminée");
					const char C = Text[Pos++];
					if (C == '"') return true;
					if (static_cast<unsigned char>(C) < 0x20) return Fail("caractère de contrôle dans une chaîne");
					if (C != '\\') { Out += C; continue; }
					if (AtEnd()) return Fail("échappement incomplet");
					const char E = Text[Pos++];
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
						uint32_t Cp = 0;
						if (!ReadHex4(Cp)) return false;
						if (Cp >= 0xD800 && Cp <= 0xDBFF)
						{
							uint32_t Low = 0;
							if (Text.compare(Pos, 2, "\\u") != 0) return Fail("demi-caractère UTF-16 isolé");
							Pos += 2;
							if (!ReadHex4(Low)) return false;
							if (Low < 0xDC00 || Low > 0xDFFF) return Fail("demi-caractère UTF-16 isolé");
							Cp = 0x10000 + ((Cp - 0xD800) << 10) + (Low - 0xDC00);
						}
						else if (Cp >= 0xDC00 && Cp <= 0xDFFF)
						{
							return Fail("demi-caractère UTF-16 isolé");
						}
						AppendUtf8(Out, Cp);
						break;
					}
					default: return Fail("échappement inconnu");
					}
				}
			}
		};
	}

	const Value* Value::Find(const char* Name) const
	{
		if (Type != Kind::Object) return nullptr;
		for (size_t I = 0; I < Keys.size() && I < Items.size(); ++I)
		{
			if (Keys[I] == Name) return &Items[I];
		}
		return nullptr;
	}

	bool Value::AsInt64(int64_t& Out) const
	{
		if (Type != Kind::Number || Text.empty()) return false;
		size_t I = 0;
		const bool bNegative = Text[0] == '-';
		if (bNegative) I = 1;
		if (I >= Text.size()) return false;
		// Accumule en négatif pour accepter INT64_MIN.
		int64_t Acc = 0;
		constexpr int64_t kMin = std::numeric_limits<int64_t>::min();
		for (; I < Text.size(); ++I)
		{
			const char C = Text[I];
			if (C < '0' || C > '9') return false; // « . » ou « e » : pas un entier
			const int64_t D = C - '0';
			if (Acc < (kMin + D) / 10) return false;
			Acc = Acc * 10 - D;
		}
		if (!bNegative)
		{
			if (Acc == kMin) return false;
			Acc = -Acc;
		}
		Out = Acc;
		return true;
	}

	bool Parse(const std::string& Text, Value& Out, std::string& OutError)
	{
		Out = Value();
		OutError.clear();
		Parser P(Text);
		return P.Run(Out, OutError);
	}
}
