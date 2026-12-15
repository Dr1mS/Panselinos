// Pansélinos - QG évolutif (lot E0-18)
// Lecture et vérification de Data/Hq/qg_ere0.json.
#include "Hq/PanHqData.h"

#include "PanHqJson.h"

#include <utility>

namespace Pan::Hq
{
	const char* StageKey(HqStage Stage)
	{
		switch (Stage)
		{
		case HqStage::Landing: return "atterrissage";
		case HqStage::Prefab: return "prefabrique";
		case HqStage::Base: return "base";
		case HqStage::Headquarters: return "qg";
		default: return nullptr;
		}
	}

	const char* BuildKindKey(BuildKind Kind)
	{
		switch (Kind)
		{
		case BuildKind::ForwardDepot: return "depot_avance";
		case BuildKind::Changing: return "vestiaire";
		default: return nullptr;
		}
	}

	const ModuleDef* HqData::FindModule(HqKey Id) const
	{
		for (const ModuleDef& M : Modules) if (M.Id == Id) return &M;
		return nullptr;
	}

	const SlotDef* HqData::FindSlot(HqKey Id) const
	{
		for (const SlotDef& S : Slots) if (S.Id == Id) return &S;
		return nullptr;
	}

	const CapsuleDef* HqData::FindCapsule(MatrixNodeId Node) const
	{
		for (const CapsuleDef& C : Capsules) if (C.Node == Node) return &C;
		return nullptr;
	}

	int HqData::SlotIndexOf(HqKey Id) const
	{
		for (size_t I = 0; I < Slots.size(); ++I) if (Slots[I].Id == Id) return static_cast<int>(I);
		return -1;
	}

	namespace
	{
		using Json::Value;

		struct Reader
		{
			std::string Error;

			bool Fail(const std::string& Why)
			{
				if (Error.empty()) Error = Why;
				return false;
			}

			bool Wrap(const std::string& Prefix)
			{
				Error = Prefix + Error;
				return false;
			}

			bool Int(const Value& Obj, const char* Key, int64_t Min, int64_t Max, int64_t& Out, bool bRequired = true)
			{
				const Value* V = Obj.Find(Key);
				if (!V) return bRequired ? Fail(std::string("champ manquant : ") + Key) : true;
				if (!V->IsInteger()) return Fail(std::string("« ") + Key + " » doit être un entier");
				if (V->Integer < Min || V->Integer > Max)
				{
					return Fail(std::string("« ") + Key + " » hors de [" + std::to_string(Min) + ", " + std::to_string(Max) + "]");
				}
				Out = V->Integer;
				return true;
			}

			bool Int32(const Value& Obj, const char* Key, int64_t Min, int64_t Max, int32_t& Out, bool bRequired = true)
			{
				int64_t V = Out;
				if (!Int(Obj, Key, Min, Max, V, bRequired)) return false;
				Out = static_cast<int32_t>(V);
				return true;
			}

			bool Str(const Value& Obj, const char* Key, std::string& Out)
			{
				const Value* V = Obj.Find(Key);
				if (!V || !V->IsString() || V->Text.empty()) return Fail(std::string("chaîne manquante : ") + Key);
				Out = V->Text;
				return true;
			}

			bool Bool(const Value& Obj, const char* Key, bool& Out)
			{
				const Value* V = Obj.Find(Key);
				if (!V) return true;
				if (!V->IsBool()) return Fail(std::string("« ") + Key + " » doit être vrai ou faux");
				Out = V->Bool;
				return true;
			}

			bool Stage(const Value& Obj, const char* Key, HqStage& Out)
			{
				int64_t V = static_cast<int64_t>(Out);
				if (!Int(Obj, Key, 1, kNumStages, V)) return false;
				Out = static_cast<HqStage>(V);
				return true;
			}

