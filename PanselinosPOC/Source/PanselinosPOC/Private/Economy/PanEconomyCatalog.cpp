// Pansélinos - Économie de l'ère 0 (lot E0-4)
// Chargeur du catalogue (Data/Balance/ere0.json). Applique le schéma
// docs/contrats/schemas/balance_ere0.schema.json et les règles de
// tools/contracts/check_balance.py, en C++ pur, pour que le jeu refuse un
// fichier que la vérification Python aurait refusé.
#include "Economy/PanEconomyCatalog.h"

#include "PanJsonLite.h"

#include <initializer_list>
#include <map>

namespace Pan::Economy
{
	namespace
	{
		using Json::Value;

		struct Reader
		{
			std::vector<std::string>& Errors;

			void Err(const std::string& Where, const std::string& What) { Errors.push_back(Where + " : " + What); }

			/** Vérifie que l'objet n'a que les champs permis (ou commençant par « _ »). */
			bool CheckFields(const Value& Obj, const std::string& Where, std::initializer_list<const char*> Allowed)
			{
				if (!Obj.IsObject()) { Err(Where, "objet attendu"); return false; }
				bool bOk = true;
				for (const std::string& K : Obj.Keys)
				{
					if (!K.empty() && K[0] == '_') continue;
					bool bKnown = false;
					for (const char* A : Allowed) { if (K == A) { bKnown = true; break; } }
					if (!bKnown) { Err(Where, "champ inconnu « " + K + " »"); bOk = false; }
				}
				return bOk;
			}

			bool Int(const Value& Obj, const char* Name, const std::string& Where, int64_t Min, int64_t Max, int64_t& Out, bool bRequired = true)
			{
				const Value* V = Obj.Find(Name);
				if (!V)
				{
					if (bRequired) Err(Where, std::string("champ « ") + Name + " » manquant");
					return false;
				}
				int64_t X = 0;
				if (!V->AsInt64(X)) { Err(Where, std::string("« ") + Name + " » doit être un entier"); return false; }
				if (X < Min || X > Max)
				{
					Err(Where, std::string("« ") + Name + " » hors bornes (" + std::to_string(X) + ")");
					return false;
				}
				Out = X;
				return true;
			}

			bool Str(const Value& Obj, const char* Name, const std::string& Where, std::string& Out)
			{
				const Value* V = Obj.Find(Name);
				if (!V) { Err(Where, std::string("champ « ") + Name + " » manquant"); return false; }
				if (!V->IsString()) { Err(Where, std::string("« ") + Name + " » doit être une chaîne"); return false; }
				Out = V->Text;
				return true;
			}

			bool Key(const Value& Obj, const char* Name, const std::string& Where, std::string& Out)
			{
				if (!Str(Obj, Name, Where, Out)) return false;
				if (!IsValidKey(Out)) { Err(Where, "clé invalide « " + Out + " » (attendu ^[a-z0-9_]+$)"); return false; }
				return true;
			}

			static bool IsValidKey(const std::string& K)
			{
				if (K.empty()) return false;
				for (char C : K)
				{
					if (!((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '_')) return false;
				}
				return true;
			}
		};

		// Bornes techniques (pas d'équilibrage) : évitent tout débordement dans
		// les calculs entiers de l'économie.
		constexpr int64_t kMaxPrice = int64_t(1) << 40;
		constexpr int64_t kMaxCost = int64_t(1) << 50;
		constexpr int64_t kMaxSpec = int64_t(1) << 30;
		constexpr int64_t kMaxPermil = 1000000;  // ×1 000

		ToolId ToolFromKey(const std::string& K)
		{
			for (ToolId T : kEra0Tools)
			{
				if (K == ToolKey(T)) return T;
			}
			return ToolId::None;
		}

		int ToolIndex(ToolId T)
		{
			for (int I = 0; I < kNumEra0Tools; ++I)
			{
				if (kEra0Tools[I] == T) return I;
			}
			return -1;
		}

