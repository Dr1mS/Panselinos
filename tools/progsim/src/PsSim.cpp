// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
#include "PsSim.h"
#include "PsEconomyStub.h"
#include "PsJson.h"

#include "CleaningTools/PanReserve.h"
#include "Depot/PanDepot.h"
#include "Launch/PanLaunchPad.h"

#include <algorithm>
#include <cstdio>
#include <functional>
#include <memory>

#ifdef PAN_PROGSIM_WITH_E04
#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanEconomyCatalog.h"
#endif

namespace Pan::ProgSim
{
	namespace
	{
		constexpr int64_t kMinuteMs = 60000;
		constexpr int64_t kM2Mm2 = 1000000;      // mm² par m²
		constexpr int64_t kParkingMm2 = 1000 * kM2Mm2;
		// Objet scanné par le bouchon : la vraie clé est celle de Data/Heritage/ (E0-8).
		constexpr const char* kScanObjectKey = "apollo11_etage_descente";

		uint64_t SplitMix64(uint64_t& State)
		{
			uint64_t Z = (State += 0x9E3779B97F4A7C15ull);
			Z = (Z ^ (Z >> 30)) * 0xBF58476D1CE4E5B9ull;
			Z = (Z ^ (Z >> 27)) * 0x94D049BB133111EBull;
			return Z ^ (Z >> 31);
		}

		/** Entier dans [0, N] tiré de l'état. */
		int64_t Draw(uint64_t& State, int64_t N)
		{
			return N <= 0 ? 0 : int64_t(SplitMix64(State) % uint64_t(N + 1));
		}

		int64_t ISqrt(int64_t V)
		{
			if (V <= 0)
				return 0;
			uint64_t X = uint64_t(V);
			uint64_t R = 0;
			uint64_t Bit = uint64_t(1) << 62;
			while (Bit > X)
				Bit >>= 2;
			while (Bit != 0)
			{
				if (X >= R + Bit)
				{
					X -= R + Bit;
					R = (R >> 1) + Bit;
				}
				else
					R >>= 1;
				Bit >>= 2;
			}
			return int64_t(R);
		}

		enum class BotState { Onboarding, Cleaning, ToDepot, AtDepot, Scanning, ToFront, Idle };

		struct Bot
		{
			const BotProfile* Prof = nullptr;
			C::PlayerId Id = 0;
			BotState State = BotState::Onboarding;
			int64_t StateEndMs = 0;
			int64_t OnboardEndMs = 0;
			int64_t PauseOffsetMs = 0;
			C::Permil Eff = 1000;
			C::ToolId Tool = C::ToolId::Toothbrush;
			int64_t FillMm2 = 0;     // surface ramassée depuis le dernier dépôt
			int64_t AccMicro = 0;    // reste < 1 mm², en 1e-6 mm²
			int64_t CleanedMm2 = 0;
			uint32_t TxSeq = 0;
			int64_t WalkMs = 0;
		};

		/** Tout ce qu'il faut pour estimer le débit effectif d'un outil. */
		struct RateContext
		{
			const Balance* Bal = nullptr;
			const WorldParams* World = nullptr;
			int64_t FrontMm = 0;        // distance du dépôt au front
			int64_t WalkMmPerS = 3000;  // marche du bot, avant les bottes
			int64_t DepotMs = 0;        // interaction au dépôt
		};

		/** Vitesse de nettoyage d'un bot : la tête nettoie en pleine largeur jusqu'à
		 *  sa vitesse (head_speed, décision du 15 décembre 2026, option B), et le bot
		 *  ne va pas plus vite que son allure (CleanSpeedMaxMmPerS, 0 : sans limite). */
		int64_t PaceMmPerS(const C::ToolSpec& Spec, int64_t CapMmPerS)
		{
			int64_t Head = int64_t(Spec.HeadSpeedMmPerS);
			return CapMmPerS > 0 ? std::min(Head, CapMmPerS) : Head;
		}

		/** Débit nominal (sans efficacité) d'un outil à l'allure d'un bot. */
		int64_t NominalMm2PerS(const C::ToolSpec& Spec, int64_t CapMmPerS)
		{
			return int64_t(Spec.WidthMm) * PaceMmPerS(Spec, CapMmPerS);
		}

		int64_t CleanRateMm2PerS(const C::ToolSpec& Spec, C::Permil Eff, int64_t CapMmPerS)
		{
			return C::MulPermil(NominalMm2PerS(Spec, CapMmPerS), Eff);
		}

		/** Surface qui remplit la réserve (mm²). */
		int64_t FullMm2(const C::ToolSpec& Spec, int64_t DensityGPerM2)
		{
			return (Spec.ReserveCapacityG * kM2Mm2 + DensityGPerM2 - 1) / DensityGPerM2;
		}

		/** Trajet simple front -> dépôt (ms) : les bottes accélèrent la marche, le
		 *  tuyau de vidage permet de vider de plus loin (améliorations du joueur,
		 *  15 décembre 2026). */
		int64_t OneWayMs(int64_t FrontMm, int64_t WalkMmPerS, const C::PlayerModifiers& P, int64_t ReachMm)
		{
			const int64_t Saved = C::MulPermil(ReachMm, P.DepotReach) - ReachMm;
			const int64_t Dist = std::max<int64_t>(0, FrontMm - Saved);
			return Dist * 1000 / std::max<int64_t>(1, C::MulPermil(WalkMmPerS, P.MoveSpeed));
		}

		/** Efficacité gagnée par les fonctions débloquées (hypothèse du simulateur). */
		C::Permil FeatureEfficiency(uint32_t Features, const WorldParams& W)
		{
			C::Permil F = C::kPermilOne;
			for (const auto& KV : W.FeatureEfficiency)
				if (Features & C::FeatureBit(KV.first))
					F = C::ComposePermil(F, KV.second);
			return F;
		}

		/** Efficacité tenue en nettoyant : celle du bot × les fonctions, au plus 100 %. */
		C::Permil CleaningEfficiency(C::Permil Eff, uint32_t Features, const WorldParams& W)
		{
			return static_cast<C::Permil>(std::min<int64_t>(C::kPermilOne, C::MulPermil(Eff, FeatureEfficiency(Features, W))));
		}

		/** Débit effectif (mm²/s) en comptant les allers-retours au dépôt. */
		int64_t EffectiveRate(const C::ToolSpec& Spec, C::Permil Eff, int64_t CapMmPerS, const RateContext& Ctx, int64_t TransitMs)
		{
			int64_t Clean = CleanRateMm2PerS(Spec, Eff, CapMmPerS);
			if (Clean <= 0)
				return 0;
			int64_t FillMs = FullMm2(Spec, Ctx.Bal->DustDensityGPerM2) * 1000 / Clean;
			return Clean * FillMs / std::max<int64_t>(1, FillMs + TransitMs);
		}

