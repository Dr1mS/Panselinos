// Pansélinos - Outils, réserve et dépôt (lot E0-3)
// Lecture de Data/Balance/ere0.json (voir PanToolBalance.h). Entiers seulement.
#include "CleaningTools/PanToolBalance.h"

#include "PanToolJson.h"

#include <cstring>

namespace Pan::CleaningTools
{
	ToolBalance FromGddReference()
	{
		// Réserves : celles de l'exemple factice des contrats
		// (docs/contrats/exemples/balance_ere0.exemple.json).
		static constexpr MassG kExampleReserveG[kNumEra0Tools] = { 500, 2000, 8000, 20000 };
		ToolBalance Out;
		for (int I = 0; I < kNumEra0Tools; ++I)
		{
			const GddToolReference& Ref = kGddEra0Tools[I];
			Out.BaseSpecs[I] = ToolSpec{ Ref.Tool, Ref.WidthMm, Ref.HeadSpeedMmPerS, kExampleReserveG[I] };
			Out.UnlockedAtStart[I] = (Ref.Tool == ToolId::Toothbrush);  // GDD §3.4.1 : brosse à dents fournie
		}
		Out.DustDensityGPerM2 = 50;
		Out.RawDustPricePerKg = 10;
		return Out;
	}

	namespace
	{
		bool ReadPositiveInt(const Json::Value& Obj, const char* Key, int64_t Max, int64_t& Out, std::string& Error, const std::string& Where)
		{
			const Json::Value* V = Obj.Find(Key);
			if (!V || !V->IsInteger())
			{
				Error = Where + " : « " + Key + " » manque ou n'est pas un entier";
				return false;
			}
			if (V->Integer < 1 || V->Integer > Max)
			{
				Error = Where + " : « " + Key + " » hors de [1, " + std::to_string(Max) + "]";
				return false;
			}
			Out = V->Integer;
			return true;
		}
	}

	bool LoadToolBalanceJson(const std::string& JsonText, ToolBalance& Out, std::string& OutError)
	{
		Json::Value Root;
		if (!Json::Parse(JsonText, Root, OutError)) return false;
		if (!Root.IsObject()) { OutError = "la racine n'est pas un objet"; return false; }

		const Json::Value* Version = Root.Find("contracts_version");
		if (!Version || !Version->IsInteger() || Version->Integer != int64_t(kVersion))
		{
			OutError = "contracts_version absent ou différent de " + std::to_string(kVersion);
			return false;
		}

		ToolBalance Result;

		const Json::Value* Dust = Root.Find("dust");
		if (!Dust || !Dust->IsObject()) { OutError = "« dust » manque"; return false; }
		if (!ReadPositiveInt(*Dust, "surface_density_g_per_m2", 1000000, Result.DustDensityGPerM2, OutError, "dust")) return false;

		const Json::Value* Tools = Root.Find("tools");
		if (!Tools || !Tools->IsArray() || Tools->Items.size() != size_t(kNumEra0Tools))
		{
			OutError = "« tools » doit contenir exactement 4 outils";
			return false;
		}
		bool Seen[kNumEra0Tools] = { false, false, false, false };
		for (const Json::Value& T : Tools->Items)
		{
			if (!T.IsObject()) { OutError = "un outil n'est pas un objet"; return false; }
			const Json::Value* Key = T.Find("key");
			if (!Key || !Key->IsString()) { OutError = "un outil n'a pas de « key »"; return false; }
			int Index = -1;
			for (int I = 0; I < kNumEra0Tools; ++I)
			{
				if (Key->Text == ToolKey(kEra0Tools[I])) Index = I;
			}
			if (Index < 0) { OutError = "outil inconnu : « " + Key->Text + " »"; return false; }
			if (Seen[Index]) { OutError = "outil en double : « " + Key->Text + " »"; return false; }
			Seen[Index] = true;

			int64_t Width = 0, Speed = 0, Reserve = 0;
			const std::string Where = "outil « " + Key->Text + " »";
			// Bornes : 100 m de large, 100 m/s, 1 000 t de réserve (garde-fous, pas des valeurs de jeu).
			if (!ReadPositiveInt(T, "width_mm", 100000, Width, OutError, Where)) return false;
			if (!ReadPositiveInt(T, "head_speed_mm_s", 100000, Speed, OutError, Where)) return false;
			if (!ReadPositiveInt(T, "reserve_capacity_g", 1000000000, Reserve, OutError, Where)) return false;
			const Json::Value* Unlocked = T.Find("unlocked_at_start");
			if (!Unlocked || !Unlocked->IsBool()) { OutError = Where + " : « unlocked_at_start » manque"; return false; }

			if (const Json::Value* Quarters = T.Find("layer_quarters_per_pass"))
			{
				if (!Quarters->IsInteger() || Quarters->Integer < 1 || Quarters->Integer > 4)
				{
					OutError = Where + " : « layer_quarters_per_pass » doit valoir 1, 2, 3 ou 4";
					return false;
				}
				Result.QuartersPerPass[Index] = static_cast<int>(Quarters->Integer);
			}

			Result.BaseSpecs[Index] = ToolSpec{ kEra0Tools[Index], static_cast<LengthMm>(Width), static_cast<SpeedMmPerS>(Speed), Reserve };
			Result.UnlockedAtStart[Index] = Unlocked->Bool;
		}

		const Json::Value* Products = Root.Find("products");
		if (!Products || !Products->IsArray()) { OutError = "« products » manque"; return false; }
		bool bFoundDust = false;
		for (const Json::Value& P : Products->Items)
		{
			const Json::Value* Id = P.Find("id");
			if (!Id || !Id->IsInteger() || Id->Integer != int64_t(ProductId::RawDust)) continue;
			const Json::Value* Price = P.Find("price_credits_per_kg");
			if (!Price || !Price->IsInteger() || Price->Integer < 0 || Price->Integer > 1000000000)
			{
				OutError = "poussière brute : « price_credits_per_kg » invalide";
				return false;
			}
			Result.RawDustPricePerKg = Price->Integer;
			bFoundDust = true;
		}
		if (!bFoundDust) { OutError = "aucun produit d'id 1 (poussière brute)"; return false; }

		Out = Result;
		return true;
	}
}