		bool StatFromKey(const std::string& K, ToolStat& Out)
		{
			if (K == "width") { Out = ToolStat::Width; return true; }
			if (K == "head_speed") { Out = ToolStat::HeadSpeed; return true; }
			if (K == "reserve_capacity") { Out = ToolStat::ReserveCapacity; return true; }
			return false;
		}

		bool PlayerStatFromKey(const std::string& K, PlayerStat& Out)
		{
			for (PlayerStat P : { PlayerStat::MoveSpeed, PlayerStat::JumpHeight, PlayerStat::DepotReach })
			{
				if (K == PlayerStatKey(P)) { Out = P; return true; }
			}
			return false;
		}

		bool FeatureFromKey(const std::string& K, FeatureId& Out)
		{
			for (FeatureId F : kAllFeatures)
			{
				if (K == FeatureKey(F)) { Out = F; return true; }
			}
			return false;
		}

		bool MachineFromKey(const std::string& K, MachineId& Out)
		{
			// Clés du contrat (MachineKey) : autolaveuse, et depuis la v1.1 les
			// fusées du pas de tir (lot E0-16).
			for (MachineId M : kAllMachines)
			{
				if (K == MachineKey(M)) { Out = M; return true; }
			}
			return false;
		}

		uint64_t HashString(uint64_t H, const std::string& S)
		{
			H = HashU64(H, S.size());
			return HashBytes(S.data(), S.size(), H);
		}

		uint64_t ComputeFingerprint(const EconomyCatalog& C)
		{
			uint64_t H = kFnvOffset;
			H = HashU64(H, kVersion);
			H = HashU64(H, uint64_t(C.DustDensityGPerM2));
			for (const ToolDef& T : C.Tools)
			{
				H = HashU64(H, uint64_t(T.Base.Tool));
				H = HashU64(H, uint64_t(int64_t(T.Base.WidthMm)));
				H = HashU64(H, uint64_t(int64_t(T.Base.HeadSpeedMmPerS)));
				H = HashU64(H, uint64_t(T.Base.ReserveCapacityG));
				H = HashU64(H, T.bUnlockedAtStart ? 1u : 0u);
			}
			H = HashU64(H, C.Products.size());
			for (const ProductDef& P : C.Products)
			{
				H = HashString(H, P.Key);
				H = HashU64(H, uint64_t(P.Id));
				H = HashU64(H, uint64_t(P.PriceCreditsPerKg));
			}
			H = HashU64(H, uint64_t(C.CertificationCm2PerPoint));
			H = HashU64(H, uint64_t(C.DossiersPerScan));
			H = HashU64(H, C.Nodes.size());
			for (const MatrixNodeDef& N : C.Nodes)
			{
				H = HashString(H, N.Key);
				for (Amount A : N.Cost.Values) H = HashU64(H, uint64_t(A));
				H = HashU64(H, N.Requires.size());
				for (MatrixNodeId R : N.Requires) H = HashU64(H, R);
				H = HashU64(H, N.Effects.size());
				for (const MatrixEffect& E : N.Effects)
				{
					H = HashU64(H, uint64_t(E.Kind));
					H = HashU64(H, uint64_t(E.Tool));
					H = HashU64(H, uint64_t(E.Stat));
					H = HashU64(H, uint64_t(int64_t(E.Factor)));
					H = HashU64(H, uint64_t(E.Machine));
					// Effets du joueur (15 décembre 2026) : hachés seulement pour eux,
					// les catalogues d'avant gardent leur empreinte.
					if (E.Kind == MatrixEffectKind::PlayerModifier) H = HashU64(H, uint64_t(E.Player));
					if (E.Kind == MatrixEffectKind::UnlockFeature) H = HashU64(H, uint64_t(E.Feature));
				}
			}
			// Bâtiments du hub (v1.2) : seulement s'il y en a, pour qu'un catalogue
			// sans hub_ere0.json garde l'empreinte d'avant (sauvegardes, références).
			if (!C.Builds.empty())
			{
				H = HashU64(H, 0x444C4955ull);  // « UILD »
				H = HashU64(H, C.Builds.size());
				for (const BuildDef& B : C.Builds)
				{
					H = HashString(H, B.Key);
					for (Amount A : B.Cost.Values) H = HashU64(H, uint64_t(A));
				}
			}
			return H;
		}