		constexpr int kMachineSlots = 8;

		struct Hypothesis
		{
			bool Unlocked[C::kNumEra0Tools] = {};
			C::ToolModifiers Mods[C::kNumEra0Tools];
			bool Machines[kMachineSlots] = {};  // indice = MachineId
			C::PlayerModifiers Player;          // bottes, saut, tuyau de vidage
			uint32_t Features = 0;              // masque FeatureBit
		};

		Hypothesis CurrentHypothesis(const C::IEconomyAuthority& Eco)
		{
			Hypothesis H;
			for (C::ToolId T : C::kEra0Tools)
			{
				H.Unlocked[int(T) - 1] = Eco.IsToolUnlocked(T);
				H.Mods[int(T) - 1] = Eco.GetToolModifiers(T);
			}
			for (C::MachineId M : C::kAllMachines)
				if (int(M) < kMachineSlots)
					H.Machines[int(M)] = Eco.IsMachineUnlocked(M);
			H.Player = Eco.GetPlayerModifiers();
			for (C::FeatureId F : C::kAllFeatures)
				if (Eco.IsFeatureUnlocked(F))
					H.Features |= C::FeatureBit(F);
			return H;
		}

		/** Débit maximal du pas de tir (mm²/s de sol nettoyé) avec la plus grosse
		 *  fusée de l'hypothèse ; -1 sans vente par fusée. */
		int64_t PadCapMm2PerS(const Hypothesis& H, const Balance& Bal, const SimConfig& Cfg)
		{
			if (!Cfg.bRockets || Bal.DustDensityGPerM2 <= 0)
				return -1;
			const Pan::Launch::RocketDef* Best = nullptr;
			for (const Pan::Launch::RocketDef& R : Cfg.Launch.Rockets)
				if (R.Machine == C::MachineId::None || (int(R.Machine) < kMachineSlots && H.Machines[int(R.Machine)]))
					Best = &R;
			if (!Best)
				return 0;
			return Cfg.Launch.MaxThroughputGPerHour(*Best) * 1000000 / (3600 * Bal.DustDensityGPerM2);
		}

		void ApplyNode(Hypothesis& H, const MatrixNodeBalance& Node)
		{
			for (const C::MatrixEffect& E : Node.Effects)
			{
				if (E.Kind == C::MatrixEffectKind::UnlockTool)
					H.Unlocked[int(E.Tool) - 1] = true;
				else if (E.Kind == C::MatrixEffectKind::ToolModifier)
					H.Mods[int(E.Tool) - 1].Compose(E.Stat, E.Factor);
				else if (E.Kind == C::MatrixEffectKind::UnlockMachine && int(E.Machine) < kMachineSlots)
					H.Machines[int(E.Machine)] = true;
				else if (E.Kind == C::MatrixEffectKind::PlayerModifier)
					H.Player.Compose(E.Player, E.Factor);
				else if (E.Kind == C::MatrixEffectKind::UnlockFeature)
					H.Features |= C::FeatureBit(E.Feature);
			}
		}

		/** Meilleur outil débloqué pour un bot, et son débit effectif. */
		C::ToolId BestTool(const Hypothesis& H, const Balance& Bal, C::Permil Eff, int64_t CapMmPerS, const RateContext& Ctx, int64_t* OutRate)
		{
			C::ToolId Best = C::ToolId::None;
			int64_t BestRate = -1;
			const int64_t TransitMs = 2 * OneWayMs(Ctx.FrontMm, Ctx.WalkMmPerS, H.Player, Ctx.World->DepotReachMm) + Ctx.DepotMs;
			const C::Permil CleanEff = CleaningEfficiency(Eff, H.Features, *Ctx.World);
			for (C::ToolId T : C::kEra0Tools)
			{
				if (!H.Unlocked[int(T) - 1])
					continue;
				int64_t R = EffectiveRate(C::ApplyModifiers(Bal.Tool(T).Base, H.Mods[int(T) - 1]), CleanEff, CapMmPerS, Ctx, TransitMs);
				if (R > BestRate)
				{
					BestRate = R;
					Best = T;
				}
			}
			if (OutRate)
				*OutRate = BestRate;
			return Best;
		}

		/** Débit effectif de l'équipe, plafonné par le pas de tir (CapMm2PerS, -1 : sans plafond). */
		int64_t TeamEffectiveRate(const Hypothesis& H, const Balance& Bal, const std::vector<Bot>& Bots, const RateContext& Ctx, int64_t CapMm2PerS)
		{
			int64_t Sum = 0;
			for (const Bot& B : Bots)
			{
				if (B.Prof->bIdle)
					continue;
				int64_t R = 0;
				BestTool(H, Bal, B.Eff, B.Prof->CleanSpeedMaxMmPerS, Ctx, &R);
				Sum += R;
			}
			return CapMm2PerS >= 0 ? std::min(Sum, CapMm2PerS) : Sum;
		}

		bool Affordable(const C::CurrencyAmounts& Wallet, const C::CurrencyAmounts& Cost)
		{
			for (int Cur = 0; Cur < C::kNumCurrencies; ++Cur)
				if (Wallet.Values[Cur] < Cost.Values[Cur])
					return false;
			return true;
		}

		uint64_t Mix(uint64_t H, int64_t V) { return C::HashU64(H, uint64_t(V)); }

		bool IsRocketNode(const MatrixNodeBalance& N)
		{
			for (const C::MatrixEffect& E : N.Effects)
				if (E.Kind == C::MatrixEffectKind::UnlockMachine && Pan::Launch::IsRocketMachine(E.Machine))
					return true;
			return false;
		}
	}

	bool HasE04Economy()
	{
#ifdef PAN_PROGSIM_WITH_E04
		return true;
#else
		return false;
#endif
	}

	namespace
	{
		/** L'économie d'une partie et la façon dont l'hôte certifie la surface. */
		struct SimEconomy
		{
			std::shared_ptr<void> Owner;
			C::IEconomyAuthority* Eco = nullptr;
			std::function<void(C::AreaCm2, C::GameTimeMs)> Certify;
		};