			bool Cost(const Value& Obj, const char* Key, CurrencyAmounts& Out)
			{
				const Value* V = Obj.Find(Key);
				if (!V || !V->IsObject()) return Fail(std::string("coût manquant : ") + Key);
				static const char* const kNames[kNumCurrencies] = { "credits", "certification", "heritage" };
				for (size_t I = 0; I < V->MemberKeys.size(); ++I)
				{
					bool bKnown = false;
					for (const char* Name : kNames) bKnown = bKnown || V->MemberKeys[I] == Name;
					if (!bKnown) return Fail("monnaie inconnue dans « " + std::string(Key) + " » : " + V->MemberKeys[I]);
				}
				for (int C = 0; C < kNumCurrencies; ++C)
				{
					int64_t Amount = 0;
					if (!Int(*V, kNames[C], 0, int64_t(1) << 50, Amount, false)) return false;
					Out.Values[C] = Amount;
				}
				return true;
			}
		};

		bool CirclesOverlap(int32_t E1, int32_t N1, int32_t R1, int32_t E2, int32_t N2, int32_t R2)
		{
			const int64_t DE = int64_t(E1) - E2;
			const int64_t DN = int64_t(N1) - N2;
			const int64_t R = int64_t(R1) + R2;
			return DE * DE + DN * DN < R * R;
		}

		bool Within(int32_t E, int32_t N, int32_t R, int32_t Max)
		{
			const int64_t Reach = int64_t(Max) - R;
			return Reach >= 0 && int64_t(E) * E + int64_t(N) * N <= Reach * Reach;
		}
	}