		void ReadTools(Reader& R, const Value& Root, EconomyCatalog& Out)
		{
			const Value* Tools = Root.Find("tools");
			if (!Tools || !Tools->IsArray()) { R.Err("tools", "tableau attendu"); return; }
			if (Tools->Items.size() != size_t(kNumEra0Tools))
			{
				R.Err("tools", "exactement " + std::to_string(kNumEra0Tools) + " outils attendus");
			}
			bool Seen[kNumEra0Tools] = {};
			for (size_t I = 0; I < Tools->Items.size(); ++I)
			{
				const Value& T = Tools->Items[I];
				const std::string Where = "tools[" + std::to_string(I) + "]";
				R.CheckFields(T, Where, { "key", "width_mm", "head_speed_mm_s", "reserve_capacity_g", "unlocked_at_start", "layer_quarters_per_pass" });  // quarts : lu par E0-1 / E0-3
				std::string Key;
				if (!R.Str(T, "key", Where, Key)) continue;
				const ToolId Id = ToolFromKey(Key);
				const int Idx = ToolIndex(Id);
				if (Idx < 0) { R.Err(Where, "outil inconnu « " + Key + " » (voir ToolKey de PanTools.h)"); continue; }
				if (Seen[Idx]) { R.Err(Where, "outil en double « " + Key + " »"); continue; }
				Seen[Idx] = true;
				int64_t W = 0, S = 0, Cap = 0;
				R.Int(T, "width_mm", Where, 1, kMaxSpec, W);
				R.Int(T, "head_speed_mm_s", Where, 1, kMaxSpec, S);
				R.Int(T, "reserve_capacity_g", Where, 1, kMaxSpec, Cap);
				const Value* U = T.Find("unlocked_at_start");
				if (!U) R.Err(Where, "champ « unlocked_at_start » manquant");
				else if (!U->IsBool()) R.Err(Where, "« unlocked_at_start » doit être un booléen");
				ToolDef& D = Out.Tools[Idx];
				D.Base.Tool = Id;
				D.Base.WidthMm = static_cast<LengthMm>(W);
				D.Base.HeadSpeedMmPerS = static_cast<SpeedMmPerS>(S);
				D.Base.ReserveCapacityG = Cap;
				D.bUnlockedAtStart = U && U->IsBool() && U->Bool;
			}
			for (int I = 0; I < kNumEra0Tools; ++I)
			{
				if (!Seen[I]) R.Err("tools", std::string("outil manquant « ") + ToolKey(kEra0Tools[I]) + " »");
			}
		}

		void ReadProducts(Reader& R, const Value& Root, EconomyCatalog& Out)
		{
			const Value* Products = Root.Find("products");
			if (!Products || !Products->IsArray() || Products->Items.empty()) { R.Err("products", "tableau non vide attendu"); return; }
			for (size_t I = 0; I < Products->Items.size(); ++I)
			{
				const Value& P = Products->Items[I];
				const std::string Where = "products[" + std::to_string(I) + "]";
				R.CheckFields(P, Where, { "key", "id", "price_credits_per_kg" });
				ProductDef D;
				int64_t Id = 0, Price = 0;
				const bool bKey = R.Key(P, "key", Where, D.Key);
				const bool bId = R.Int(P, "id", Where, 1, int64_t(UINT32_MAX), Id);
				const bool bPrice = R.Int(P, "price_credits_per_kg", Where, 0, kMaxPrice, Price);
				if (!bKey || !bId || !bPrice) continue;
				D.Id = static_cast<ProductId>(static_cast<uint32_t>(Id));
				D.PriceCreditsPerKg = Price;
				for (const ProductDef& Other : Out.Products)
				{
					if (Other.Id == D.Id) R.Err(Where, "identifiant de produit en double " + std::to_string(Id));
					if (Other.Key == D.Key) R.Err(Where, "clé de produit en double « " + D.Key + " »");
				}
				Out.Products.push_back(D);
			}
		}

