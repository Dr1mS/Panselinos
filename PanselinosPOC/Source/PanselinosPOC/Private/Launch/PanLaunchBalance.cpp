// Pansélinos - Fusée et silo du hub de l'ère 0 (lot E0-16)
// Lecture et contrôle des réglages du pas de tir (voir PanLaunchBalance.h).
#include "Launch/PanLaunchBalance.h"

// Lecteur JSON du lot E0-4, utilisé en lecture seule (même module Unreal).
#include "../Economy/PanJsonLite.h"

#include <cstdint>
#include <set>

namespace Pan::Launch
{
	namespace
	{
		using Pan::Economy::Json::Value;

		constexpr int64_t kMaxDurationMs = 3600000;       // 1 h : au-delà, c'est une faute de frappe
		constexpr int64_t kMaxPayloadG = 1000000000;      // 1 000 t

		bool MachineFromKey(const std::string& Key, MachineId& Out)
		{
			for (MachineId M : kAllMachines)
			{
				if (IsRocketMachine(M) && Key == MachineKey(M)) { Out = M; return true; }
			}
			return false;
		}

		struct Reader
		{
			std::string Error;

			bool Fail(const std::string& Where, const std::string& What)
			{
				if (Error.empty()) Error = Where + " : " + What;
				return false;
			}

			bool Fields(const Value& Obj, const std::string& Where, std::initializer_list<const char*> Allowed)
			{
				for (const std::string& K : Obj.Keys)
				{
					if (!K.empty() && K[0] == '_') continue;  // commentaires
					bool bKnown = false;
					for (const char* A : Allowed) bKnown = bKnown || K == A;
					if (!bKnown) return Fail(Where, "champ inconnu « " + K + " »");
				}
				return true;
			}

			bool Int(const Value& Obj, const char* Name, const std::string& Where, int64_t Min, int64_t Max, int64_t& Out)
			{
				const Value* V = Obj.Find(Name);
				if (!V) return Fail(Where, std::string("« ") + Name + " » manquant");
				if (!V->IsNumber() || !V->AsInt64(Out)) return Fail(Where, std::string("« ") + Name + " » : entier attendu");
				if (Out < Min || Out > Max)
				{
					return Fail(Where, std::string("« ") + Name + " » hors bornes [" + std::to_string(Min) + ", " + std::to_string(Max) + "]");
				}
				return true;
			}
		};
	}

	const RocketDef* LaunchBalance::Find(uint32_t RocketId) const
	{
		for (const RocketDef& R : Rockets)
		{
			if (R.Id == RocketId) return &R;
		}
		return nullptr;
	}

	int64_t LaunchBalance::MaxThroughputGPerHour(const RocketDef& Rocket) const
	{
		const GameTimeMs Cycle = MinCycleMs();
		if (Cycle <= 0) return 0;
		return Rocket.PayloadG * 3600000 / Cycle;
	}

	uint64_t LaunchBalance::Hash() const
	{
		uint64_t H = HashU64(kFnvOffset, uint64_t(Product));
		H = HashU64(H, uint64_t(PrepareMs));
		H = HashU64(H, uint64_t(FillMinMs));
		H = HashU64(H, uint64_t(CountdownMs));
		H = HashU64(H, uint64_t(FlightMs));
		H = HashU64(H, uint64_t(int64_t(BacklogRockets)));
		H = HashU64(H, Rockets.size());
		for (const RocketDef& R : Rockets)
		{
			H = HashU64(H, R.Id);
			H = HashU64(H, uint64_t(R.Machine));
			H = HashU64(H, uint64_t(R.PayloadG));
		}
		return H;
	}

