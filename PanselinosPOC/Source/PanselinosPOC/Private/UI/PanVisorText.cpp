// Pansélinos - Visière (lot E0-7)
// Textes de la visière : table compilée, substitution, rendu des nombres.
#include "UI/PanVisorText.h"

#include <cstring>

#include "PanVisorTexts.inl"

namespace Pan::Visor
{
	bool VisorText::operator==(const VisorText& O) const
	{
		return Table == O.Table && Key == O.Key && Number == O.Number && Decimals == O.Decimals
			&& bTrimZeros == O.bTrimZeros && Args == O.Args;
	}

	VisorText Ui(const char* Key)
	{
		VisorText T;
		T.Table = TextTable::Ui;
		T.Key = Key ? Key : "";
		return T;
	}

	VisorText Ui(const char* Key, std::vector<VisorText> Args)
	{
		VisorText T = Ui(Key);
		T.Args = std::move(Args);
		return T;
	}

	VisorText FromTable(TextTable Table, std::string Key)
	{
		VisorText T;
		T.Table = Table;
		T.Key = std::move(Key);
		return T;
	}

	VisorText Literal(std::string Text)
	{
		return FromTable(TextTable::Literal, std::move(Text));
	}

	VisorText Num(int64_t Scaled, int Decimals)
	{
		VisorText T;
		T.Table = TextTable::Number;
		T.Number = Scaled;
		T.Decimals = static_cast<uint8_t>(Decimals < 0 ? 0 : (Decimals > 9 ? 9 : Decimals));
		return T;
	}

	VisorText NumTrim(int64_t Scaled, int Decimals)
	{
		VisorText T = Num(Scaled, Decimals);
		T.bTrimZeros = true;
		return T;
	}

	// ------------------------------------------------------------------------

	const UiStrings& UiStrings::French()
	{
		static const UiStrings Table(kVisorTextsFr, sizeof(kVisorTextsFr) / sizeof(kVisorTextsFr[0]));
		return Table;
	}

	UiStrings::UiStrings(const Detail::TextEntry* InEntries, size_t InCount)
		: Entries(InEntries), Count(InCount)
	{
		std::string S;
		if (Find("_decimal", S)) Decimal = S;
		if (Find("_milliers", S)) Thousands = S;
	}

	bool UiStrings::Find(const std::string& Key, std::string& Out) const
	{
		// ~100 entrées, lues 10 fois par seconde : une recherche linéaire suffit.
		for (size_t I = 0; I < Count; ++I)
		{
			if (Key == Entries[I].Key)
			{
				Out = Entries[I].Text;
				return true;
			}
		}
		return false;
	}

	bool UiStrings::Has(const std::string& Key) const
	{
		std::string Unused;
		return Find(Key, Unused);
	}

	// ------------------------------------------------------------------------

	std::string Substitute(const std::string& Pattern, const std::vector<std::string>& Args)
	{
		std::string Out;
		Out.reserve(Pattern.size() + 16);
		size_t I = 0;
		while (I < Pattern.size())
		{
			if (Pattern[I] == '{')
			{
				size_t J = I + 1;
				size_t Index = 0;
				bool bDigits = false;
				while (J < Pattern.size() && Pattern[J] >= '0' && Pattern[J] <= '9')
				{
					Index = Index * 10 + static_cast<size_t>(Pattern[J] - '0');
					bDigits = true;
					++J;
				}
				if (bDigits && J < Pattern.size() && Pattern[J] == '}' && Index < Args.size())
				{
					Out += Args[Index];
					I = J + 1;
					continue;
				}
			}
			Out += Pattern[I];
			++I;
		}
		return Out;
	}

	std::string FormatNumber(int64_t Scaled, int Decimals, bool bTrimZeros, const UiStrings& Strings)
	{
		const bool bNegative = Scaled < 0;
		// Valeur absolue sans débordement sur INT64_MIN.
		uint64_t Abs = bNegative ? (static_cast<uint64_t>(-(Scaled + 1)) + 1u) : static_cast<uint64_t>(Scaled);
		uint64_t Pow = 1;
		for (int I = 0; I < Decimals; ++I) Pow *= 10u;
		const uint64_t IntPart = Abs / Pow;
		uint64_t Frac = Abs % Pow;

		std::string Digits = std::to_string(IntPart);
		std::string Grouped;
		if (Digits.size() >= 4)
		{
			const size_t Lead = Digits.size() % 3;
			for (size_t I = 0; I < Digits.size(); ++I)
			{
				if (I != 0 && (I % 3) == Lead) Grouped += Strings.ThousandsSeparator();
				Grouped += Digits[I];
			}
		}
		else
		{
			Grouped = Digits;
		}

		std::string FracText;
		if (Decimals > 0)
		{
			FracText = std::to_string(Frac);
			while (static_cast<int>(FracText.size()) < Decimals) FracText.insert(FracText.begin(), '0');
			if (bTrimZeros)
			{
				while (!FracText.empty() && FracText.back() == '0') FracText.pop_back();
			}
		}

		std::string Out;
		if (bNegative && (IntPart != 0 || Frac != 0)) Out += '-';
		Out += Grouped;
		if (!FracText.empty())
		{
			Out += Strings.DecimalSeparator();
			Out += FracText;
		}
		return Out;
	}

	namespace
	{
		bool RenderInto(const VisorText& Text, const UiStrings& Strings, const ITextResolver* External, std::string& Out)
		{
			switch (Text.Table)
			{
			case TextTable::Literal:
				Out = Text.Key;
				return true;
			case TextTable::Number:
				Out = FormatNumber(Text.Number, Text.Decimals, Text.bTrimZeros, Strings);
				return true;
			default:
				break;
			}
			std::string Pattern;
			bool bFound = false;
			if (Text.Table == TextTable::Ui)
			{
				bFound = Strings.Find(Text.Key, Pattern);
			}
			else if (External)
			{
				bFound = External->Resolve(Text.Table, Text.Key, Pattern);
			}
			if (!bFound)
			{
				Out = "[" + Text.Key + "]";
				return false;
			}
			bool bAllFound = true;
			std::vector<std::string> Args;
			Args.reserve(Text.Args.size());
			for (const VisorText& A : Text.Args)
			{
				std::string S;
				bAllFound = RenderInto(A, Strings, External, S) && bAllFound;
				Args.push_back(std::move(S));
			}
			Out = Substitute(Pattern, Args);
			return bAllFound;
		}
	}

	std::string Render(const VisorText& Text, const UiStrings& Strings, const ITextResolver* External)
	{
		if (Text.IsEmpty()) return std::string();
		std::string Out;
		RenderInto(Text, Strings, External, Out);
		return Out;
	}

	bool HasMissingKey(const VisorText& Text, const UiStrings& Strings, const ITextResolver* External)
	{
		if (Text.IsEmpty()) return false;
		std::string Out;
		return !RenderInto(Text, Strings, External, Out);
	}
}