		void ReadEffects(Reader& R, const Value& Node, const std::string& Where, MatrixNodeDef& D)
		{
			const Value* Effects = Node.Find("effects");
			if (!Effects || !Effects->IsArray() || Effects->Items.empty()) { R.Err(Where, "« effects » : tableau non vide attendu"); return; }
			for (size_t I = 0; I < Effects->Items.size(); ++I)
			{
				const Value& E = Effects->Items[I];
				const std::string W = Where + ".effects[" + std::to_string(I) + "]";
				std::string Kind;
				if (!E.IsObject()) { R.Err(W, "objet attendu"); continue; }
				if (!R.Str(E, "kind", W, Kind)) continue;
				MatrixEffect Fx;
				if (Kind == "unlock_tool" || Kind == "tool_modifier")
				{
					const bool bModifier = Kind == "tool_modifier";
					if (bModifier) R.CheckFields(E, W, { "kind", "tool", "stat", "factor_permil" });
					else R.CheckFields(E, W, { "kind", "tool" });
					std::string ToolK;
					if (!R.Str(E, "tool", W, ToolK)) continue;
					Fx.Tool = ToolFromKey(ToolK);
					if (Fx.Tool == ToolId::None) { R.Err(W, "outil inconnu « " + ToolK + " »"); continue; }
					if (bModifier)
					{
						std::string StatK;
						int64_t F = 0;
						if (!R.Str(E, "stat", W, StatK)) continue;
						if (!StatFromKey(StatK, Fx.Stat)) { R.Err(W, "caractéristique inconnue « " + StatK + " »"); continue; }
						if (!R.Int(E, "factor_permil", W, 1001, kMaxPermil, F)) continue;
						Fx.Kind = MatrixEffectKind::ToolModifier;
						Fx.Factor = static_cast<Permil>(F);
					}
					else
					{
						Fx.Kind = MatrixEffectKind::UnlockTool;
					}
				}
				else if (Kind == "unlock_machine")
				{
					R.CheckFields(E, W, { "kind", "machine" });
					std::string MachineK;
					if (!R.Str(E, "machine", W, MachineK)) continue;
					if (!MachineFromKey(MachineK, Fx.Machine)) { R.Err(W, "machine inconnue « " + MachineK + " »"); continue; }
					Fx.Kind = MatrixEffectKind::UnlockMachine;
				}
				else if (Kind == "player_modifier")
				{
					// Ajout du 15 décembre 2026 (PanPlayer.h) : bottes, saut, portée au dépôt.
					R.CheckFields(E, W, { "kind", "stat", "factor_permil" });
					std::string StatK;
					int64_t F = 0;
					if (!R.Str(E, "stat", W, StatK)) continue;
					if (!PlayerStatFromKey(StatK, Fx.Player)) { R.Err(W, "caractéristique du joueur inconnue « " + StatK + " »"); continue; }
					if (!R.Int(E, "factor_permil", W, 1001, kMaxPermil, F)) continue;
					Fx.Kind = MatrixEffectKind::PlayerModifier;
					Fx.Factor = static_cast<Permil>(F);
				}
				else if (Kind == "unlock_feature")
				{
					R.CheckFields(E, W, { "kind", "feature" });
					std::string FeatureK;
					if (!R.Str(E, "feature", W, FeatureK)) continue;
					if (!FeatureFromKey(FeatureK, Fx.Feature)) { R.Err(W, "fonction inconnue « " + FeatureK + " »"); continue; }
					Fx.Kind = MatrixEffectKind::UnlockFeature;
				}
				else
				{
					R.Err(W, "nature d'effet inconnue « " + Kind + " »");
					continue;
				}
				D.Effects.push_back(Fx);
			}
		}

