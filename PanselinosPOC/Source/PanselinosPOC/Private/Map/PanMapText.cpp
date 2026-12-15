// Pansélinos - Carte et globe (lot E0-19) : chiffres de la carte, en entiers exacts.
#include "Map/PanMapText.h"

#include <cmath>

namespace Pan::Map
{
	void MoonPercentDigits(AreaCm2 Area, int Decimals, char* Out)
	{
		if (Area < 0) Area = 0;
		if (Area > kMoonAreaCm2) Area = kMoonAreaCm2;
		if (Decimals < 0) Decimals = 0;
		if (Decimals > 18) Decimals = 18;
		// Division longue de Area × 10^(2 + Decimals) par la surface de la Lune,
		// chiffre par chiffre : le reste reste < kMoonAreaCm2 (3,8e17), donc
		// reste × 10 < 3,8e18 tient dans un int64.
		int64_t Rest = Area;
		const int64_t IntPart = Area == kMoonAreaCm2 ? 100 : 0;
		if (IntPart == 100) Rest = 0;
		// Partie entière (0 à 99) : deux chiffres, puis les décimales.
		int Digits[3 + 18] = {};
		Digits[0] = IntPart == 100 ? 1 : 0;
		for (int K = 1; K < 3 + Decimals; ++K)
		{
			Rest *= 10;
			Digits[K] = int(Rest / kMoonAreaCm2);
			Rest %= kMoonAreaCm2;
		}
		for (int K = 0; K < 3 + Decimals; ++K) Out[K] = char('0' + Digits[K]);
	}

	std::string FormatMoonPercent(AreaCm2 Area, int Decimals)
	{
		if (Decimals < 0) Decimals = 0;
		if (Decimals > 18) Decimals = 18;
		char D[3 + 18];
		MoonPercentDigits(Area, Decimals, D);
		std::string S;
		// Partie entière sans zéros de tête (« 0 », « 26 », « 100 »).
		int First = 0;
		while (First < 2 && D[First] == '0') ++First;
		for (int K = First; K < 3; ++K) S += D[K];
		if (Decimals > 0)
		{
			S += ',';
			for (int K = 0; K < Decimals; ++K)
			{
				if (K > 0 && K % 3 == 0) S += kNbsp;
				S += D[3 + K];
			}
		}
		S += kNbsp;
		S += '%';
		return S;
	}

	std::string GroupThousands(int64_t Value)
	{
		const bool bNeg = Value < 0;
		uint64_t U = bNeg ? uint64_t(0) - uint64_t(Value) : uint64_t(Value);
		std::string Digits;
		do
		{
			Digits.insert(Digits.begin(), char('0' + int(U % 10)));
			U /= 10;
		} while (U != 0);
		std::string S = bNeg ? "-" : "";
		const size_t N = Digits.size();
		for (size_t I = 0; I < N; ++I)
		{
			if (I != 0 && (N - I) % 3 == 0) S += kNbsp;
			S += Digits[I];
		}
		return S;
	}

	std::string FormatArea(AreaCm2 Area)
	{
		if (Area < 0) Area = 0;
		std::string S;
		if (Area < 10 * Pan::Contracts::kCm2PerM2)
		{
			const int64_t Tenths = Area / 1000;  // dixièmes de m²
			S = GroupThousands(Tenths / 10) + "," + char('0' + int(Tenths % 10)) + kNbsp + "m\xC2\xB2";
		}
		else if (Area < AreaCm2(10) * 1000000 * Pan::Contracts::kCm2PerM2)
		{
			S = GroupThousands(Area / Pan::Contracts::kCm2PerM2) + kNbsp + "m\xC2\xB2";
		}
		else
		{
			S = GroupThousands(Area / (AreaCm2(1000000) * Pan::Contracts::kCm2PerM2)) + kNbsp + "km\xC2\xB2";
		}
		return S;
	}

	std::string FormatDistance(double Meters)
	{
		if (!(Meters >= 0.0)) Meters = 0.0;
		if (Meters < 1000.0)
		{
			return GroupThousands(int64_t(std::floor(Meters + 0.5))) + kNbsp + "m";
		}
		if (Meters < 10000.0)
		{
			const int64_t Hm = int64_t(std::floor(Meters / 100.0 + 0.5));  // centaines de mètres
			return GroupThousands(Hm / 10) + "," + char('0' + int(Hm % 10)) + kNbsp + "km";
		}
		return GroupThousands(int64_t(std::floor(Meters / 1000.0 + 0.5))) + kNbsp + "km";
	}
}