		SimEconomy MakeEconomy(const Balance& Bal, EconomyBackend Backend)
		{
			SimEconomy Out;
#ifdef PAN_PROGSIM_WITH_E04
			if (Backend == EconomyBackend::E04)
			{
				struct Holder
				{
					Pan::Economy::EconomyCatalog Catalog;
					std::unique_ptr<Pan::Economy::EconomyAuthority> Authority;
				};
				auto H = std::make_shared<Holder>();
				std::vector<std::string> Errors;
				if (!Pan::Economy::LoadCatalogFromJson(Bal.SourceText, H->Catalog, Errors))
				{
					for (const std::string& E : Errors)
						std::fprintf(stderr, "E0-4 refuse l'équilibrage : %s\n", E.c_str());
					std::abort();
				}
				H->Authority = std::make_unique<Pan::Economy::EconomyAuthority>(H->Catalog);
				Pan::Economy::EconomyAuthority* A = H->Authority.get();
				Out.Eco = A;
				Out.Certify = [A](C::AreaCm2 Cm2, C::GameTimeMs T) { A->CertifyCleanedArea(Cm2, T); };
				Out.Owner = H;
				return Out;
			}
#else
			(void)Backend;
#endif
			auto Stub = std::make_shared<EconomyStub>(Bal);
			EconomyStub* S = Stub.get();
			Out.Eco = S;
			Out.Certify = [S](C::AreaCm2 Cm2, C::GameTimeMs T) { S->CertifyCleanedArea(Cm2, T); };
			Out.Owner = Stub;
			return Out;
		}
	}

	// ------------------------------------------------------------------------
	// Configuration
	// ------------------------------------------------------------------------

	const BotProfile* SimConfig::FindProfile(const std::string& Key) const
	{
		for (const BotProfile& P : Profiles)
			if (P.Key == Key)
				return &P;
		return nullptr;
	}

	const Scenario* SimConfig::FindScenario(const std::string& Key) const
	{
		for (const Scenario& S : Scenarios)
			if (S.Key == Key)
				return &S;
		return nullptr;
	}

	bool LoadSimConfig(const std::string& Path, SimConfig& Out, std::string& Error)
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
		Out = SimConfig();
		auto Int = [](const JsonValue& V, int64_t Default) { return V.Kind == JsonValue::Type::Int ? V.Int : Default; };
		const JsonValue& W = Root["monde"];
		Out.World.StepMs = Int(W["pas_ms"], Out.World.StepMs);
		Out.World.MaxMs = Int(W["duree_max_min"], Out.World.MaxMs / kMinuteMs) * kMinuteMs;
		Out.World.FrontStartMm = Int(W["front_depart_mm"], Out.World.FrontStartMm);
		Out.World.DepotInteractionMs = Int(W["interaction_depot_ms"], Out.World.DepotInteractionMs);
		Out.World.ScanDistanceMm = Int(W["distance_scan_mm"], Out.World.ScanDistanceMm);
		Out.World.ScanDurationMs = Int(W["duree_scan_ms"], Out.World.ScanDurationMs);
		Out.World.CertificationPeriodMs = Int(W["periode_certification_ms"], Out.World.CertificationPeriodMs);
		Out.World.EfficiencyJitterPermil = static_cast<C::Permil>(Int(W["alea_efficacite_permil"], Out.World.EfficiencyJitterPermil));
		Out.World.OnboardingJitterMs = Int(W["alea_accueil_ms"], Out.World.OnboardingJitterMs);
		Out.World.Seeds = static_cast<int>(Int(W["graines"], Out.World.Seeds));
		Out.World.DepotReachMm = Int(W["portee_depot_mm"], Out.World.DepotReachMm);
		for (const auto& KV : W["efficacite_fonctions_permil"].Members)
		{
			if (!KV.first.empty() && KV.first[0] == '_')
				continue;
			C::FeatureId Found = C::FeatureId::None;
			for (C::FeatureId F : C::kAllFeatures)
				if (KV.first == C::FeatureKey(F))
					Found = F;
			if (Found == C::FeatureId::None || KV.second.Kind != JsonValue::Type::Int || KV.second.Int < C::kPermilOne)
			{
				Error = Path + " : efficacite_fonctions_permil : « " + KV.first + " » invalide";
				return false;
			}
			Out.World.FeatureEfficiency.emplace_back(Found, static_cast<C::Permil>(KV.second.Int));
		}
		if (Out.World.StepMs <= 0 || Out.World.Seeds <= 0 || Out.World.MaxMs <= 0)
		{
			Error = Path + " : monde invalide";
			return false;
		}

		for (const auto& KV : Root["profils"].Members)
		{
			if (!KV.first.empty() && KV.first[0] == '_')
				continue;
			const JsonValue& P = KV.second;
			BotProfile B;
			B.Key = KV.first;
			B.Label = P["nom"].Str;
			B.OnboardingMs = Int(P["accueil_ms"], 0);
			B.Efficiency = static_cast<C::Permil>(Int(P["efficacite_permil"], 1000));
			B.WalkSpeedMmPerS = Int(P["marche_mm_s"], 3000);
			B.CleanSpeedMaxMmPerS = Int(P["nettoyage_max_mm_s"], 0);
			B.PauseEveryMs = Int(P["pause_toutes_ms"], 0);
			B.PauseMs = Int(P["pause_ms"], 0);
			B.ScanAtMs = Int(P["scan_apres_ms"], -1);
			B.MaxOptionalPermilOfFinal = static_cast<C::Permil>(Int(P["achat_facultatif_max_permil_autolaveuse"], 0));
			B.bIdle = P["attentiste"].Kind == JsonValue::Type::Bool && P["attentiste"].Bool;
			const std::string& Pol = P["achats"].Str;
			if (Pol == "moins_cher") B.Policy = PurchasePolicy::Cheapest;
			else if (Pol == "meilleur_ratio") B.Policy = PurchasePolicy::BestRatio;
			else if (Pol == "prerequis_seulement") B.Policy = PurchasePolicy::RequiredOnly;
			else if (Pol == "aucun") B.Policy = PurchasePolicy::None;
			else
			{
				Error = Path + " : profil " + B.Key + " : politique d'achat inconnue « " + Pol + " »";
				return false;
			}
			if (B.WalkSpeedMmPerS <= 0 || B.CleanSpeedMaxMmPerS < 0 || B.Efficiency <= 0 || (B.PauseEveryMs > 0 && B.PauseMs >= B.PauseEveryMs))
			{
				Error = Path + " : profil " + B.Key + " invalide";
				return false;
			}
			Out.Profiles.push_back(B);
		}