		void ReadMatrix(Reader& R, const Value& Root, EconomyCatalog& Out)
		{
			const Value* Matrix = Root.Find("matrix");
			if (!Matrix || !Matrix->IsArray() || Matrix->Items.empty()) { R.Err("matrix", "tableau non vide attendu"); return; }

			std::vector<std::vector<std::string>> RequireKeys;
			for (size_t I = 0; I < Matrix->Items.size(); ++I)
			{
				const Value& N = Matrix->Items[I];
				const std::string Where = "matrix[" + std::to_string(I) + "]";
				R.CheckFields(N, Where, { "key", "cost", "requires", "effects" });
				MatrixNodeDef D;
				if (!R.Key(N, "key", Where, D.Key)) continue;
				const std::string W = "matrix « " + D.Key + " »";
				D.Id = KeyToId(D.Key.c_str());

				const Value* Cost = N.Find("cost");
				if (!Cost) R.Err(W, "champ « cost » manquant");
				else if (R.CheckFields(*Cost, W + ".cost", { "credits", "certification", "heritage" }))
				{
					int64_t A = 0;
					if (R.Int(*Cost, "credits", W + ".cost", 0, kMaxCost, A, false)) D.Cost[Currency::Credits] = A;
					if (R.Int(*Cost, "certification", W + ".cost", 0, kMaxCost, A, false)) D.Cost[Currency::Certification] = A;
					if (R.Int(*Cost, "heritage", W + ".cost", 0, kMaxCost, A, false)) D.Cost[Currency::Heritage] = A;
				}

				std::vector<std::string> Reqs;
				const Value* Requires = N.Find("requires");
				if (!Requires || !Requires->IsArray()) R.Err(W, "« requires » : tableau attendu");
				else
				{
					for (const Value& Q : Requires->Items)
					{
						if (!Q.IsString() || !Reader::IsValidKey(Q.Text)) { R.Err(W, "prérequis invalide"); continue; }
						Reqs.push_back(Q.Text);
					}
				}
				ReadEffects(R, N, W, D);
				Out.Nodes.push_back(D);
				RequireKeys.push_back(Reqs);
			}

			// Clés uniques, collisions de KeyToId (nœuds et produits, comme check_balance.py).
			std::map<uint32_t, std::string> Ids;
			std::map<std::string, size_t> ByKey;
			for (size_t I = 0; I < Out.Nodes.size(); ++I)
			{
				const std::string& K = Out.Nodes[I].Key;
				if (ByKey.count(K)) { R.Err("matrix", "clé de nœud en double « " + K + " »"); continue; }
				ByKey[K] = I;
			}
			auto CheckId = [&R, &Ids](const std::string& K)
			{
				const uint32_t Id = KeyToId(K.c_str());
				auto It = Ids.find(Id);
				if (It != Ids.end() && It->second != K) R.Err("KeyToId", "collision entre « " + It->second + " » et « " + K + " »");
				Ids[Id] = K;
			};
			for (const MatrixNodeDef& N : Out.Nodes) CheckId(N.Key);
			for (const ProductDef& P : Out.Products) CheckId(P.Key);

			// Prérequis existants.
			for (size_t I = 0; I < Out.Nodes.size(); ++I)
			{
				for (const std::string& Q : RequireKeys[I])
				{
					auto It = ByKey.find(Q);
					if (It == ByKey.end()) { R.Err("matrix « " + Out.Nodes[I].Key + " »", "prérequis inconnu « " + Q + " »"); continue; }
					if (It->second == I) { R.Err("matrix « " + Out.Nodes[I].Key + " »", "se requiert lui-même"); continue; }
					Out.Nodes[I].Requires.push_back(Out.Nodes[It->second].Id);
				}
			}

			// Pas de cycle (parcours en profondeur itératif : 0 = blanc, 1 = en cours, 2 = fini).
			std::vector<int> State(Out.Nodes.size(), 0);
			for (size_t Start = 0; Start < Out.Nodes.size(); ++Start)
			{
				if (State[Start] != 0) continue;
				std::vector<std::pair<size_t, size_t>> Stack;  // (nœud, prochain prérequis à visiter)
				Stack.emplace_back(Start, 0);
				State[Start] = 1;
				bool bCycle = false;
				while (!Stack.empty() && !bCycle)
				{
					auto& Top = Stack.back();
					const MatrixNodeDef& N = Out.Nodes[Top.first];
					if (Top.second >= N.Requires.size())
					{
						State[Top.first] = 2;
						Stack.pop_back();
						continue;
					}
					const int Next = Out.NodeIndex(N.Requires[Top.second++]);
					if (Next < 0) continue;
					if (State[size_t(Next)] == 1)
					{
						R.Err("matrix", "cycle de prérequis passant par « " + Out.Nodes[size_t(Next)].Key + " »");
						bCycle = true;
					}
					else if (State[size_t(Next)] == 0)
					{
						State[size_t(Next)] = 1;
						Stack.emplace_back(size_t(Next), 0);
					}
				}
				if (bCycle) break;
			}

			bool bScrubber = false;
			for (const MatrixNodeDef& N : Out.Nodes)
			{
				for (const MatrixEffect& E : N.Effects)
				{
					if (E.Kind == MatrixEffectKind::UnlockMachine && E.Machine == MachineId::RideOnScrubber) bScrubber = true;
				}
			}
			if (!bScrubber) R.Err("matrix", "aucun nœud ne débloque l'autolaveuse (fin de la slice)");

			// Plafonds du joueur (décidés le 15 décembre 2026, PanPlayer.h) : tous les
			// nœuds achetés ensemble ne doivent pas les dépasser ; une fonction ne se
			// débloque qu'une fois.
			int64_t Product[kNumPlayerStats] = { kPermilOne, kPermilOne, kPermilOne };
			uint32_t Features = 0;
			for (const MatrixNodeDef& N : Out.Nodes)
			{
				for (const MatrixEffect& E : N.Effects)
				{
					if (E.Kind == MatrixEffectKind::PlayerModifier)
					{
						int64_t& P = Product[int(E.Player)];
						P = P * E.Factor / kPermilOne;
						if (P > MaxPlayerStat(E.Player))
							R.Err("matrix « " + N.Key + " »", std::string("« ") + PlayerStatKey(E.Player) + " » dépasse le plafond de " + std::to_string(MaxPlayerStat(E.Player)) + " ‰ (GDD §3.4.4, décision du 15 décembre 2026)");
					}
					else if (E.Kind == MatrixEffectKind::UnlockFeature)
					{
						if (Features & FeatureBit(E.Feature)) R.Err("matrix « " + N.Key + " »", std::string("fonction « ") + FeatureKey(E.Feature) + " » déjà débloquée par un autre nœud");
						Features |= FeatureBit(E.Feature);
					}
				}
			}
		}