	bool LoadHqData(const std::string& JsonText, HqData& Out, std::string& OutError)
	{
		Out = HqData{};
		Value Root;
		if (!Json::Parse(JsonText, Root, OutError)) return false;
		Reader R;
		auto Done = [&](bool bOk) {
			if (!bOk) OutError = R.Error.empty() ? std::string("données du QG invalides") : R.Error;
			return bOk;
		};
		if (!Root.IsObject()) return Done(R.Fail("la racine doit être un objet"));

		int64_t Version = 0;
		if (!R.Int(Root, "contracts_version", 1, 1000, Version)) return Done(false);
		if (Version != int64_t(kVersion)) return Done(R.Fail("contracts_version ne correspond pas aux contrats compilés"));
		if (!R.Str(Root, "qg", Out.HqKeyText)) return Done(false);

		// Modules.
		const Value* Modules = Root.Find("modules");
		if (!Modules || !Modules->IsObject() || Modules->MemberKeys.empty()) return Done(R.Fail("« modules » doit être un objet non vide"));
		for (size_t I = 0; I < Modules->MemberKeys.size(); ++I)
		{
			const Value& M = Modules->MemberValues[I];
			if (!M.IsObject()) return Done(R.Fail("module invalide : " + Modules->MemberKeys[I]));
			ModuleDef Def;
			Def.Key = Modules->MemberKeys[I];
			Def.Id = KeyToId(Def.Key.c_str());
			int64_t Lockers = 0;
			if (!R.Stage(M, "etape", Def.Stage) || !R.Int(M, "casiers", 0, 1024, Lockers, false)) return Done(false);
			Def.Lockers = static_cast<uint32_t>(Lockers);
			for (const ModuleDef& Other : Out.Modules)
			{
				if (Other.Id == Def.Id) return Done(R.Fail("deux modules ont le même identifiant : " + Def.Key));
			}
			Out.Modules.push_back(std::move(Def));
		}

		// Emplacements.
		const Value* Slots = Root.Find("emplacements");
		if (!Slots || !Slots->IsArray() || Slots->Items.empty()) return Done(R.Fail("« emplacements » doit être une liste non vide"));
		for (const Value& S : Slots->Items)
		{
			if (!S.IsObject()) return Done(R.Fail("emplacement invalide"));
			SlotDef Def;
			std::string ModuleKey;
			if (!R.Str(S, "cle", Def.Key) || !R.Str(S, "module", ModuleKey)) return Done(false);
			if (!R.Int32(S, "est_cm", -kMaxHqRadiusCm, kMaxHqRadiusCm, Def.EastCm)
				|| !R.Int32(S, "nord_cm", -kMaxHqRadiusCm, kMaxHqRadiusCm, Def.NorthCm)
				|| !R.Int32(S, "cap_deg", 0, 359, Def.HeadingDeg)
				|| !R.Int32(S, "rayon_cm", 50, kMaxHqRadiusCm, Def.RadiusCm)
				|| !R.Bool(S, "initial", Def.bInitial))
			{
				return Done(R.Wrap("emplacement « " + Def.Key + " » : "));
			}
			Def.Id = KeyToId(Def.Key.c_str());
			Def.Module = KeyToId(ModuleKey.c_str());
			if (!Out.FindModule(Def.Module)) return Done(R.Fail("emplacement « " + Def.Key + " » : module inconnu « " + ModuleKey + " »"));
			if (!Within(Def.EastCm, Def.NorthCm, Def.RadiusCm, kMaxHqRadiusCm)) return Done(R.Fail("emplacement « " + Def.Key + " » hors du rayon du QG (40 m)"));
			for (const SlotDef& Other : Out.Slots)
			{
				if (Other.Id == Def.Id) return Done(R.Fail("emplacement en double : " + Def.Key));
				if (CirclesOverlap(Def.EastCm, Def.NorthCm, Def.RadiusCm, Other.EastCm, Other.NorthCm, Other.RadiusCm))
				{
					return Done(R.Fail("les emplacements « " + Def.Key + " » et « " + Other.Key + " » se chevauchent"));
				}
			}
			Out.Slots.push_back(std::move(Def));
		}

		// Aires de capsules.
		const Value* Pads = Root.Find("aires");
		if (!Pads || !Pads->IsArray() || Pads->Items.empty()) return Done(R.Fail("« aires » doit être une liste non vide"));
		if (!R.Int32(Root, "rayon_aire_cm", 50, 2000, Out.PadRadiusCm)) return Done(false);
		const int32_t PadRadiusCm = Out.PadRadiusCm;
		bool bLandingPad = false;
		for (const Value& P : Pads->Items)
		{
			if (!P.IsObject()) return Done(R.Fail("aire invalide"));
			PadDef Def;
			if (!R.Str(P, "cle", Def.Key)
				|| !R.Int32(P, "est_cm", -kMaxHqRadiusCm, kMaxHqRadiusCm, Def.EastCm)
				|| !R.Int32(P, "nord_cm", -kMaxHqRadiusCm, kMaxHqRadiusCm, Def.NorthCm)
				|| !R.Stage(P, "etape_min", Def.MinStage))
			{
				return Done(R.Wrap("aire « " + Def.Key + " » : "));
			}
			Def.Id = KeyToId(Def.Key.c_str());
			if (!Within(Def.EastCm, Def.NorthCm, PadRadiusCm, kMaxHqRadiusCm)) return Done(R.Fail("aire « " + Def.Key + " » hors du rayon du QG (40 m)"));
			for (const SlotDef& S : Out.Slots)
			{
				if (CirclesOverlap(Def.EastCm, Def.NorthCm, PadRadiusCm, S.EastCm, S.NorthCm, S.RadiusCm))
				{
					return Done(R.Fail("l'aire « " + Def.Key + " » chevauche l'emplacement « " + S.Key + " »"));
				}
			}
			for (const PadDef& Other : Out.Pads)
			{
				if (Other.Id == Def.Id) return Done(R.Fail("aire en double : " + Def.Key));
				if (CirclesOverlap(Def.EastCm, Def.NorthCm, PadRadiusCm, Other.EastCm, Other.NorthCm, PadRadiusCm))
				{
					return Done(R.Fail("les aires « " + Def.Key + " » et « " + Other.Key + " » se chevauchent"));
				}
			}
			bLandingPad = bLandingPad || Def.MinStage == HqStage::Landing;
			Out.Pads.push_back(std::move(Def));
		}
		if (!bLandingPad) return Done(R.Fail("il faut au moins une aire dès l'atterrissage (etape_min 1)"));

		// Capsules des achats.
		const Value* Caps = Root.Find("capsules");
		if (!Caps || !Caps->IsArray()) return Done(R.Fail("« capsules » doit être une liste"));
		for (const Value& C : Caps->Items)
		{
			if (!C.IsObject()) return Done(R.Fail("capsule invalide"));
			CapsuleDef Def;
			std::string ModuleKey;
			if (!R.Str(C, "noeud", Def.NodeKey) || !R.Str(C, "module", ModuleKey)) return Done(false);
			Def.Node = KeyToId(Def.NodeKey.c_str());
			Def.Module = KeyToId(ModuleKey.c_str());
			if (!Out.FindModule(Def.Module)) return Done(R.Fail("capsule « " + Def.NodeKey + " » : module inconnu « " + ModuleKey + " »"));
			if (Out.FindCapsule(Def.Node)) return Done(R.Fail("deux capsules pour le nœud « " + Def.NodeKey + " »"));
			bool bHasSlot = false;
			for (const SlotDef& S : Out.Slots) bHasSlot = bHasSlot || (S.Module == Def.Module && !S.bInitial);
			if (!bHasSlot) return Done(R.Fail("capsule « " + Def.NodeKey + " » : aucun emplacement pour « " + ModuleKey + " »"));
			Out.Capsules.push_back(std::move(Def));
		}

		// Descente.
		const Value* Descent = Root.Find("descente");
		if (!Descent || !Descent->IsObject()) return Done(R.Fail("« descente » manquante"));
		if (!R.Int32(*Descent, "altitude_m", 100, 100000, Out.DescentAltitudeM)
			|| !R.Int(*Descent, "duree_ms", 1000, 600000, Out.DescentMs)
			|| !R.Bool(*Descent, "outil_a_l_atterrissage", Out.bToolOnLanding))
		{
			return Done(false);
		}

		// Construction.
		const Value* Build = Root.Find("construction");
		if (!Build || !Build->IsObject()) return Done(R.Fail("« construction » manquante"));
		if (!R.Int32(*Build, "proprete_min_permil", 0, 1000, Out.BuildCleanPermil)
			|| !R.Int(*Build, "verification_ms", 100, 60000, Out.CheckEveryMs)
			|| !R.Stage(*Build, "lumieres_nuit_etape", Out.NightLightsStage))
		{
			return Done(false);
		}

		// Casiers.
		const Value* Lockers = Root.Find("casiers");
		if (!Lockers || !Lockers->IsObject()) return Done(R.Fail("« casiers » manquant"));
		int64_t PerHq = 0;
		if (!R.Int(*Lockers, "par_qg", 1, 1024, PerHq) || !R.Stage(*Lockers, "visibles_etape", Out.LockersVisibleStage)) return Done(false);
		Out.LockersPerHq = static_cast<uint32_t>(PerHq);
		if (!R.Cost(*Lockers, "cout_vestiaire", Out.ChangingCost)) return Done(false);
		const ModuleDef* Changing = Out.FindModule(KeyToId(BuildKindKey(BuildKind::Changing)));
		if (!Changing || Changing->Lockers == 0) return Done(R.Fail("il faut un module « vestiaire » qui ajoute des casiers"));

		// Dépôts avancés.
		const Value* Depot = Root.Find("depot_avance");
		if (!Depot || !Depot->IsObject()) return Done(R.Fail("« depot_avance » manquant"));
		if (!R.Stage(*Depot, "etape_min", Out.DepotMinStage)
			|| !R.Int32(*Depot, "rayon_cm", 50, 5000, Out.DepotRadiusCm)
			|| !R.Int32(*Depot, "proprete_min_permil", 0, 1000, Out.DepotCleanPermil)
			|| !R.Int32(*Depot, "ecart_min_m", 0, 100000, Out.DepotMinSpacingM)
			|| !R.Cost(*Depot, "cout", Out.DepotCost))
		{
			return Done(false);
		}

		// Modules initiaux : ceux de l'atterrissage.
		for (const SlotDef& S : Out.Slots)
		{
			const ModuleDef* M = Out.FindModule(S.Module);
			if (S.bInitial && M->Stage != HqStage::Landing) return Done(R.Fail("emplacement initial « " + S.Key + " » : son module n'est pas de l'atterrissage"));
		}
		return Done(true);
	}
}