	std::string ValidateLaunchBalance(const LaunchBalance& B)
	{
		if (B.Product == ProductId::None) return "produit vendu manquant";
		if (B.PrepareMs <= 0 || B.FlightMs <= 0) return "préparation et vol doivent durer plus de 0 ms";
		if (B.FillMinMs < 0 || B.CountdownMs < 0) return "remplissage et compte à rebours ne peuvent pas être négatifs";
		if (B.BacklogRockets < 0) return "seuil d'engorgement négatif";
		if (B.Rockets.empty()) return "aucune fusée";
		std::set<uint32_t> Ids;
		std::set<MachineId> Machines;
		for (size_t I = 0; I < B.Rockets.size(); ++I)
		{
			const RocketDef& R = B.Rockets[I];
			const std::string W = "fusée « " + R.Key + " »";
			if (R.Key.empty() || R.Id != KeyToId(R.Key.c_str())) return W + " : identifiant différent de KeyToId(clé)";
			if (!Ids.insert(R.Id).second) return W + " : clé ou identifiant en double";
			if (R.PayloadG <= 0) return W + " : charge nulle";
			if (I == 0 && R.Machine != MachineId::None) return W + " : la première fusée est disponible au départ (pas de machine)";
			if (I > 0)
			{
				if (!IsRocketMachine(R.Machine)) return W + " : machine de fusée attendue";
				if (!Machines.insert(R.Machine).second) return W + " : machine déjà prise par une autre fusée";
				if (R.PayloadG <= B.Rockets[I - 1].PayloadG) return W + " : charge pas plus grande que la fusée précédente";
			}
		}
		return std::string();
	}

	bool ParseLaunchBalance(const std::string& Text, LaunchBalance& Out, std::string& OutError)
	{
		Out = LaunchBalance();
		Value Root;
		std::string JsonError;
		if (!Pan::Economy::Json::Parse(Text, Root, JsonError)) { OutError = "JSON : " + JsonError; return false; }
		Reader R;
		if (!Root.IsObject()) { OutError = "racine : objet attendu"; return false; }
		R.Fields(Root, "racine", { "contracts_version", "product_id", "pad", "rockets" });

		int64_t V = 0;
		if (R.Int(Root, "contracts_version", "racine", 0, INT32_MAX, V) && V != int64_t(kVersion))
		{
			R.Fail("racine", "contracts_version " + std::to_string(V) + " au lieu de " + std::to_string(kVersion));
		}
		if (R.Int(Root, "product_id", "racine", 1, UINT32_MAX, V)) Out.Product = static_cast<ProductId>(uint32_t(V));

		const Value* Pad = Root.Find("pad");
		if (!Pad || !Pad->IsObject()) R.Fail("pad", "objet attendu");
		else
		{
			R.Fields(*Pad, "pad", { "prepare_ms", "fill_min_ms", "countdown_ms", "flight_ms", "backlog_rockets" });
			if (R.Int(*Pad, "prepare_ms", "pad", 1, kMaxDurationMs, V)) Out.PrepareMs = V;
			if (R.Int(*Pad, "fill_min_ms", "pad", 0, kMaxDurationMs, V)) Out.FillMinMs = V;
			if (R.Int(*Pad, "countdown_ms", "pad", 0, kMaxDurationMs, V)) Out.CountdownMs = V;
			if (R.Int(*Pad, "flight_ms", "pad", 1, kMaxDurationMs, V)) Out.FlightMs = V;
			if (R.Int(*Pad, "backlog_rockets", "pad", 0, 1000, V)) Out.BacklogRockets = int32_t(V);
		}

		const Value* Rockets = Root.Find("rockets");
		if (!Rockets || !Rockets->IsArray() || Rockets->Items.empty()) R.Fail("rockets", "tableau non vide attendu");
		else
		{
			for (size_t I = 0; I < Rockets->Items.size(); ++I)
			{
				const Value& Item = Rockets->Items[I];
				const std::string W = "rockets[" + std::to_string(I) + "]";
				if (!Item.IsObject()) { R.Fail(W, "objet attendu"); continue; }
				R.Fields(Item, W, { "key", "machine", "payload_g" });
				RocketDef D;
				const Value* Key = Item.Find("key");
				if (!Key || !Key->IsString() || Key->Text.empty()) { R.Fail(W, "« key » : texte attendu"); continue; }
				D.Key = Key->Text;
				D.Id = KeyToId(D.Key.c_str());
				if (const Value* M = Item.Find("machine"))
				{
					if (!M->IsString() || !MachineFromKey(M->Text, D.Machine))
					{
						R.Fail(W, "« machine » : clé de fusée attendue (fusee_navette_cargo, fusee_cargo, fusee_gros_porteur)");
						continue;
					}
				}
				if (R.Int(Item, "payload_g", W, 1, kMaxPayloadG, V)) D.PayloadG = V;
				Out.Rockets.push_back(D);
			}
		}

		if (R.Error.empty())
		{
			const std::string Rule = ValidateLaunchBalance(Out);
			if (!Rule.empty()) R.Fail("règles", Rule);
		}
		if (!R.Error.empty())
		{
			OutError = R.Error;
			return false;
		}
		return true;
	}
}
