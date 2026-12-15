// Pansélinos - Écrans du hall du QG (lot E0-20)
// Mise en forme du mur d'équipement et de l'écran de l'Indice d'Albédo Corporate.
#include "UI/PanHubScreens.h"

#include "Map/PanMapText.h"

#include <algorithm>
#include <tuple>

namespace Pan::Visor
{
	namespace
	{
		uint64_t MixHash(uint64_t H, uint64_t V)
		{
			for (int I = 0; I < 8; ++I)
			{
				H ^= (V >> (8 * I)) & 0xFFu;
				H *= 1099511628211ull;
			}
			return H;
		}

		/** Clé d'une machine par valeur (les fusées arrivent avec les contrats v1.1, PR 24). */
		const char* MachineKeyByValue(Ct::MachineId Machine)
		{
			switch (static_cast<uint16_t>(Machine))
			{
			case 1: return "autolaveuse";
			case 2: return "fusee_navette_cargo";
			case 3: return "fusee_cargo";
			case 4: return "fusee_gros_porteur";
			default: return "";
			}
		}

		bool IsRocketValue(Ct::MachineId Machine)
		{
			const uint16_t V = static_cast<uint16_t>(Machine);
			return V >= 2 && V <= 4;
		}

		const Ct::MatrixNodeView* FindNode(const std::vector<Ct::MatrixNodeView>& Matrix, Ct::MatrixNodeId Id)
		{
			for (const Ct::MatrixNodeView& N : Matrix)
			{
				if (N.Node == Id) return &N;
			}
			return nullptr;
		}

		WallItemState StateOf(const Ct::MatrixNodeView& N, const Ct::WalletView& Wallet)
		{
			switch (N.State)
			{
			case Ct::MatrixNodeState::Purchased: return WallItemState::Owned;
			case Ct::MatrixNodeState::Available: return IsZero(Missing(N.Cost, Wallet)) ? WallItemState::Affordable : WallItemState::Available;
			default: return WallItemState::Locked;
			}
		}

		void StatusOf(const Ct::MatrixNodeView& N, WallItemState State, const WallInputs& In, const UiStrings& Strings,
			VisorText& OutStatus, Tone& OutTone)
		{
			switch (State)
			{
			case WallItemState::Provided:
				OutStatus = Ui("mur.fourni");
				OutTone = Tone::Good;
				break;
			case WallItemState::Owned:
				OutStatus = Ui("mur.acquis");
				OutTone = Tone::Good;
				break;
			case WallItemState::Affordable:
				OutStatus = Ui("mur.disponible");
				OutTone = Tone::Good;
				break;
			case WallItemState::Available:
				OutStatus = Ui("matrice.manque", { CostText(Missing(N.Cost, In.Wallet)) });
				OutTone = Tone::Warning;
				break;
			case WallItemState::Locked:
			{
				std::vector<VisorText> Needs;
				for (Ct::MatrixNodeId Req : N.Requires)
				{
					const Ct::MatrixNodeView* R = FindNode(In.Matrix, Req);
					if (R && R->State != Ct::MatrixNodeState::Purchased) Needs.push_back(NodeName(*R, Strings));
				}
				VisorText List;
				for (size_t I = 0; I < Needs.size(); ++I) List = I == 0 ? Needs[0] : Ui("fmt.liste", { List, Needs[I] });
				OutStatus = Ui("matrice.verrouille", { List });
				OutTone = Tone::Dim;
				break;
			}
			}
		}

		int64_t CreditsOf(const Ct::MatrixNodeView& N) { return N.Cost.Values[0]; }
	}

