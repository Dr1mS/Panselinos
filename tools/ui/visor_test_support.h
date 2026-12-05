// Pansélinos - Visière (lot E0-7) : outils communs aux tests hors moteur.
// Lecture des tables des autres lots (E0-6 : CSV, E0-8 : JSON) pour rendre les
// textes comme en jeu, et branchement du cœur de l'économie (E0-4) sur
// Data/Balance/ere0.json (E0-5).
#pragma once

#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanEconomyCatalog.h"
#include "PanJsonLite.h"
#include "UI/PanVisorModel.h"

#include <cstdio>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

namespace VisorTest
{
	namespace Ct = Pan::Contracts;
	namespace Vz = Pan::Visor;

	inline bool ReadFile(const std::string& Path, std::string& Out)
	{
		std::ifstream F(Path, std::ios::binary);
		if (!F) return false;
		std::ostringstream S;
		S << F.rdbuf();
		Out = S.str();
		if (Out.size() >= 3 && static_cast<unsigned char>(Out[0]) == 0xEF && static_cast<unsigned char>(Out[1]) == 0xBB
			&& static_cast<unsigned char>(Out[2]) == 0xBF)
		{
			Out.erase(0, 3);
		}
		return true;
	}

	/** Table « Key,SourceString » au format Unreal (champs entre guillemets, "" pour un guillemet). */
	inline bool ParseStringTableCsv(const std::string& Text, std::map<std::string, std::string>& Out)
	{
		std::vector<std::string> Fields;
		std::string Field;
		bool bQuoted = false;
		bool bHeader = true;
		auto EndRow = [&]()
		{
			Fields.push_back(Field);
			Field.clear();
			if (bHeader)
			{
				bHeader = false;
			}
			else if (Fields.size() >= 2 && !Fields[0].empty())
			{
				Out[Fields[0]] = Fields[1];
			}
			Fields.clear();
		};
		for (size_t I = 0; I < Text.size(); ++I)
		{
			const char C = Text[I];
			if (bQuoted)
			{
				if (C == '"')
				{
					if (I + 1 < Text.size() && Text[I + 1] == '"')
					{
						Field += '"';
						++I;
					}
					else
					{
						bQuoted = false;
					}
				}
				else
				{
					Field += C;
				}
			}
			else if (C == '"')
			{
				bQuoted = true;
			}
			else if (C == ',')
			{
				Fields.push_back(Field);
				Field.clear();
			}
			else if (C == '\n')
			{
				EndRow();
			}
			else if (C != '\r')
			{
				Field += C;
			}
		}
		if (!Field.empty() || !Fields.empty()) EndRow();
		return !Out.empty();
	}

	/** Textes du patrimoine : objet « textes » de Data/Heritage/textes_fr.json. */
	inline bool ParseHeritageTexts(const std::string& Text, std::map<std::string, std::string>& Out)
	{
		Pan::Economy::Json::Value Root;
		std::string Error;
		if (!Pan::Economy::Json::Parse(Text, Root, Error)) return false;
		const Pan::Economy::Json::Value* Texts = Root.Find("textes");
		if (!Texts || !Texts->IsObject()) return false;
		for (size_t I = 0; I < Texts->Keys.size(); ++I)
		{
			if (Texts->Items[I].IsString()) Out[Texts->Keys[I]] = Texts->Items[I].Text;
		}
		return !Out.empty();
	}

	/** Résolveur des tables tenues par E0-6 et E0-8, comme la colle le fait en jeu. */
	class TableResolver final : public Vz::ITextResolver
	{
	public:
		std::map<std::string, std::string> Narrative;
		std::map<std::string, std::string> Heritage;
		/** Vrai : toute clé est acceptée (renvoie la clé), pour les tests sans fichier. */
		bool bAcceptAll = false;

		bool Resolve(Vz::TextTable Table, const std::string& Key, std::string& Out) const override
		{
			const std::map<std::string, std::string>& M = Table == Vz::TextTable::Narrative ? Narrative : Heritage;
			const auto It = M.find(Key);
			if (It != M.end())
			{
				Out = It->second;
				return true;
			}
			if (bAcceptAll)
			{
				Out = "<" + Key + ">";
				return true;
			}
			return false;
		}
	};

	inline bool LoadEconomy(const std::string& BalancePath, Pan::Economy::EconomyCatalog& OutCatalog, std::string& OutError)
	{
		std::string Text;
		if (!ReadFile(BalancePath, Text))
		{
			OutError = "lecture impossible : " + BalancePath;
			return false;
		}
		std::vector<std::string> Errors;
		if (!Pan::Economy::LoadCatalogFromJson(Text, OutCatalog, Errors))
		{
			OutError = Errors.empty() ? std::string("catalogue invalide") : Errors[0];
			return false;
		}
		return true;
	}

	/** Remplit la partie économie et outils des entrées depuis la Vérité (E0-4). */
	inline void FillFromEconomy(const Pan::Economy::EconomyAuthority& E, Vz::VisorInputs& In)
	{
		In.bHasEconomy = true;
		In.Wallet = E.GetWallet();
		In.Matrix.clear();
		E.GetMatrix(In.Matrix);
		In.NumTools = Ct::kNumEra0Tools;
		for (int I = 0; I < Ct::kNumEra0Tools; ++I)
		{
			In.Tools[I].Tool = Ct::kEra0Tools[I];
			In.Tools[I].bUnlocked = E.IsToolUnlocked(Ct::kEra0Tools[I]);
			In.Tools[I].Effective = E.GetEffectiveToolSpec(Ct::kEra0Tools[I]);
		}
	}

	/** Tous les textes d'une trame (pour vérifier qu'aucune clé ne manque). */
	inline void CollectTexts(const Vz::VisorFrame& F, std::vector<const Vz::VisorText*>& Out)
	{
		auto Add = [&Out](const Vz::VisorText& T) { if (!T.IsEmpty()) Out.push_back(&T); };
		Add(F.Objective.Label); Add(F.Objective.Title); Add(F.Objective.Progress); Add(F.Objective.Marker); Add(F.Objective.MarkerDistance);
		Add(F.Team.Label); Add(F.Team.TeamRate); Add(F.Team.OwnRate); Add(F.Team.TeamTotal); Add(F.Team.Cell); Add(F.Team.Neighbor);
		Add(F.ToolPanel.ToolName); Add(F.ToolPanel.Label); Add(F.ToolPanel.Reserve); Add(F.ToolPanel.Hint);
		Add(F.Wallet.Credits); Add(F.Wallet.Others); Add(F.Wallet.NextPurchase);
		Add(F.HeritageBanner.Text); Add(F.EndBanner.Text);
		Add(F.Line.Speaker); Add(F.Line.Text);
		for (const Vz::Toast& T : F.Toasts) Add(T.Text);
		Add(F.Codex.Label); Add(F.Codex.Title); Add(F.Codex.Body);
		Add(F.KeyHint);
		const Vz::MatrixScreen& M = F.Matrix;
		Add(M.Title); Add(M.Balance); Add(M.Legend); Add(M.ToolsLabel); Add(M.BuyLabel); Add(M.SelectedStatus); Add(M.CloseHint);
		for (const Vz::ToolRow& R : M.Tools) { Add(R.Name); Add(R.Rate); Add(R.Action); }
		for (const Vz::MatrixRow& R : M.Rows) { Add(R.Name); Add(R.Effect); Add(R.Cost); Add(R.Status); }
	}
}
