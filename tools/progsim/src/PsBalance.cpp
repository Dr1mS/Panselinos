// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
#include "PsBalance.h"
#include "PsJson.h"

#include <map>

namespace Pan::ProgSim
{
	C::ToolId ToolFromKey(const std::string& Key)
	{
		for (C::ToolId T : C::kEra0Tools)
			if (Key == C::ToolKey(T))
				return T;
		return C::ToolId::None;
	}

	int Balance::FindNode(const std::string& Key) const
	{
		for (size_t I = 0; I < Matrix.size(); ++I)
			if (Matrix[I].Key == Key)
				return static_cast<int>(I);
		return -1;
	}

	int Balance::FinalNode() const
	{
		for (size_t I = 0; I < Matrix.size(); ++I)
			for (const C::MatrixEffect& E : Matrix[I].Effects)
				if (E.Kind == C::MatrixEffectKind::UnlockMachine && E.Machine == C::MachineId::RideOnScrubber)
					return static_cast<int>(I);
		return -1;
	}

	namespace
	{
		bool PositiveInt(const JsonValue& V, int64_t& Out, bool AllowZero = false)
		{
			if (V.Kind != JsonValue::Type::Int || V.Int < (AllowZero ? 0 : 1))
				return false;
			Out = V.Int;
			return true;
		}
	}