	WallFrame BuildEquipmentWall(const WallInputs& In, const UiStrings& Strings)
	{
		WallFrame W;
		W.Title = Ui("mur.titre");
		W.Subtitle = Ui("mur.sous_titre");
		W.GroupTitles[0] = Ui("mur.outils");
		W.GroupTitles[1] = Ui("mur.machines");
		W.GroupTitles[2] = Ui("mur.fusees");
		W.GroupTitles[3] = Ui("mur.equipement");
		W.Footer = Ui("mur.pied", { In.Keys.Interact, In.Keys.Visor });
		{
			std::vector<VisorText> Parts{ AmountText(Ct::Currency::Credits, In.Wallet.Balances[Ct::Currency::Credits]) };
			if (In.Wallet.Balances[Ct::Currency::Certification] != 0)
				Parts.push_back(AmountText(Ct::Currency::Certification, In.Wallet.Balances[Ct::Currency::Certification]));
			if (In.Wallet.Balances[Ct::Currency::Heritage] != 0)
				Parts.push_back(AmountText(Ct::Currency::Heritage, In.Wallet.Balances[Ct::Currency::Heritage]));
			VisorText Joined = Parts[0];
			for (size_t I = 1; I < Parts.size(); ++I) Joined = Ui("fmt.point", { Joined, Parts[I] });
			W.Balance = Ui("matrice.solde", { Joined });
		}

		// Ce qui est fourni au départ : la brosse à dents (GDD §1.1) et la fusée Colis (E0-16).
		if (In.StartingTool != Ct::ToolId::None)
		{
			WallItem Item;
			Item.Group = WallGroup::Tools;
			const char* Key = Ct::ToolKey(In.StartingTool);
			Item.Key = Key ? Key : "";
			Item.Name = ToolName(In.StartingTool);
			Item.State = WallItemState::Provided;
			Item.bSilhouette = false;
			Item.Status = Ui("mur.fourni");
			Item.StatusTone = Tone::Good;
			W.Items.push_back(std::move(Item));
		}
		if (!In.StartingRocketKey.empty())
		{
			WallItem Item;
			Item.Group = WallGroup::Rockets;
			Item.Key = In.StartingRocketKey;
			Item.Name = RocketName(In.StartingRocketKey);
			Item.State = WallItemState::Provided;
			Item.bSilhouette = false;
			Item.bInService = In.ServiceRocketKey == In.StartingRocketKey;
			Item.Status = Ui(Item.bInService ? "mur.en_service" : "mur.fourni");
			Item.StatusTone = Tone::Good;
			W.Items.push_back(std::move(Item));
		}

		// Nœuds qui débloquent un outil ou une machine : un crochet chacun.
		std::vector<const Ct::MatrixNodeView*> Unlocks;
		std::vector<const Ct::MatrixNodeView*> Mods;
		for (const Ct::MatrixNodeView& N : In.Matrix)
		{
			if (N.Effects.empty()) continue;
			if (N.Effects[0].Kind == Ct::MatrixEffectKind::ToolModifier && !IsGearNode(N)) Mods.push_back(&N);
			else Unlocks.push_back(&N);
		}
		auto GroupOfNode = [](const Ct::MatrixNodeView& N)
		{
			const Ct::MatrixEffect& E = N.Effects[0];
			if (IsGearNode(N)) return WallGroup::Gear;
			if (E.Kind == Ct::MatrixEffectKind::UnlockTool) return WallGroup::Tools;
			return IsRocketValue(E.Machine) ? WallGroup::Rockets : WallGroup::Machines;
		};
		std::stable_sort(Unlocks.begin(), Unlocks.end(), [&](const Ct::MatrixNodeView* A, const Ct::MatrixNodeView* B)
		{
			return std::make_tuple(static_cast<int>(GroupOfNode(*A)), CreditsOf(*A), A->Key)
				< std::make_tuple(static_cast<int>(GroupOfNode(*B)), CreditsOf(*B), B->Key);
		});
		std::stable_sort(Mods.begin(), Mods.end(), [](const Ct::MatrixNodeView* A, const Ct::MatrixNodeView* B)
		{
			return std::make_tuple(CreditsOf(*A), A->Key) < std::make_tuple(CreditsOf(*B), B->Key);
		});

		for (const Ct::MatrixNodeView* N : Unlocks)
		{
			const Ct::MatrixEffect& E = N->Effects[0];
			WallItem Item;
			Item.Node = N->Node;
			Item.Group = GroupOfNode(*N);
			if (Item.Group == WallGroup::Gear)
			{
				Item.Key = N->Key;  // silhouette de l'équipement : la clé du nœud
			}
			else if (E.Kind == Ct::MatrixEffectKind::UnlockTool)
			{
				const char* Key = Ct::ToolKey(E.Tool);
				Item.Key = Key ? Key : "";
			}
			else
			{
				Item.Key = MachineKeyByValue(E.Machine);
			}
			Item.Name = NodeName(*N, Strings);
			Item.State = StateOf(*N, In.Wallet);
			Item.bSilhouette = Item.State != WallItemState::Owned;
			Item.bHighlighted = In.Highlight != 0 && N->Node == In.Highlight;
			Item.bInService = Item.Group == WallGroup::Rockets && !In.ServiceRocketKey.empty() && Item.Key == In.ServiceRocketKey;
			if (Item.bSilhouette) Item.Price = CostText(N->Cost);
			StatusOf(*N, Item.State, In, Strings, Item.Status, Item.StatusTone);
			if (Item.bInService) Item.Status = Ui("mur.en_service");
			W.Items.push_back(std::move(Item));
		}

		// Améliorations : sous leur outil, une fois l'outil à l'équipe (Proposition :
		// le mur reste lisible, les silhouettes ne portent que leur prix).
		for (const Ct::MatrixNodeView* N : Mods)
		{
			const Ct::ToolId Tool = N->Effects[0].Tool;
			const char* ToolKeyText = Ct::ToolKey(Tool);
			if (!ToolKeyText) continue;
			for (WallItem& Item : W.Items)
			{
				if (Item.Group != WallGroup::Tools || Item.Key != ToolKeyText || Item.bSilhouette) continue;
				WallUpgrade U;
				U.Node = N->Node;
				U.Name = NodeName(*N, Strings);
				U.State = StateOf(*N, In.Wallet);
				if (U.State != WallItemState::Owned) U.Cost = CostText(N->Cost);
				U.bHighlighted = In.Highlight != 0 && N->Node == In.Highlight;
				StatusOf(*N, U.State, In, Strings, U.Status, U.StatusTone);
				Item.Upgrades.push_back(std::move(U));
				break;
			}
		}

		uint64_t Sig = 1469598103934665603ull;
		for (const WallItem& Item : W.Items)
		{
			Sig = MixHash(Sig, (static_cast<uint64_t>(Item.Node) << 16) | (static_cast<uint64_t>(Item.State) << 8)
				| (Item.bHighlighted ? 1u : 0u) | (Item.bInService ? 2u : 0u));
			for (const WallUpgrade& U : Item.Upgrades)
				Sig = MixHash(Sig, (static_cast<uint64_t>(U.Node) << 16) | (static_cast<uint64_t>(U.State) << 8) | (U.bHighlighted ? 1u : 0u));
		}
		W.Signature = Sig;
		return W;
	}