		for (const JsonValue& S : Root["scenarios"].Items)
		{
			Scenario Sc;
			Sc.Key = S["cle"].Str;
			Sc.Label = S["nom"].Str;
			for (const JsonValue& P : S["joueurs"].Items)
			{
				if (!Out.FindProfile(P.Str))
				{
					Error = Path + " : scénario " + Sc.Key + " : profil inconnu " + P.Str;
					return false;
				}
				Sc.Profiles.push_back(P.Str);
			}
			if (Sc.Key.empty() || Sc.Profiles.empty())
			{
				Error = Path + " : scénario sans clé ou sans joueur";
				return false;
			}
			Out.Scenarios.push_back(Sc);
		}
		return true;
	}

	bool LoadLaunchConfig(const std::string& Path, SimConfig& InOut, std::string& Error)
	{
		std::string Text;
		if (!ReadTextFile(Path, Text))
		{
			Error = "impossible de lire " + Path;
			return false;
		}
		Pan::Launch::LaunchBalance L;
		if (!Pan::Launch::ParseLaunchBalance(Text, L, Error))
		{
			Error = Path + " : " + Error;
			return false;
		}
		InOut.Launch = L;
		InOut.bRockets = true;
		return true;
	}

	std::vector<bool> RequiredForFinal(const Balance& Bal)
	{
		std::vector<bool> Req(Bal.Matrix.size(), false);
		std::vector<int> Stack{ Bal.FinalNode() };
		while (!Stack.empty())
		{
			int I = Stack.back();
			Stack.pop_back();
			if (I < 0 || Req[size_t(I)])
				continue;
			Req[size_t(I)] = true;
			for (const std::string& R : Bal.Matrix[size_t(I)].Requires)
				Stack.push_back(Bal.FindNode(R));
		}
		return Req;
	}

	// ------------------------------------------------------------------------
	// Une partie
	// ------------------------------------------------------------------------

	RunResult RunOnce(const Balance& Bal, const SimConfig& Cfg, const std::vector<const BotProfile*>& Players, uint64_t Seed)
	{
		const WorldParams& W = Cfg.World;
		RunResult Res;
		Res.Seed = Seed;
		SimEconomy Economy = MakeEconomy(Bal, Cfg.Economy);
		C::IEconomyAuthority* Eco = Economy.Eco;
		const int FinalIndex = Bal.FinalNode();
		const std::vector<bool> Required = RequiredForFinal(Bal);

		std::vector<Bot> Bots(Players.size());
		int Scanner = -1;
		for (size_t I = 0; I < Players.size(); ++I)
		{
			Bot& B = Bots[I];
			uint64_t Rng = Seed * 0x100000001B3ull + I * 0x9E3779B97F4A7C15ull + 1;
			B.Prof = Players[I];
			B.Id = static_cast<C::PlayerId>(I + 1);
			B.OnboardEndMs = B.Prof->OnboardingMs + Draw(Rng, W.OnboardingJitterMs);
			int64_t J = Draw(Rng, 2 * W.EfficiencyJitterPermil) - W.EfficiencyJitterPermil;
			B.Eff = static_cast<C::Permil>(C::MulPermil(B.Prof->Efficiency, static_cast<C::Permil>(1000 + J)));
			B.PauseOffsetMs = B.Prof->PauseEveryMs > 0 ? Draw(Rng, B.Prof->PauseEveryMs - 1) : 0;
			B.State = B.Prof->bIdle ? BotState::Idle : BotState::Onboarding;
			if (Scanner < 0 && !B.Prof->bIdle && B.Prof->ScanAtMs >= 0)
				Scanner = static_cast<int>(I);
		}
		Res.PlayerCm2.assign(Bots.size(), 0);

		int64_t TeamMm2 = 0;
		int64_t CertifiedMm2 = 0;
		bool bScanned = false;
		bool bFinal = false;
		std::vector<C::MatrixNodeView> Matrix;

		// Hub : silo (dépôt E0-3 en mode silo) et pas de tir (E0-16).
		std::vector<bool> RocketNode(Bal.Matrix.size(), false);
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
			RocketNode[I] = IsRocketNode(Bal.Matrix[I]);
		std::unique_ptr<Pan::Depot::Depot> Silo;
		std::unique_ptr<Pan::Launch::LaunchPad> Pad;
		if (Cfg.bRockets)
		{
			Pan::Depot::DepotConfig Dc;
			Dc.Depot = C::KeyToId("depot_tranquillite");
			Dc.Position = C::Vec3d{ 1737400.0, 0.0, 0.0 };
			Dc.PricePerKg = Bal.RawDustPriceCreditsPerKg;
			Dc.bSellOnUnload = false;
			Silo = std::make_unique<Pan::Depot::Depot>(Dc);
			Pan::Launch::PadConfig Pc;
			Pc.Pad = C::KeyToId("pas_de_tir_tranquillite");
			Pc.Channel = 0;
			Pc.Position = C::Vec3d{ 1737400.0, 15.0, 0.0 };
			Pad = std::make_unique<Pan::Launch::LaunchPad>(Pc, Cfg.Launch);
		}
		auto SiloBacklogged = [&]() {
			// Comme le pas de tir (« silo_engorge ») : au moins BacklogRockets fois
			// la plus grosse fusée débloquée.
			if (!Pad || Cfg.Launch.BacklogRockets <= 0)
				return false;
			const Pan::Launch::RocketDef* R = nullptr;
			for (const Pan::Launch::RocketDef& X : Cfg.Launch.Rockets)
				if (X.Machine == C::MachineId::None || Eco->IsMachineUnlocked(X.Machine))
					R = &X;
			return R && Silo->StockG() >= int64_t(Cfg.Launch.BacklogRockets) * R->PayloadG;
		};
		int64_t LastPaidMs = -1;

		auto FrontDistanceMm = [&]() {
			int64_t Cm2 = TeamMm2 / 100;
			return W.FrontStartMm + 10 * ISqrt(Cm2 * 1000000 / 3141593);
		};
		// Trajet front <-> dépôt : bottes et tuyau de vidage de l'équipe (15 décembre 2026).
		auto WalkMsFor = [&](const Bot& B) { return OneWayMs(FrontDistanceMm(), B.Prof->WalkSpeedMmPerS, Eco->GetPlayerModifiers(), W.DepotReachMm); };
		auto Context = [&](const Bot& B) {
			RateContext Ctx;
			Ctx.Bal = &Bal;
			Ctx.World = &W;
			Ctx.FrontMm = FrontDistanceMm();
			Ctx.WalkMmPerS = B.Prof->WalkSpeedMmPerS;
			Ctx.DepotMs = W.DepotInteractionMs;
			return Ctx;
		};
		uint32_t TeamFeatures = 0;  // fonctions débloquées (mis à jour après chaque achat)
		auto Spec = [&](C::ToolId T) { return C::ApplyModifiers(Bal.Tool(T).Base, Eco->GetToolModifiers(T)); };

		auto Buy = [&](Bot& B, int NodeIndex, int64_t T) {
			C::TxRequest Rq;
			Rq.Id = { B.Id, ++B.TxSeq };
			Rq.Kind = C::TxKind::Purchase;
			Rq.Target = Bal.Matrix[size_t(NodeIndex)].Id;
			Rq.Quantity = 1;
			Rq.TimeMs = T;
			C::TxRecord Rec = Eco->Submit(Rq);
			if (!Rec.IsAccepted())
				return false;
			Res.Unlocks.push_back({ T, NodeIndex, B.Id });
			if (RocketNode[size_t(NodeIndex)])
				Res.RocketUnlocks.push_back({ T, NodeIndex, B.Id });
			if (NodeIndex == FinalIndex)
				bFinal = true;
			for (const C::MatrixEffect& E : Bal.Matrix[size_t(NodeIndex)].Effects)
				if (E.Kind == C::MatrixEffectKind::UnlockFeature)
					TeamFeatures |= C::FeatureBit(E.Feature);
			return true;
		};

		auto Purchases = [&](Bot& B, int64_t T) {
			if (B.Prof->Policy == PurchasePolicy::None)
				return;
			for (int Guard = 0; Guard < 64 && !bFinal; ++Guard)
			{
				Eco->GetMatrix(Matrix);
				C::CurrencyAmounts Wallet = Eco->GetWallet().Balances;
				if (Matrix[size_t(FinalIndex)].State == C::MatrixNodeState::Available && Affordable(Wallet, Matrix[size_t(FinalIndex)].Cost))
				{
					Buy(B, FinalIndex, T);
					return;
				}
				int Pick = -1;
				// Silo engorgé : P.É.N.É.L.O.P.E. invite à acheter la fusée suivante
				// (« silo_engorge », lot E0-16) ; tout bot qui achète l'écoute (Proposition).
				if (SiloBacklogged())
				{
					for (size_t I = 0; I < Matrix.size(); ++I)
						if (RocketNode[I] && Matrix[I].State == C::MatrixNodeState::Available && Affordable(Wallet, Matrix[I].Cost)
							&& (Pick < 0 || Matrix[I].Cost[C::Currency::Credits] < Matrix[size_t(Pick)].Cost[C::Currency::Credits]))
							Pick = int(I);
					if (Pick >= 0 && Buy(B, Pick, T))
						continue;
					Pick = -1;
				}
				if (B.Prof->Policy == PurchasePolicy::BestRatio)
				{
					// Gain de débit d'équipe par Crédit ; on n'achète que ce qui se
					// rembourse avant la fin estimée de l'ère (gain relatif > coût relatif).
					RateContext Ctx = Context(B);
					Hypothesis Now = CurrentHypothesis(*Eco);
					int64_t Base = TeamEffectiveRate(Now, Bal, Bots, Ctx, PadCapMm2PerS(Now, Bal, Cfg));
					int64_t FinalCredits = Matrix[size_t(FinalIndex)].Cost[C::Currency::Credits];
					int64_t Remaining = std::max<int64_t>(1, FinalCredits - Wallet[C::Currency::Credits]);
					int64_t BestNum = 0, BestDen = 1;
					for (size_t I = 0; I < Matrix.size(); ++I)
					{
						if (int(I) == FinalIndex || Matrix[I].State != C::MatrixNodeState::Available)
							continue;
						if (Wallet[C::Currency::Certification] < Matrix[I].Cost[C::Currency::Certification] || Wallet[C::Currency::Heritage] < Matrix[I].Cost[C::Currency::Heritage])
							continue;
						Hypothesis H = Now;
						ApplyNode(H, Bal.Matrix[I]);
						int64_t Gain = TeamEffectiveRate(H, Bal, Bots, Ctx, PadCapMm2PerS(H, Bal, Cfg)) - Base;
						int64_t Cost = std::max<int64_t>(1, Matrix[I].Cost[C::Currency::Credits]);
						bool bUnlocksTool = false;
						for (const C::MatrixEffect& E : Bal.Matrix[I].Effects)
							bUnlocksTool = bUnlocksTool || E.Kind == C::MatrixEffectKind::UnlockTool;
						// Un outil sur le chemin de l'autolaveuse s'achète même sans gain immédiat.
						if (Gain <= 0 && !(bUnlocksTool && Required[I]))
							continue;
						if (Gain > 0 && !Required[I] && Gain * Remaining <= Cost * Base)
							continue; // ne se rembourse pas avant l'autolaveuse
						int64_t Num = std::max<int64_t>(Gain, 1);
						if (Pick < 0 || Num * BestDen > BestNum * Cost)
						{
							Pick = int(I);
							BestNum = Num;
							BestDen = Cost;
						}
					}
					if (Pick >= 0 && !Affordable(Wallet, Matrix[size_t(Pick)].Cost))
						return; // épargne pour le meilleur nœud
				}
				else
				{
					for (size_t I = 0; I < Matrix.size(); ++I)
					{
						if (int(I) == FinalIndex || Matrix[I].State != C::MatrixNodeState::Available || !Affordable(Wallet, Matrix[I].Cost))
							continue;
						if (B.Prof->Policy == PurchasePolicy::RequiredOnly && !Required[I])
							continue;
						if (B.Prof->MaxOptionalPermilOfFinal > 0 && !Required[I]
							&& Matrix[I].Cost[C::Currency::Credits] * C::kPermilOne > int64_t(B.Prof->MaxOptionalPermilOfFinal) * Matrix[size_t(FinalIndex)].Cost[C::Currency::Credits])
							continue; // gros achat facultatif : après l'autolaveuse
						if (Pick < 0 || Matrix[I].Cost[C::Currency::Credits] < Matrix[size_t(Pick)].Cost[C::Currency::Credits])
							Pick = int(I);
					}
				}
				if (Pick < 0 || !Buy(B, Pick, T))
					return;
			}
		};

		// Hub : P.É.N.É.L.O.P.E. annonce chaque livraison ; un joueur dont l'achat
		// voulu vient d'être payé rentre au QG sans attendre d'avoir rempli sa
		// réserve, s'il l'a au moins à moitié remplie (Proposition du lot E0-17).
		auto WantsToBuy = [&](const Bot& B) {
			if (B.Prof->Policy == PurchasePolicy::None || bFinal)
				return false;
			Eco->GetMatrix(Matrix);
			C::CurrencyAmounts Wallet = Eco->GetWallet().Balances;
			for (size_t I = 0; I < Matrix.size(); ++I)
			{
				if (Matrix[I].State != C::MatrixNodeState::Available || !Affordable(Wallet, Matrix[I].Cost))
					continue;
				if (B.Prof->MaxOptionalPermilOfFinal > 0 && int(I) != FinalIndex && !Required[I]
					&& Matrix[I].Cost[C::Currency::Credits] * C::kPermilOne > int64_t(B.Prof->MaxOptionalPermilOfFinal) * Matrix[size_t(FinalIndex)].Cost[C::Currency::Credits])
					continue; // remis à après l'autolaveuse
				if (int(I) == FinalIndex || B.Prof->Policy != PurchasePolicy::RequiredOnly || Required[I])
					return true;
			}
			return false;
		};

		auto Equip = [&](Bot& B) {
			Hypothesis H = CurrentHypothesis(*Eco);
			C::ToolId T = BestTool(H, Bal, B.Eff, B.Prof->CleanSpeedMaxMmPerS, Context(B), nullptr);
			if (T != C::ToolId::None)
				B.Tool = T;
		};

		int64_t T = 0;
		int64_t NextSample = 0;
		std::vector<int64_t> History; // surface d'équipe par minute
		for (; T <= W.MaxMs && !bFinal; T += W.StepMs)
		{
			if (T >= NextSample)
			{
				Sample S;
				S.TimeMs = T;
				S.TeamCm2 = TeamMm2 / 100;
				C::WalletView Wv = Eco->GetWallet();
				S.Credits = Wv.Balances[C::Currency::Credits];
				S.Certification = Wv.Balances[C::Currency::Certification];
				for (const Bot& B : Bots)
					if (!B.Prof->bIdle && B.State != BotState::Onboarding)
						S.NominalTeamMm2PerS += NominalMm2PerS(Spec(B.Tool), B.Prof->CleanSpeedMaxMmPerS);
				S.FrontDistanceMm = FrontDistanceMm();
				S.SiloG = Silo ? Silo->StockG() : 0;
				Res.Samples.push_back(S);
				History.push_back(TeamMm2);
				NextSample += kMinuteMs;
			}
			if (W.CertificationPeriodMs > 0 && T % W.CertificationPeriodMs == 0 && TeamMm2 / 100 > CertifiedMm2 / 100)
			{
				Economy.Certify(TeamMm2 / 100 - CertifiedMm2 / 100, T);
				CertifiedMm2 = (TeamMm2 / 100) * 100;
			}
			if (Pad)
			{
				const int64_t Before = Eco->GetWallet().Balances[C::Currency::Credits];
				Pad->Tick(T, *Silo, *Eco, nullptr);
				if (Eco->GetWallet().Balances[C::Currency::Credits] > Before)
				{
					if (Res.FirstPaidMs < 0)
						Res.FirstPaidMs = T;
					else
						Res.MaxPayGapMs = std::max(Res.MaxPayGapMs, T - LastPaidMs);
					LastPaidMs = T;
					for (Bot& B : Bots)
						if (B.State == BotState::Cleaning && 2 * B.FillMm2 >= FullMm2(Spec(B.Tool), Bal.DustDensityGPerM2) && WantsToBuy(B))
						{
							B.State = BotState::ToDepot;
							B.StateEndMs = T + WalkMsFor(B);
							B.AccMicro = 0;
						}
				}
				Res.MaxSiloG = std::max<int64_t>(Res.MaxSiloG, Silo->StockG());
				if (SiloBacklogged())
					Res.BacklogMs += W.StepMs;
			}

			for (Bot& B : Bots)
			{
				if (bFinal)
					break;
				switch (B.State)
				{
				case BotState::Idle:
					break;
				case BotState::Onboarding:
					if (T >= B.OnboardEndMs)
						B.State = BotState::Cleaning;
					break;
				case BotState::Cleaning:
				{
					Res.ActiveMs += W.StepMs;
					if (B.Prof->PauseEveryMs > 0 && (T + B.PauseOffsetMs) % B.Prof->PauseEveryMs < B.Prof->PauseMs)
						break; // flânerie
					C::ToolSpec S = Spec(B.Tool);
					int64_t Full = FullMm2(S, Bal.DustDensityGPerM2);
					B.AccMicro += NominalMm2PerS(S, B.Prof->CleanSpeedMaxMmPerS) * int64_t(CleaningEfficiency(B.Eff, TeamFeatures, W)) * W.StepMs;
					int64_t Add = std::min(B.AccMicro / kM2Mm2, Full - B.FillMm2);
					B.AccMicro %= kM2Mm2;
					if (Add > 0)
					{
						B.FillMm2 += Add;
						B.CleanedMm2 += Add;
						TeamMm2 += Add;
						if (Res.FirstM2Ms < 0 && TeamMm2 >= kM2Mm2)
							Res.FirstM2Ms = T;
						if (Res.ParkingMs < 0 && TeamMm2 >= kParkingMm2)
							Res.ParkingMs = T;
					}
					if (B.FillMm2 >= Full)
					{
						B.State = BotState::ToDepot;
						B.StateEndMs = T + WalkMsFor(B);
						B.AccMicro = 0;
					}
					break;
				}
				case BotState::ToDepot:
				case BotState::ToFront:
					Res.ActiveMs += W.StepMs;
					B.WalkMs += W.StepMs;
					if (T >= B.StateEndMs)
					{
						if (B.State == BotState::ToFront)
							B.State = BotState::Cleaning;
						else
						{
							B.State = BotState::AtDepot;
							B.StateEndMs = T + W.DepotInteractionMs;
						}
					}
					break;
				case BotState::AtDepot:
					Res.ActiveMs += W.StepMs;
					if (T >= B.StateEndMs)
					{
						int64_t Grams = B.FillMm2 * Bal.DustDensityGPerM2 / kM2Mm2;
						if (Grams > 0 && Silo)
						{
							// Hub : la réserve va au silo, la fusée vendra (lot E0-16).
							Pan::CleaningTools::Reserve R;
							R.SetCapacity(Grams);
							R.Add(Grams);
							Pan::Depot::UnloadRequest Rq{ C::CommandId{ B.Id, ++B.TxSeq }, Silo->Config().Depot, T };
							Silo->Unload(Rq, Silo->Config().Position, R, *Eco, nullptr);
							if (Res.FirstDepositMs < 0)
								Res.FirstDepositMs = T;
						}
						else if (Grams > 0)
						{
							C::TxRequest Rq;
							Rq.Id = { B.Id, ++B.TxSeq };
							Rq.Kind = C::TxKind::Sale;
							Rq.Target = uint32_t(C::ProductId::RawDust);
							Rq.Quantity = Grams;
							Rq.TimeMs = T;
							C::TxRecord Rec = Eco->Submit(Rq);
							Res.CreditsEarned += Rec.Delta[C::Currency::Credits];
						}
						B.FillMm2 = 0;
						Purchases(B, T);
						Equip(B);
						if (!bScanned && Scanner == int(&B - Bots.data()) && T >= B.Prof->ScanAtMs)
						{
							B.State = BotState::Scanning;
							B.StateEndMs = T + 2 * W.ScanDistanceMm * 1000 / C::MulPermil(B.Prof->WalkSpeedMmPerS, Eco->GetPlayerModifiers().MoveSpeed) + W.ScanDurationMs;
						}
						else
						{
							B.State = BotState::ToFront;
							B.StateEndMs = T + WalkMsFor(B);
						}
					}
					break;
				case BotState::Scanning:
					Res.ActiveMs += W.StepMs;
					if (T >= B.StateEndMs)
					{
						C::TxRequest Rq;
						Rq.Id = { B.Id, ++B.TxSeq };
						Rq.Kind = C::TxKind::Scan;
						Rq.Target = C::KeyToId(kScanObjectKey);
						Rq.Quantity = 1;
						Rq.TimeMs = T;
						Eco->Submit(Rq);
						bScanned = true;
						// Retour au dépôt compris dans le scan : on y achète ce que le Dossier débloque.
						Purchases(B, T);
						Equip(B);
						B.State = BotState::ToFront;
						B.StateEndMs = T + WalkMsFor(B);
					}
					break;
				}
			}
		}
		Res.EndMs = bFinal ? T : W.MaxMs;
		if (Pad)
		{
			const Pan::Launch::PadSnapshot Snap = Pad->Save();
			Res.RocketsLaunched = Snap.FlightsLaunched;
			Res.CreditsEarned = Snap.CreditsEarned;
			Res.SiloAtEndG = Silo->StockG() + Snap.LoadedG;
			for (const Pan::Launch::Flight& F : Snap.InFlight)
				Res.SiloAtEndG += F.PayloadG;
		}
		if (bFinal)
			Res.FinalMs = T;

		// Débits en fin de partie.
		for (const Bot& B : Bots)
			if (!B.Prof->bIdle)
				Res.NominalTeamMm2PerSAtEnd += NominalMm2PerS(Spec(B.Tool), B.Prof->CleanSpeedMaxMmPerS);
		{
			size_t N = History.size();
			int64_t Back = N > 10 ? History[N - 11] : 0;
			int64_t Span = N > 10 ? 10 * kMinuteMs + (Res.EndMs - int64_t(N - 1) * kMinuteMs) : std::max<int64_t>(1, Res.EndMs);
			Res.EffectiveTeamMm2PerSLast10Min = (TeamMm2 - Back) * 1000 / std::max<int64_t>(1, Span);
		}

		// Plus long intervalle sans déblocage : du début au premier achat, entre
		// achats, et du dernier achat à la fin (ou à la limite de durée).
		int64_t Prev = 0;
		for (const UnlockEvent& U : Res.Unlocks)
		{
			if (U.TimeMs - Prev > Res.MaxGapMs)
			{
				Res.MaxGapMs = U.TimeMs - Prev;
				Res.MaxGapStartMs = Prev;
			}
			Prev = U.TimeMs;
		}
		if (!bFinal && Res.EndMs - Prev > Res.MaxGapMs)
		{
			Res.MaxGapMs = Res.EndMs - Prev;
			Res.MaxGapStartMs = Prev;
		}

		Res.TeamCm2 = TeamMm2 / 100;
		for (size_t I = 0; I < Bots.size(); ++I)
		{
			Res.PlayerCm2[I] = Bots[I].CleanedMm2 / 100;
			Res.WalkMs += Bots[I].WalkMs;
		}

		uint64_t H = C::kFnvOffset;
		H = Mix(H, int64_t(Seed));
		for (const UnlockEvent& U : Res.Unlocks)
		{
			H = Mix(H, U.TimeMs);
			H = Mix(H, U.NodeIndex);
			H = Mix(H, U.Buyer);
		}
		for (int64_t P : Res.PlayerCm2)
			H = Mix(H, P);
		H = Mix(H, Res.FirstM2Ms);
		H = Mix(H, Res.ParkingMs);
		H = Mix(H, Res.FinalMs);
		// Comportement seulement (pas StateHash, propre à chaque économie) : le
		// bouchon et le cœur de E0-4 doivent donner la même empreinte.
		H = Mix(H, Res.CreditsEarned);
		H = Mix(H, Res.FirstPaidMs);
		H = Mix(H, Res.RocketsLaunched);
		H = Mix(H, Res.MaxSiloG);
		H = Mix(H, Res.BacklogMs);
		H = Mix(H, Res.SiloAtEndG);
		{
			C::WalletView Wv = Eco->GetWallet();
			for (int Cur = 0; Cur < C::kNumCurrencies; ++Cur)
				H = Mix(H, Wv.Balances.Values[Cur]);
			H = Mix(H, int64_t(Wv.LedgerSize));
		}
		Res.Hash = H;
		return Res;
	}

	// ------------------------------------------------------------------------
	// Étude : tous les scénarios, puis les critères
	// ------------------------------------------------------------------------

	Stat ComputeStat(const std::vector<int64_t>& Values)
	{
		Stat S;
		if (Values.empty())
		{
			S.bAllReached = false;
			return S;
		}
		std::vector<int64_t> V = Values;
		for (int64_t X : V)
			S.bAllReached = S.bAllReached && X >= 0;
		std::sort(V.begin(), V.end());
		S.Min = V.front();
		S.Max = V.back();
		S.Median = V[(V.size() - 1) / 2];
		return S;
	}

	std::string FormatMinutes(int64_t Ms)
	{
		if (Ms < 0)
			return "jamais";
		int64_t S = Ms / 1000;
		char Buf[32];
		if (S >= 3600)
			std::snprintf(Buf, sizeof(Buf), "%lldh%02lld", static_cast<long long>(S / 3600), static_cast<long long>((S % 3600) / 60));
		else
			std::snprintf(Buf, sizeof(Buf), "%lld min %02lld s", static_cast<long long>(S / 60), static_cast<long long>(S % 60));
		return Buf;
	}

	bool Study::AllOk() const
	{
		for (const Criterion& C : Criteria)
			if (!C.bOk)
				return false;
		return true;
	}

	const ScenarioResult* Study::Find(const std::string& Key) const
	{
		for (const ScenarioResult& S : Scenarios)
			if (S.Scen->Key == Key)
				return &S;
		return nullptr;
	}

	namespace
	{
		template <typename F>
		Stat StatOf(const ScenarioResult& S, F Get)
		{
			std::vector<int64_t> V;
			for (const RunResult& R : S.Runs)
				V.push_back(Get(R));
			return ComputeStat(V);
		}

		std::string Range(const Stat& S)
		{
			if (!S.bAllReached)
				return "pas atteint par toutes les parties (médiane " + FormatMinutes(S.Median) + ")";
			return FormatMinutes(S.Min) + " à " + FormatMinutes(S.Max) + " (médiane " + FormatMinutes(S.Median) + ")";
		}

		void Window(Study& St, const std::string& ScenKey, const std::string& What, int64_t (*Get)(const RunResult&), int64_t LoMin, int64_t HiMin, const std::string& Source)
		{
			Criterion C;
			const ScenarioResult* S = St.Find(ScenKey);
			C.Label = What + ", " + (S ? S->Scen->Label : ScenKey);
			C.Threshold = "entre " + std::to_string(LoMin) + " et " + std::to_string(HiMin) + " min (" + Source + ")";
			if (!S)
			{
				C.Measured = "scénario absent";
				St.Criteria.push_back(C);
				return;
			}
			Stat X = StatOf(*S, Get);
			C.Measured = Range(X);
			C.bOk = X.bAllReached && X.Min >= LoMin * kMinuteMs && X.Max <= HiMin * kMinuteMs;
			St.Criteria.push_back(C);
		}
	}

	Study RunStudy(const Balance& Bal, const SimConfig& Cfg)
	{
		Study St;
		uint64_t H = C::kFnvOffset;
		for (const Scenario& Sc : Cfg.Scenarios)
		{
			ScenarioResult SR;
			SR.Scen = &Sc;
			std::vector<const BotProfile*> Players;
			for (const std::string& P : Sc.Profiles)
				Players.push_back(Cfg.FindProfile(P));
			for (int Seed = 1; Seed <= Cfg.World.Seeds; ++Seed)
			{
				SR.Runs.push_back(RunOnce(Bal, Cfg, Players, uint64_t(Seed)));
				H = C::HashU64(H, SR.Runs.back().Hash);
			}
			St.Scenarios.push_back(SR);
		}
		St.Hash = H;

		// Critères du lot E0-5 (découpage de la slice), 4 joueurs.
		auto First = [](const RunResult& R) { return R.FirstM2Ms; };
		auto Parking = [](const RunResult& R) { return R.ParkingMs; };
		auto Final = [](const RunResult& R) { return R.FinalMs; };
		// Seuils revus le 15 décembre 2026 (ère 0 raccourcie : ~1 h pour une équipe
		// appliquée, décidé par Adrien) : outils pleine largeur à la marche, brosse en un passage.
		Window(St, "appliques_4", "Premier m²", First, 1, 5, "GDD §3.5 : 5 min au plus ; plus tôt depuis le 15 décembre");
		Window(St, "appliques_4", "Parking de 10³ m²", Parking, 8, 20, "Proposition du 15 décembre ; GDD §3.5 : 1 h, à recaler");
		Window(St, "appliques_4", "Autolaveuse achetée", Final, 55, 65, "cible ~1 h décidée le 15 décembre, ± 5 min");
		for (const char* Key : { "flaneurs_4", "optimiseurs_4", "mixte_4" })
			Window(St, Key, "Autolaveuse achetée", Final, 40, 180, "GDD §8.2 : 1 à 3 h ; plancher à 40 min, cible de 1 h décidée le 15 décembre");

		for (const char* Key : { "appliques_4", "flaneurs_4", "optimiseurs_4", "mixte_4" })
		{
			Criterion C;
			const ScenarioResult* S = St.Find(Key);
			C.Label = std::string("Plus long intervalle sans déblocage, ") + (S ? S->Scen->Label : Key);
			C.Threshold = "45 min au plus (GDD §3.5, règle 1)";
			if (S)
			{
				Stat X = StatOf(*S, [](const RunResult& R) { return R.MaxGapMs; });
				C.Measured = "au pire " + FormatMinutes(X.Max) + " (médiane " + FormatMinutes(X.Median) + ")";
				C.bOk = X.Max <= 45 * kMinuteMs;
			}
			else
				C.Measured = "scénario absent";
			St.Criteria.push_back(C);
		}

		// Hub (lot E0-17) : le joueur seul est payé vite malgré la fusée (plan du
		// hub, réponse n° 4 : « payé environ 5 minutes après son arrivée »).
		if (Cfg.bRockets)
		{
			Criterion C;
			const ScenarioResult* S = St.Find("appliques_1");
			C.Label = "Premiers Crédits du joueur seul (1 appliqué, vente par fusée)";
			C.Threshold = "6 min au plus (plan du hub, réponse n° 4 : environ 5 min)";
			if (S)
			{
				Stat X = StatOf(*S, [](const RunResult& R) { return R.FirstPaidMs; });
				C.Measured = Range(X);
				C.bOk = X.bAllReached && X.Max <= 6 * kMinuteMs;
			}
			else
				C.Measured = "scénario absent";
			St.Criteria.push_back(C);
		}

		// Règle 5 : attendre n'est jamais la meilleure stratégie.
		{
			Criterion C;
			C.Label = "Un bot qui attend progresse moins que tout bot actif (3 appliqués + 1 attentiste)";
			C.Threshold = "m² de l'attentiste < m² de chaque actif, toutes graines (GDD §3.5, règle 5)";
			const ScenarioResult* S = St.Find("attentiste");
			if (S)
			{
				bool Ok = true;
				int64_t MinActive = -1, MaxIdle = 0;
				for (const RunResult& R : S->Runs)
					for (size_t I = 0; I < R.PlayerCm2.size(); ++I)
					{
						bool bIdle = Cfg.FindProfile(S->Scen->Profiles[I])->bIdle;
						if (bIdle)
							MaxIdle = std::max(MaxIdle, R.PlayerCm2[I]);
						else
							MinActive = MinActive < 0 ? R.PlayerCm2[I] : std::min(MinActive, R.PlayerCm2[I]);
					}
				Ok = MinActive > MaxIdle;
				C.Measured = "attentiste " + std::to_string(MaxIdle / 10000) + " m², actif le moins avancé " + std::to_string(MinActive / 10000) + " m²";
				C.bOk = Ok;
			}
			St.Criteria.push_back(C);
		}
		{
			Criterion C;
			C.Label = "Les améliorations facultatives se remboursent (appliqués contre économes)";
			// Depuis le hub (lot E0-17), la vente par fusée rend chaque partie plus
			// irrégulière (vidages en vagues, paiement à l'arrivée) : on compare les
			// médianes, et on rapporte le nombre de graines où les appliqués gagnent.
			C.Threshold = "autolaveuse plus tôt, en médiane, en achetant tout que les seuls prérequis (Proposition, règle 5 ; par graine avant le hub)";
			const ScenarioResult* A = St.Find("appliques_4");
			const ScenarioResult* E = St.Find("economes_4");
			if (A && E && A->Runs.size() == E->Runs.size())
			{
				int Wins = 0;
				for (size_t I = 0; I < A->Runs.size(); ++I)
				{
					int64_t Fa = A->Runs[I].FinalMs, Fe = E->Runs[I].FinalMs < 0 ? Cfg.World.MaxMs : E->Runs[I].FinalMs;
					Wins += (Fa >= 0 && Fa < Fe) ? 1 : 0;
				}
				Stat Sa = StatOf(*A, Final);
				Stat Se = StatOf(*E, Final);
				C.Measured = "appliqués " + FormatMinutes(Sa.Median) + ", économes " + FormatMinutes(Se.Median) + " (médianes) ; appliqués devant à "
					+ std::to_string(Wins) + " graines sur " + std::to_string(A->Runs.size());
				C.bOk = Sa.bAllReached && Sa.Median < Se.Median;
			}
			St.Criteria.push_back(C);
		}
		return St;
	}
}