		/** Remarques non bloquantes, tirées du GDD (Proposition E0-4). */
		void Lint(EconomyCatalog& C)
		{
			bool bAnyStart = false;
			for (int I = 0; I < kNumEra0Tools; ++I)
			{
				const ToolDef& T = C.Tools[I];
				bAnyStart = bAnyStart || T.bUnlockedAtStart;
				if (T.bUnlockedAtStart) continue;
				bool bUnlockable = false;
				for (const MatrixNodeDef& N : C.Nodes)
				{
					for (const MatrixEffect& E : N.Effects)
					{
						if (E.Kind == MatrixEffectKind::UnlockTool && E.Tool == T.Base.Tool) bUnlockable = true;
					}
				}
				if (!bUnlockable) C.Warnings.push_back(std::string("outil « ") + ToolKey(kEra0Tools[I]) + " » jamais disponible (ni au départ, ni par la Matrice)");
			}
			if (!bAnyStart) C.Warnings.push_back("aucun outil disponible au départ (la brosse à dents est fournie, GDD §3.4.1)");
			for (const MatrixNodeDef& N : C.Nodes)
			{
				for (const MatrixEffect& E : N.Effects)
				{
					if (E.Kind == MatrixEffectKind::ToolModifier && (E.Factor < 2000 || E.Factor > 10000))
					{
						C.Warnings.push_back("nœud « " + N.Key + " » : facteur " + std::to_string(E.Factor) + " ‰ hors de ×2 à ×10 (GDD §3.5 règle 4)");
					}
					if (E.Kind == MatrixEffectKind::UnlockTool)
					{
						const ToolDef* T = C.FindTool(E.Tool);
						if (T && T->bUnlockedAtStart) C.Warnings.push_back("nœud « " + N.Key + " » débloque un outil déjà disponible au départ");
					}
				}
				if (N.Cost[Currency::Credits] == 0 && N.Cost[Currency::Certification] == 0 && N.Cost[Currency::Heritage] == 0)
				{
					C.Warnings.push_back("nœud « " + N.Key + " » gratuit");
				}
			}
			if (C.CertificationCm2PerPoint == 0) C.Warnings.push_back("section « certification » absente : aucun Point de Certification");
			if (C.DossiersPerScan == 0) C.Warnings.push_back("un scan ne rapporte aucun Dossier Patrimoine");
		}
	}