	// ------------------------------------------------------------------------
	// Écran de l'Indice
	// ------------------------------------------------------------------------

	IndexBoard::IndexBoard(const UiStrings& InStrings) : Table(InStrings), Meter(Settings.RateWindowMs) {}

	const IndexFrame& IndexBoard::Update(const IndexInputs& In)
	{
		// « Mois » d'entreprise : le collaborateur du mois est celui qui a le plus
		// nettoyé pendant le mois écoulé (égalité : le plus petit identifiant).
		auto BaselineOf = [this](Ct::PlayerId P) -> Baseline*
		{
			for (Baseline& B : Baselines)
			{
				if (B.Player == P) return &B;
			}
			return nullptr;
		};
		if (!bStarted)
		{
			bStarted = true;
			MonthStartMs = In.NowMs;
		}
		const Ct::GameTimeMs Month = Settings.MonthMs > 0 ? Settings.MonthMs : 1;
		while (In.NowMs - MonthStartMs >= Month)
		{
			Ct::PlayerId Best = Ct::kNoPlayer;
			Ct::AreaCm2 BestGain = 0;
			const VisorText* BestName = nullptr;
			for (const PlayerScore& P : In.Players)
			{
				const Baseline* B = BaselineOf(P.Player);
				if (!B) continue;
				const Ct::AreaCm2 Gain = P.CleanedCm2 - B->Cm2;
				if (Gain > BestGain || (Gain == BestGain && Gain > 0 && P.Player < Best))
				{
					Best = P.Player;
					BestGain = Gain;
					BestName = &P.Name;
				}
			}
			if (Best != Ct::kNoPlayer && BestName)
			{
				Winner = Best;
				WinnerCm2 = BestGain;
				WinnerName = *BestName;
			}
			++MonthIndex;
			MonthStartMs += Month;
			for (const PlayerScore& P : In.Players)
			{
				if (Baseline* B = BaselineOf(P.Player)) B->Cm2 = P.CleanedCm2;
			}
		}
		// Un joueur qui arrive compte à partir de son arrivée (sa surface sauvegardée ne compte pas pour ce mois).
		for (const PlayerScore& P : In.Players)
		{
			if (!BaselineOf(P.Player)) Baselines.push_back({ P.Player, P.CleanedCm2 });
		}

		IndexFrame F;
		F.Title = Ui("indice.titre");
		F.Area = AreaText(In.TeamCleanedCm2);
		F.MoonShare = Ui("equipe.lune", { MoonShareText(In.TeamCleanedCm2) });
		{
			const Ct::AreaCm2 Team = std::min(std::max<Ct::AreaCm2>(In.TeamCleanedCm2, 0), Pan::Map::kMoonAreaCm2);
			const Ct::AreaCm2 RestCm2 = Pan::Map::kMoonAreaCm2 - Team;
			// Arrondi vers le haut : il ne reste jamais moins que ce qui reste.
			const int64_t RestM2 = (RestCm2 + Ct::kCm2PerM2 - 1) / Ct::kCm2PerM2;
			F.Remaining = Ui("indice.reste", { Ui("fmt.m2", { Num(RestM2, 0) }) });
		}
		Meter.Sample(In.NowMs, In.TeamCleanedCm2);
		F.Rate = Ui("indice.debit", { RateText(Meter.RateMm2PerS()) });

		if (In.Objective.bValid)
		{
			F.ObjectiveLabel = Ui("indice.contrat");
			F.ObjectiveTitle = FromTable(TextTable::Narrative, In.Objective.View.TitleKey);
			const Ct::ObjectiveView& V = In.Objective.View;
			if (V.Target > 0 && (In.Objective.Unit == ObjectiveUnit::Area || V.Target > 1))
			{
				const int64_t P = std::min(std::max<int64_t>(V.Progress, 0), V.Target);
				F.ObjectiveProgress = In.Objective.Unit == ObjectiveUnit::Area
					? Ui("objectif.progression", { AreaText(P), AreaText(V.Target) })
					: Ui("objectif.progression", { Num(P, 0), Num(V.Target, 0) });
				F.ObjectivePermil = static_cast<int32_t>((P * 1000) / V.Target);
				F.bObjectiveBar = true;
			}
		}
		else if (In.ContractsTotal > 0 && In.ContractsDone >= In.ContractsTotal)
		{
			F.ObjectiveLabel = Ui("indice.contrat");
			F.ObjectiveTitle = Ui("indice.contrats_finis");
		}
		if (In.ContractsTotal > 0)
			F.Contracts = Ui("indice.contrats", { Num(std::min(In.ContractsDone, In.ContractsTotal), 0), Num(In.ContractsTotal, 0) });

		if (In.bHasEconomy)
		{
			const int Next = PickNextPurchase(In.Matrix, In.Wallet, In.Objective.bValid ? In.Objective.TargetTool : Ct::ToolId::None,
				In.Objective.bValid ? In.Objective.TargetMachine : Ct::MachineId::None);
			if (Next >= 0)
			{
				const Ct::MatrixNodeView& N = In.Matrix[static_cast<size_t>(Next)];
				const Ct::CurrencyAmounts Lack = Missing(N.Cost, In.Wallet);
				F.NextPurchase = Ui("indice.investissement", { IsZero(Lack) ? Ui("achat.dispo_qg", { NodeName(N, Table) })
					: Ui("achat.manque", { NodeName(N, Table), CostText(Lack) }) });
			}
			else if (!In.Matrix.empty())
			{
				F.NextPurchase = Ui("achat.tout_acquis");
			}
		}

		if (In.Launch.bValid)
		{
			F.Rockets = Ui("indice.fusees", { Num(In.Launch.FlightsPaid, 0), MassText(In.Launch.DeliveredG),
				AmountText(Ct::Currency::Credits, In.Launch.CreditsEarned) });
			if (!In.Launch.InFlight.empty())
				F.RocketsInFlight = Ui("indice.en_vol", { Num(static_cast<int64_t>(In.Launch.InFlight.size()), 0) });
		}

		F.EmployeeLabel = Ui("indice.collaborateur");
		if (Winner == Ct::kNoPlayer)
		{
			F.EmployeeName = Ui("indice.evaluation");
			F.EmployeeDetail = Ui("indice.evaluation_fin", { DurationText(MonthStartMs + Month - In.NowMs) });
		}
		else
		{
			F.EmployeeName = WinnerName;
			F.EmployeeDetail = Ui("indice.collaborateur_m2", { AreaText(WinnerCm2) });
			const int N = Settings.NumQuips > 0 ? Settings.NumQuips : 1;
			const int64_t Q = (MonthIndex - 1) % N + 1;
			F.EmployeeQuip = FromTable(TextTable::Ui, "rh.mois_" + std::to_string(Q));
		}
		F.Slogan = Ui("indice.slogan");
		F.Disclaimer = Ui("indice.asterisque");
		Current = std::move(F);
		return Current;
	}
}