	bool LoadBalance(const std::string& Path, Balance& Out, std::string& Error)
	{
		std::string Text;
		if (!ReadTextFile(Path, Text))
		{
			Error = "impossible de lire " + Path;
			return false;
		}
		JsonValue Root;
		if (!ParseJson(Text, Root, Error))
		{
			Error = Path + " : " + Error;
			return false;
		}
		Out = Balance();
		Out.SourceText = Text;
		auto Bad = [&](const std::string& Msg) { Error = Path + " : " + Msg; return false; };

		if (Root["contracts_version"].Int != int64_t(C::kVersion))
			return Bad("contracts_version différente de la version des contrats");
		if (!PositiveInt(Root["dust"]["surface_density_g_per_m2"], Out.DustDensityGPerM2))
			return Bad("dust.surface_density_g_per_m2 manquant ou invalide");

		const JsonValue& Tools = Root["tools"];
		if (!Tools.IsArray() || Tools.Items.size() != size_t(C::kNumEra0Tools))
			return Bad("tools : 4 outils attendus");
		bool Seen[C::kNumEra0Tools] = {};
		for (const JsonValue& T : Tools.Items)
		{
			C::ToolId Id = ToolFromKey(T["key"].Str);
			if (Id == C::ToolId::None)
				return Bad("outil inconnu : " + T["key"].Str);
			int Index = static_cast<int>(Id) - 1;
			if (Seen[Index])
				return Bad("outil en double : " + T["key"].Str);
			Seen[Index] = true;
			ToolBalance& B = Out.Tools[Index];
			int64_t W = 0, V = 0, R = 0;
			if (!PositiveInt(T["width_mm"], W) || !PositiveInt(T["head_speed_mm_s"], V) || !PositiveInt(T["reserve_capacity_g"], R))
				return Bad("outil " + T["key"].Str + " : largeur, vitesse ou réserve invalide");
			B.Base.Tool = Id;
			B.Base.WidthMm = static_cast<C::LengthMm>(W);
			B.Base.HeadSpeedMmPerS = static_cast<C::SpeedMmPerS>(V);
			B.Base.ReserveCapacityG = R;
			B.bUnlockedAtStart = T["unlocked_at_start"].Kind == JsonValue::Type::Bool && T["unlocked_at_start"].Bool;
		}

		for (const JsonValue& P : Root["products"].Items)
			if (P["id"].Int == int64_t(C::ProductId::RawDust))
				Out.RawDustPriceCreditsPerKg = P["price_credits_per_kg"].Int;
		if (Out.RawDustPriceCreditsPerKg <= 0)
			return Bad("products : poussière brute (id 1) absente ou sans prix");
		if (Root.Has("certification"))
			PositiveInt(Root["certification"]["cm2_per_point"], Out.Cm2PerCertificationPoint);
		if (Root.Has("heritage"))
			PositiveInt(Root["heritage"]["dossiers_per_scan"], Out.DossiersPerScan, true);

		std::map<uint32_t, std::string> Ids;
		for (const JsonValue& N : Root["matrix"].Items)
		{
			MatrixNodeBalance Node;
			Node.Key = N["key"].Str;
			if (Node.Key.empty())
				return Bad("nœud de Matrice sans clé");
			Node.Id = C::KeyToId(Node.Key.c_str());
			if (Ids.count(Node.Id))
				return Bad("KeyToId : collision ou doublon entre " + Ids[Node.Id] + " et " + Node.Key);
			Ids[Node.Id] = Node.Key;
			Node.Cost[C::Currency::Credits] = N["cost"]["credits"].Int;
			Node.Cost[C::Currency::Certification] = N["cost"]["certification"].Int;
			Node.Cost[C::Currency::Heritage] = N["cost"]["heritage"].Int;
			for (const JsonValue& R : N["requires"].Items)
				Node.Requires.push_back(R.Str);
			for (const JsonValue& E : N["effects"].Items)
			{
				C::MatrixEffect Fx;
				const std::string& Kind = E["kind"].Str;
				if (Kind == "unlock_tool")
				{
					Fx.Kind = C::MatrixEffectKind::UnlockTool;
					Fx.Tool = ToolFromKey(E["tool"].Str);
				}
				else if (Kind == "tool_modifier")
				{
					Fx.Kind = C::MatrixEffectKind::ToolModifier;
					Fx.Tool = ToolFromKey(E["tool"].Str);
					const std::string& Stat = E["stat"].Str;
					if (Stat == "width") Fx.Stat = C::ToolStat::Width;
					else if (Stat == "head_speed") Fx.Stat = C::ToolStat::HeadSpeed;
					else if (Stat == "reserve_capacity") Fx.Stat = C::ToolStat::ReserveCapacity;
					else return Bad(Node.Key + " : caractéristique inconnue " + Stat);
					if (E["factor_permil"].Int <= C::kPermilOne)
						return Bad(Node.Key + " : factor_permil doit dépasser 1000");
					Fx.Factor = static_cast<C::Permil>(E["factor_permil"].Int);
				}
				else if (Kind == "unlock_machine")
				{
					Fx.Kind = C::MatrixEffectKind::UnlockMachine;
					Fx.Machine = C::MachineId::None;
					for (C::MachineId M : C::kAllMachines)
						if (E["machine"].Str == C::MachineKey(M))
							Fx.Machine = M;
					if (Fx.Machine == C::MachineId::None)
						return Bad(Node.Key + " : machine inconnue");
				}
				else if (Kind == "player_modifier")
				{
					// Améliorations du joueur (15 décembre 2026, Contracts/PanPlayer.h).
					Fx.Kind = C::MatrixEffectKind::PlayerModifier;
					const std::string& Stat = E["stat"].Str;
					bool bFound = false;
					for (C::PlayerStat P : { C::PlayerStat::MoveSpeed, C::PlayerStat::JumpHeight, C::PlayerStat::DepotReach })
						if (Stat == C::PlayerStatKey(P))
						{
							Fx.Player = P;
							bFound = true;
						}
					if (!bFound)
						return Bad(Node.Key + " : caractéristique du joueur inconnue " + Stat);
					if (E["factor_permil"].Int <= C::kPermilOne)
						return Bad(Node.Key + " : factor_permil doit dépasser 1000");
					Fx.Factor = static_cast<C::Permil>(E["factor_permil"].Int);
				}
				else if (Kind == "unlock_feature")
				{
					Fx.Kind = C::MatrixEffectKind::UnlockFeature;
					for (C::FeatureId F : C::kAllFeatures)
						if (E["feature"].Str == C::FeatureKey(F))
							Fx.Feature = F;
					if (Fx.Feature == C::FeatureId::None)
						return Bad(Node.Key + " : fonction inconnue " + E["feature"].Str);
				}
				else
					return Bad(Node.Key + " : effet inconnu " + Kind);
				if ((Fx.Kind == C::MatrixEffectKind::UnlockTool || Fx.Kind == C::MatrixEffectKind::ToolModifier) && Fx.Tool == C::ToolId::None)
					return Bad(Node.Key + " : outil inconnu");
				Node.Effects.push_back(Fx);
			}
			if (Node.Effects.empty())
				return Bad(Node.Key + " : aucun effet");
			Out.Matrix.push_back(Node);
		}
		for (const MatrixNodeBalance& N : Out.Matrix)
			for (const std::string& R : N.Requires)
				if (Out.FindNode(R) < 0)
					return Bad(N.Key + " requiert " + R + ", inconnu");
		if (Out.FinalNode() < 0)
			return Bad("aucun nœud ne débloque l'autolaveuse");
		return true;
	}
}