	const ProductDef* EconomyCatalog::FindProduct(ProductId Id) const
	{
		for (const ProductDef& P : Products) { if (P.Id == Id) return &P; }
		return nullptr;
	}

	const MatrixNodeDef* EconomyCatalog::FindNode(MatrixNodeId Id) const
	{
		const int I = NodeIndex(Id);
		return I < 0 ? nullptr : &Nodes[size_t(I)];
	}

	const MatrixNodeDef* EconomyCatalog::FindNode(const std::string& Key) const
	{
		for (const MatrixNodeDef& N : Nodes) { if (N.Key == Key) return &N; }
		return nullptr;
	}

	const ToolDef* EconomyCatalog::FindTool(ToolId Tool) const
	{
		const int I = ToolIndex(Tool);
		return I < 0 ? nullptr : &Tools[I];
	}

	const BuildDef* EconomyCatalog::FindBuild(BuildId Id) const
	{
		if (Id == 0) return nullptr;
		for (const BuildDef& B : Builds) { if (B.Id == Id) return &B; }
		return nullptr;
	}

	int EconomyCatalog::NodeIndex(MatrixNodeId Id) const
	{
		for (size_t I = 0; I < Nodes.size(); ++I)
		{
			if (Nodes[I].Id == Id) return static_cast<int>(I);
		}
		return -1;
	}

	bool LoadCatalogFromJson(const std::string& JsonText, EconomyCatalog& Out, std::vector<std::string>& OutErrors)
	{
		Out = EconomyCatalog();
		OutErrors.clear();
		Value Root;
		std::string ParseError;
		if (!Json::Parse(JsonText, Root, ParseError)) { OutErrors.push_back(ParseError); return false; }

		Reader R{ OutErrors };
		R.CheckFields(Root, "racine", { "contracts_version", "dust", "tools", "products", "certification", "heritage", "matrix" });
		if (!Root.IsObject()) return false;

		int64_t Version = 0;
		if (R.Int(Root, "contracts_version", "racine", 0, INT32_MAX, Version) && Version != int64_t(kVersion))
		{
			R.Err("racine", "contracts_version " + std::to_string(Version) + " au lieu de " + std::to_string(kVersion));
		}

		const Value* Dust = Root.Find("dust");
		if (!Dust) R.Err("racine", "champ « dust » manquant");
		else
		{
			R.CheckFields(*Dust, "dust", { "surface_density_g_per_m2" });
			int64_t D = 0;
			if (R.Int(*Dust, "surface_density_g_per_m2", "dust", 1, kMaxSpec, D)) Out.DustDensityGPerM2 = D;
		}

		ReadTools(R, Root, Out);
		ReadProducts(R, Root, Out);

		if (const Value* Cert = Root.Find("certification"))
		{
			R.CheckFields(*Cert, "certification", { "cm2_per_point" });
			int64_t P = 0;
			if (R.Int(*Cert, "cm2_per_point", "certification", 1, kMaxCost, P)) Out.CertificationCm2PerPoint = P;
		}
		if (const Value* Her = Root.Find("heritage"))
		{
			R.CheckFields(*Her, "heritage", { "dossiers_per_scan" });
			int64_t D = 0;
			if (R.Int(*Her, "dossiers_per_scan", "heritage", 0, kMaxCost, D, false)) Out.DossiersPerScan = D;
		}

		ReadMatrix(R, Root, Out);

		if (!OutErrors.empty())
		{
			Out = EconomyCatalog();
			return false;
		}
		Lint(Out);
		Out.Fingerprint = ComputeFingerprint(Out);
		return true;
	}

	bool LoadBuildCostsFromJson(const std::string& HubJsonText, EconomyCatalog& InOut, std::vector<std::string>& OutErrors)
	{
		OutErrors.clear();
		Value Root;
		std::string ParseError;
		if (!Json::Parse(HubJsonText, Root, ParseError)) { OutErrors.push_back(ParseError); return false; }
		if (!Root.IsObject()) { OutErrors.push_back("racine : objet attendu"); return false; }
		Reader R{ OutErrors };

		int64_t Version = 0;
		if (R.Int(Root, "contracts_version", "racine", 0, INT32_MAX, Version) && Version != int64_t(kVersion))
		{
			R.Err("racine", "contracts_version " + std::to_string(Version) + " au lieu de " + std::to_string(kVersion));
		}

		std::vector<BuildDef> Builds;
		for (const char* Key : kEra0BuildKeys)
		{
			const std::string Where = Key;
			const Value* Obj = Root.Find(Key);
			if (!Obj || !Obj->IsObject()) { R.Err(Where, "objet attendu (bâtiment du contrat 5)"); continue; }
			const Value* Cost = Obj->Find("cout");
			if (!Cost) { R.Err(Where, "champ « cout » manquant"); continue; }
			if (!R.CheckFields(*Cost, Where + ".cout", { "credits", "certification", "heritage" })) continue;
			BuildDef B;
			B.Key = Key;
			B.Id = KeyToId(Key);
			int64_t A = 0;
			if (R.Int(*Cost, "credits", Where + ".cout", 0, kMaxCost, A, false)) B.Cost[Currency::Credits] = A;
			if (R.Int(*Cost, "certification", Where + ".cout", 0, kMaxCost, A, false)) B.Cost[Currency::Certification] = A;
			if (R.Int(*Cost, "heritage", Where + ".cout", 0, kMaxCost, A, false)) B.Cost[Currency::Heritage] = A;
			if (B.Cost[Currency::Credits] == 0 && B.Cost[Currency::Certification] == 0 && B.Cost[Currency::Heritage] == 0)
			{
				R.Err(Where + ".cout", "bâtiment gratuit (un achat répétable gratuit se répéterait sans fin)");
				continue;
			}
			for (const MatrixNodeDef& N : InOut.Nodes)
			{
				if (N.Id == B.Id) R.Err(Where, "KeyToId en collision avec le nœud « " + N.Key + " »");
			}
			for (const ProductDef& P : InOut.Products)
			{
				if (KeyToId(P.Key.c_str()) == B.Id) R.Err(Where, "KeyToId en collision avec le produit « " + P.Key + " »");
			}
			Builds.push_back(B);
		}
		if (!OutErrors.empty()) return false;
		InOut.Builds = Builds;
		InOut.Fingerprint = ComputeFingerprint(InOut);
		return true;
	}
}
