// Pansélinos - Visière (lot E0-7)
// Modèle de la visière : calcul de la trame à partir des vues des autres lots.
#include "UI/PanVisorModel.h"

#include "GroundPatch/PanCubeSphere.h"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace Pan::Visor
{
	namespace
	{
		constexpr int kDirectionEast[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
		constexpr int kDirectionNorth[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
		const char* const kDirectionKeys[8] = { "dir.n", "dir.ne", "dir.e", "dir.se", "dir.s", "dir.so", "dir.o", "dir.no" };

		VisorText UiKey(const std::string& Key)
		{
			return FromTable(TextTable::Ui, Key);
		}

		VisorText Join(const char* PatternKey, const std::vector<VisorText>& Parts)
		{
			if (Parts.empty()) return VisorText();
			VisorText Acc = Parts[0];
			for (size_t I = 1; I < Parts.size(); ++I) Acc = Ui(PatternKey, { Acc, Parts[I] });
			return Acc;
		}

		int64_t Clamp64(int64_t V, int64_t Lo, int64_t Hi)
		{
			return V < Lo ? Lo : (V > Hi ? Hi : V);
		}

		int32_t Permil(int64_t Part, int64_t Whole)
		{
			if (Whole <= 0) return 0;
			const int64_t P = Clamp64(Part, 0, Whole);
			// P × 1000 tient dans un int64 tant que P < 9,2e15 (cm² : la Lune entière tient).
			return static_cast<int32_t>((P * 1000) / Whole);
		}

		const Ct::MatrixEffect* FirstEffect(const Ct::MatrixNodeView& Node)
		{
			return Node.Effects.empty() ? nullptr : &Node.Effects[0];
		}

		bool IsRocket(Ct::MachineId M)
		{
			return M == Ct::MachineId::RocketShuttle || M == Ct::MachineId::RocketCargo || M == Ct::MachineId::RocketHeavy;
		}

		/** Ordre d'affichage de la Matrice : par outil (ordre de l'ère 0), puis les
		 *  fusées du pas de tir (hub, lot E0-17), l'autolaveuse à la fin. */
		int GroupOf(const Ct::MatrixNodeView& Node)
		{
			const Ct::MatrixEffect* E = FirstEffect(Node);
			if (!E) return 100;
			if (E->Kind == Ct::MatrixEffectKind::UnlockMachine && IsRocket(E->Machine)) return 40 + static_cast<int>(E->Machine);
			if (E->Kind == Ct::MatrixEffectKind::UnlockMachine) return 60 + static_cast<int>(E->Machine);
			return static_cast<int>(E->Tool);
		}

		bool IsUnlockNode(const Ct::MatrixNodeView& Node)
		{
			const Ct::MatrixEffect* E = FirstEffect(Node);
			return E && E->Kind != Ct::MatrixEffectKind::ToolModifier;
		}

		uint64_t Mix(uint64_t H, uint64_t V)
		{
			for (int I = 0; I < 8; ++I)
			{
				H ^= (V >> (8 * I)) & 0xFFu;
				H *= 1099511628211ull;
			}
			return H;
		}

		/** Spécification d'un outil une fois achetés les prérequis (non encore achetés) de Node
		 *  qui modifient ce même outil. */
		Ct::ToolSpec SpecAfterPrerequisites(const std::vector<Ct::MatrixNodeView>& Matrix, const Ct::MatrixNodeView& Node,
			Ct::ToolSpec Spec, Ct::ToolId Tool)
		{
			std::vector<Ct::MatrixNodeId> Stack(Node.Requires.begin(), Node.Requires.end());
			std::vector<Ct::MatrixNodeId> Seen;
			while (!Stack.empty())
			{
				const Ct::MatrixNodeId Id = Stack.back();
				Stack.pop_back();
				if (std::find(Seen.begin(), Seen.end(), Id) != Seen.end()) continue;
				Seen.push_back(Id);
				for (const Ct::MatrixNodeView& M : Matrix)
				{
					if (M.Node != Id || M.State == Ct::MatrixNodeState::Purchased) continue;
					for (const Ct::MatrixEffect& E : M.Effects)
					{
						if (E.Kind != Ct::MatrixEffectKind::ToolModifier || E.Tool != Tool) continue;
						if (E.Stat == Ct::ToolStat::Width) Spec.WidthMm = static_cast<Ct::LengthMm>(Ct::MulPermil(Spec.WidthMm, E.Factor));
						else if (E.Stat == Ct::ToolStat::HeadSpeed) Spec.HeadSpeedMmPerS = static_cast<Ct::SpeedMmPerS>(Ct::MulPermil(Spec.HeadSpeedMmPerS, E.Factor));
						else Spec.ReserveCapacityG = Ct::MulPermil(Spec.ReserveCapacityG, E.Factor);
					}
					for (Ct::MatrixNodeId R : M.Requires) Stack.push_back(R);
				}
			}
			return Spec;
		}

		const ToolChoice* FindTool(const ToolChoice* Tools, int NumTools, Ct::ToolId Tool)
		{
			for (int I = 0; I < NumTools; ++I)
			{
				if (Tools[I].Tool == Tool) return &Tools[I];
			}
			return nullptr;
		}
	}

	// ------------------------------------------------------------------------
	// RateMeter
	// ------------------------------------------------------------------------

	void RateMeter::Reset()
	{
		Points.clear();
	}

	void RateMeter::Sample(Ct::GameTimeMs NowMs, Ct::AreaCm2 TotalCm2)
	{
		if (!Points.empty() && (NowMs < Points.back().T || TotalCm2 < Points.back().A))
		{
			// Horloge ou compteur qui recule (chargement, changement de partie) : on repart de zéro.
			Points.clear();
		}
		if (!Points.empty() && NowMs == Points.back().T)
		{
			Points.back().A = TotalCm2;
		}
		else
		{
			Points.push_back({ NowMs, TotalCm2 });
		}
		// Garde un point au plus vieux juste avant la fenêtre, pour couvrir toute la fenêtre.
		while (Points.size() > 2 && Points[1].T <= NowMs - WindowMs) Points.erase(Points.begin());
	}

	int64_t RateMeter::RateMm2PerS() const
	{
		if (Points.size() < 2) return 0;
		const Point& A = Points.front();
		const Point& B = Points.back();
		const int64_t Dt = B.T - A.T;
		if (Dt < 1000) return 0;
		// cm² → mm² : × 100 ; par ms → par s : × 1000.
		return ((B.A - A.A) * 100 * 1000) / Dt;
	}

	// ------------------------------------------------------------------------
	// Textes
	// ------------------------------------------------------------------------

	VisorText AreaText(Ct::AreaCm2 Cm2)
	{
		if (Cm2 < 0) Cm2 = 0;
		if (Cm2 < 10 * Ct::kCm2PerM2) return Ui("fmt.m2", { Num(Cm2 / 100, 2) });
		if (Cm2 < 1000 * Ct::kCm2PerM2) return Ui("fmt.m2", { Num(Cm2 / 1000, 1) });
		if (Cm2 < 1000000 * Ct::kCm2PerM2) return Ui("fmt.m2", { Num(Cm2 / Ct::kCm2PerM2, 0) });
		// 1 km² = 10^10 cm² ; deux décimales.
		return Ui("fmt.km2", { Num(Cm2 / 100000000, 2) });
	}

	VisorText RateText(int64_t Mm2PerS)
	{
		if (Mm2PerS < 0) Mm2PerS = 0;
		if (Mm2PerS < 100000) return Ui("fmt.m2s", { Num((Mm2PerS + 500) / 1000, 3) });
		if (Mm2PerS < 10000000) return Ui("fmt.m2s", { Num((Mm2PerS + 5000) / 10000, 2) });
		if (Mm2PerS < 100000000) return Ui("fmt.m2s", { Num((Mm2PerS + 50000) / 100000, 1) });
		return Ui("fmt.m2s", { Num((Mm2PerS + 500000) / 1000000, 0) });
	}

	VisorText MassText(Ct::MassG Grams)
	{
		if (Grams < 0) Grams = 0;
		if (Grams < 1000) return Ui("fmt.g", { Num(Grams, 0) });
		return Ui("fmt.kg", { Num(Grams / 100, 1) });
	}

	VisorText ReserveText(Ct::MassG Grams, Ct::MassG CapacityG)
	{
		if (Grams < 0) Grams = 0;
		if (CapacityG < 1000) return Ui("fmt.g", { Ui("reserve.valeur", { Num(Grams, 0), Num(CapacityG, 0) }) });
		return Ui("fmt.kg", { Ui("reserve.valeur", { Num(Grams / 100, 1), NumTrim(CapacityG / 100, 1) }) });
	}

	VisorText DistanceText(double Meters)
	{
		if (!(Meters >= 0.0)) Meters = 0.0;
		if (Meters < 100.0) return Ui("fmt.m", { Num(static_cast<int64_t>(std::floor(Meters + 0.5)), 0) });
		if (Meters < 999.5) return Ui("fmt.m", { Num(static_cast<int64_t>(std::floor(Meters / 10.0 + 0.5)) * 10, 0) });
		return Ui("fmt.km", { Num(static_cast<int64_t>(std::floor(Meters / 100.0 + 0.5)), 1) });
	}

	VisorText AmountText(Ct::Currency Currency, Ct::Amount Value)
	{
		switch (Currency)
		{
		case Ct::Currency::Certification: return Ui("fmt.pc", { Num(Value, 0) });
		case Ct::Currency::Heritage: return Ui("fmt.dp", { Num(Value, 0) });
		default: return Ui("fmt.ca", { Num(Value, 0) });
		}
	}

	VisorText CostText(const Ct::CurrencyAmounts& Amounts)
	{
		std::vector<VisorText> Parts;
		for (int I = 0; I < Ct::kNumCurrencies; ++I)
		{
			if (Amounts.Values[I] != 0) Parts.push_back(AmountText(static_cast<Ct::Currency>(I), Amounts.Values[I]));
		}
		if (Parts.empty()) return AmountText(Ct::Currency::Credits, 0);
		return Join("fmt.plus", Parts);
	}

	VisorText FactorText(Ct::Permil Factor)
	{
		return Ui("fmt.facteur", { NumTrim(Factor, 3) });
	}

	VisorText ToolName(Ct::ToolId Tool)
	{
		const char* Key = Ct::ToolKey(Tool);
		if (!Key) return Ui("outil.aucun");
		return UiKey(std::string("outil.") + Key);
	}

	VisorText MachineName(Ct::MachineId Machine)
	{
		switch (Machine)
		{
		case Ct::MachineId::RideOnScrubber: return Ui("machine.autolaveuse");
		case Ct::MachineId::RocketShuttle: return Ui("machine.fusee_navette_cargo");
		case Ct::MachineId::RocketCargo: return Ui("machine.fusee_cargo");
		case Ct::MachineId::RocketHeavy: return Ui("machine.fusee_gros_porteur");
		default: return Literal("?");
		}
	}

	int CompassSector(double EastM, double NorthM)
	{
		const double AE = std::fabs(EastM);
		const double AN = std::fabs(NorthM);
		const double Tan22 = 0.41421356237309503;  // tan(22,5°)
		if (AE <= Tan22 * AN) return NorthM >= 0.0 ? 0 : 4;
		if (AN <= Tan22 * AE) return EastM >= 0.0 ? 2 : 6;
		if (NorthM > 0.0) return EastM > 0.0 ? 1 : 7;
		return EastM > 0.0 ? 3 : 5;
	}

	VisorText DirectionText(int Sector)
	{
		return Ui(kDirectionKeys[((Sector % 8) + 8) % 8]);
	}

	VisorText NodeName(const Ct::MatrixNodeView& Node, const UiStrings& Strings)
	{
		const std::string Override = "matrice." + Node.Key;
		if (!Node.Key.empty() && Strings.Has(Override)) return UiKey(Override);
		const Ct::MatrixEffect* E = FirstEffect(Node);
		if (!E) return Literal(Node.Key);
		switch (E->Kind)
		{
		case Ct::MatrixEffectKind::UnlockTool:
			return ToolName(E->Tool);
		case Ct::MatrixEffectKind::UnlockMachine:
			return MachineName(E->Machine);
		case Ct::MatrixEffectKind::ToolModifier:
		{
			const char* Stat = E->Stat == Ct::ToolStat::Width ? "stat.largeur"
				: E->Stat == Ct::ToolStat::HeadSpeed ? "stat.vitesse"
				: E->Stat == Ct::ToolStat::ReserveCapacity ? "stat.reserve" : "stat.allure";
			return Ui("matrice.modif", { ToolName(E->Tool), Ui(Stat), FactorText(E->Factor) });
		}
		}
		return Literal(Node.Key);
	}

	Ct::CurrencyAmounts Missing(const Ct::CurrencyAmounts& Cost, const Ct::WalletView& Wallet)
	{
		Ct::CurrencyAmounts Out;
		for (int I = 0; I < Ct::kNumCurrencies; ++I)
		{
			const Ct::Amount Lack = Cost.Values[I] - Wallet.Balances.Values[I];
			Out.Values[I] = Lack > 0 ? Lack : 0;
		}
		return Out;
	}

	bool IsZero(const Ct::CurrencyAmounts& Amounts)
	{
		for (int I = 0; I < Ct::kNumCurrencies; ++I)
		{
			if (Amounts.Values[I] != 0) return false;
		}
		return true;
	}

	int PickNextPurchase(const std::vector<Ct::MatrixNodeView>& Matrix, const Ct::WalletView& Wallet,
		Ct::ToolId TargetTool, Ct::MachineId TargetMachine)
	{
		auto IndexOf = [&Matrix](Ct::MatrixNodeId Id) -> int
		{
			for (size_t I = 0; I < Matrix.size(); ++I)
			{
				if (Matrix[I].Node == Id) return static_cast<int>(I);
			}
			return -1;
		};

		// 1. Ce que l'objectif courant fait acheter.
		int Target = -1;
		if (TargetTool != Ct::ToolId::None || TargetMachine != Ct::MachineId::None)
		{
			for (size_t I = 0; I < Matrix.size() && Target < 0; ++I)
			{
				for (const Ct::MatrixEffect& E : Matrix[I].Effects)
				{
					const bool bTool = TargetTool != Ct::ToolId::None && E.Kind == Ct::MatrixEffectKind::UnlockTool && E.Tool == TargetTool;
					const bool bMachine = TargetMachine != Ct::MachineId::None && E.Kind == Ct::MatrixEffectKind::UnlockMachine && E.Machine == TargetMachine;
					if (bTool || bMachine)
					{
						Target = static_cast<int>(I);
						break;
					}
				}
			}
		}
		if (Target >= 0 && Matrix[static_cast<size_t>(Target)].State != Ct::MatrixNodeState::Purchased)
		{
			// Remonte les prérequis jusqu'au premier nœud disponible (parcours en profondeur, sans cycle).
			std::vector<int> Stack{ Target };
			std::vector<bool> Seen(Matrix.size(), false);
			while (!Stack.empty())
			{
				const int Cur = Stack.back();
				Stack.pop_back();
				if (Cur < 0 || Seen[static_cast<size_t>(Cur)]) continue;
				Seen[static_cast<size_t>(Cur)] = true;
				const Ct::MatrixNodeView& N = Matrix[static_cast<size_t>(Cur)];
				if (N.State == Ct::MatrixNodeState::Available) return Cur;
				if (N.State == Ct::MatrixNodeState::Locked)
				{
					// Ordre des prérequis conservé : le premier est exploré d'abord.
					for (size_t R = N.Requires.size(); R-- > 0;)
					{
						const int Req = IndexOf(N.Requires[R]);
						if (Req >= 0 && Matrix[static_cast<size_t>(Req)].State != Ct::MatrixNodeState::Purchased) Stack.push_back(Req);
					}
				}
			}
		}

		// 2. Le nœud disponible le plus proche d'être payé.
		int Best = -1;
		std::tuple<int64_t, int64_t, std::string> BestKey;
		for (size_t I = 0; I < Matrix.size(); ++I)
		{
			const Ct::MatrixNodeView& N = Matrix[I];
			if (N.State != Ct::MatrixNodeState::Available) continue;
			const Ct::CurrencyAmounts Lack = Missing(N.Cost, Wallet);
			int64_t LackSum = 0;
			int64_t CostSum = 0;
			for (int C = 0; C < Ct::kNumCurrencies; ++C)
			{
				LackSum += Lack.Values[C];
				CostSum += N.Cost.Values[C];
			}
			auto Key = std::make_tuple(LackSum, CostSum, N.Key);
			if (Best < 0 || Key < BestKey)
			{
				Best = static_cast<int>(I);
				BestKey = Key;
			}
		}
		return Best;
	}

	Ct::Vec3d CellCenter(Ct::CellId Cell)
	{
		double Dir[3] = { 0.0, 0.0, 1.0 };
		PanGround::CubeSphere::CellCenterDir(Cell, Dir);
		return { Dir[0] * Ct::kMoonRadiusM, Dir[1] * Ct::kMoonRadiusM, Dir[2] * Ct::kMoonRadiusM };
	}

	int NeighborCellIds(const Ct::Vec3d& Center, Ct::CellId Cell, double CellSizeM, Ct::CellId OutIds[8], int OutDirections[8])
	{
		Ct::Vec3d East, North, Up;
		Ct::LocalFrameAt(Center, East, North, Up);
		int Count = 0;
		for (int D = 0; D < 8; ++D)
		{
			const double E = static_cast<double>(kDirectionEast[D]) * CellSizeM;
			const double N = static_cast<double>(kDirectionNorth[D]) * CellSizeM;
			const Ct::Vec3d P{ Center.X + E * East.X + N * North.X, Center.Y + E * East.Y + N * North.Y, Center.Z + E * East.Z + N * North.Z };
			const Ct::CellId Id = Ct::CellIdAt(P);
			if (Id == Cell || Id == Ct::kNoCell) continue;
			bool bDuplicate = false;
			for (int K = 0; K < Count; ++K) bDuplicate = bDuplicate || OutIds[K] == Id;
			if (bDuplicate) continue;
			OutIds[Count] = Id;
			OutDirections[Count] = D;
			++Count;
		}
		return Count;
	}

	// ------------------------------------------------------------------------
	// VisorModel
	// ------------------------------------------------------------------------

	VisorModel::VisorModel(Ct::PlayerId InLocalPlayer, const UiStrings& InStrings)
		: Table(InStrings), LocalPlayer(InLocalPlayer), TeamMeter(Settings.RateWindowMs), OwnMeter(Settings.RateWindowMs)
	{
	}

	void VisorModel::SetHeritage(const std::vector<Ct::ForbiddenZone>& InZones, const std::vector<Ct::HeritageSite>& InSites,
		const std::vector<Ct::HeritageObject>& InObjects)
	{
		Zones = InZones;
		Sites = InSites;
		Objects = InObjects;
	}

	const Ct::HeritageObject* VisorModel::FindObject(Ct::HeritageObjectId Id) const
	{
		for (const Ct::HeritageObject& O : Objects)
		{
			if (O.Object == Id) return &O;
		}
		return nullptr;
	}

	const Ct::HeritageSite* VisorModel::FindSite(Ct::SiteId Id) const
	{
		for (const Ct::HeritageSite& S : Sites)
		{
			if (S.Site == Id) return &S;
		}
		return nullptr;
	}

	VisorText VisorModel::SiteName(Ct::SiteId Site) const
	{
		const Ct::HeritageSite* S = FindSite(Site);
		if (!S || S->Key.empty()) return Ui("patrimoine.site");
		return FromTable(TextTable::Heritage, "patrimoine." + S->Key + ".nom");
	}

	int VisorModel::FindMatrixIndex(Ct::MatrixNodeId Node) const
	{
		for (size_t I = 0; I < LastMatrix.size(); ++I)
		{
			if (LastMatrix[I].Node == Node) return static_cast<int>(I);
		}
		return -1;
	}

	VisorText VisorModel::NodeNameById(Ct::MatrixNodeId Node) const
	{
		const int I = FindMatrixIndex(Node);
		if (I < 0) return Literal("?");
		return NodeName(LastMatrix[static_cast<size_t>(I)], Table);
	}

	void VisorModel::PushToast(VisorText Text, Tone T, Ct::GameTimeMs Now)
	{
		Toast New;
		New.Text = std::move(Text);
		New.ToastTone = T;
		New.UntilMs = Now + Settings.ToastMs;
		Toasts.insert(Toasts.begin(), New);
		if (Toasts.size() > static_cast<size_t>(Settings.MaxToasts)) Toasts.resize(static_cast<size_t>(Settings.MaxToasts));
	}

	void VisorModel::OnGameEvent(const Ct::GameEvent& Event)
	{
		using T = Ct::GameEventType;
		const Ct::GameTimeMs Now = ClockMs;
		const bool bMine = Event.Player == LocalPlayer;
		switch (Event.Type)
		{
		case T::FirstSquareMeter:
			PushToast(Ui("toast.premier_m2"), Tone::Good, Now);
			break;
		case T::CleanedAreaMilestone:
			PushToast(Ui("toast.palier", { AreaText(static_cast<Ct::AreaCm2>(Event.Ref) * Ct::kCm2PerM2) }), Tone::Good, Now);
			break;
		case T::StrokeRefused:
			if (bMine && Event.Value == static_cast<int64_t>(Ct::CleanRefusal::ForbiddenZone)) ZoneRefusalMs = Now;
			break;
		case T::SaleCompleted:
		{
			// Ventes rapprochées (plusieurs lots au même dépôt, plusieurs joueurs) : un seul message.
			const bool bMerge = LastSaleMs >= 0 && Now - LastSaleMs <= Settings.MergeSalesMs && !Toasts.empty()
				&& Toasts.front().Text.Key == "toast.vente";
			PendingSaleCredits = bMerge ? PendingSaleCredits + Event.Value : Event.Value;
			VisorText Text = Ui("toast.vente", { AmountText(Ct::Currency::Credits, PendingSaleCredits) });
			if (bMerge)
			{
				Toasts.front().Text = Text;
				Toasts.front().UntilMs = Now + Settings.ToastMs;
			}
			else
			{
				PushToast(Text, Tone::Good, Now);
			}
			LastSaleMs = Now;
			break;
		}
		case T::PurchaseCompleted:
			PushToast(Ui("toast.achat", { NodeNameById(static_cast<Ct::MatrixNodeId>(Event.Ref)) }), Tone::Good, Now);
			if (static_cast<Ct::MatrixNodeId>(Event.Ref) == PendingNode) PendingNode = 0;
			break;
		case T::PurchaseRefused:
			if (static_cast<Ct::MatrixNodeId>(Event.Ref) == PendingNode) PendingNode = 0;
			if (bMine)
			{
				const char* Reason = "refus.autre";
				switch (static_cast<Ct::TxStatus>(Event.Value))
				{
				case Ct::TxStatus::InsufficientFunds: Reason = "refus.fonds"; break;
				case Ct::TxStatus::Locked: Reason = "refus.verrouille"; break;
				case Ct::TxStatus::AlreadyOwned: Reason = "refus.deja"; break;
				default: break;
				}
				PushToast(Ui("toast.achat_refuse", { Ui(Reason) }), Tone::Warning, Now);
			}
			break;
		case T::ToolUnlocked:
			PushToast(Ui("toast.outil", { ToolName(static_cast<Ct::ToolId>(Event.Ref)) }), Tone::Good, Now);
			break;
		case T::MachineUnlocked:
			if (static_cast<Ct::MachineId>(Event.Ref) == Ct::MachineId::RideOnScrubber) EndBannerUntilMs = Now + Settings.EndBannerMs;
			break;
		case T::HeritageScanned:
		{
			const Ct::HeritageObject* O = FindObject(static_cast<Ct::HeritageObjectId>(Event.Ref));
			if (bMine)
			{
				PushToast(Ui("toast.scan", { AmountText(Ct::Currency::Heritage, Event.Value) }), Tone::Heritage, Now);
				if (O)
				{
					CodexObject = O->Object;
					CodexUntilMs = Now + Settings.CodexMs;
				}
			}
			else if (O)
			{
				PushToast(Ui("toast.scan_autre", { FromTable(TextTable::Heritage, "patrimoine." + O->Key + ".nom") }), Tone::Heritage, Now);
			}
			break;
		}
		case T::ObjectiveCompleted:
			if (static_cast<Ct::ObjectiveId>(Event.Ref) == LastObjectiveId && !LastObjectiveKey.empty())
			{
				PushToast(Ui("toast.objectif", { FromTable(TextTable::Narrative, LastObjectiveKey) }), Tone::Good, Now);
			}
			break;
		case T::PlayerJoined:
			if (Event.Value >= 2) PushToast(Ui("toast.joueur_arrive", { Num(Event.Value, 0) }), Tone::Dim, Now);
			break;
		case T::PlayerLeft:
			if (Event.Value >= 1) PushToast(Ui("toast.joueur_part", { Num(Event.Value, 0) }), Tone::Dim, Now);
			break;
		default:
			break;
		}
	}

	void VisorModel::Update(const VisorInputs& In)
	{
		ClockMs = In.NowMs;
		if (In.bHasEconomy)
		{
			LastMatrix = In.Matrix;
			LastWallet = In.Wallet;
		}
		LastTargetTool = In.Objective.bValid ? In.Objective.TargetTool : Ct::ToolId::None;
		LastTargetMachine = In.Objective.bValid ? In.Objective.TargetMachine : Ct::MachineId::None;
		LastNumTools = std::min(In.NumTools, Ct::kNumEra0Tools);
		for (int I = 0; I < LastNumTools; ++I) LastTools[I] = In.Tools[I];

		// Achat en attente : la Matrice dit acheté, ou l'hôte n'a pas répondu à temps.
		if (PendingNode != 0)
		{
			const int I = FindMatrixIndex(PendingNode);
			if ((I >= 0 && LastMatrix[static_cast<size_t>(I)].State == Ct::MatrixNodeState::Purchased)
				|| In.NowMs - PendingSinceMs > Settings.PurchasePendingMs)
			{
				PendingNode = 0;
			}
		}

		VisorFrame F;
		F.NowMs = In.NowMs;
		BuildObjective(In, F);
		BuildTeam(In, F);
		BuildTool(In, F);
		BuildWallet(In, F);
		BuildHeritage(In, F);

		if (In.bHasLine && (In.Line.DurationMs == 0 || In.NowMs < In.Line.StartMs + static_cast<Ct::GameTimeMs>(In.Line.DurationMs)))
		{
			F.Line.bVisible = !In.Line.TextKey.empty();
			F.Line.Speaker = Ui("penelope.nom");
			F.Line.Text = FromTable(TextTable::Narrative, In.Line.TextKey);
		}

		Toasts.erase(std::remove_if(Toasts.begin(), Toasts.end(), [&In](const Toast& T) { return T.UntilMs <= In.NowMs; }), Toasts.end());
		F.Toasts = Toasts;

		if (CodexObject != 0 && In.NowMs < CodexUntilMs)
		{
			if (const Ct::HeritageObject* O = FindObject(CodexObject))
			{
				F.Codex.bVisible = true;
				F.Codex.Label = Ui("codex.titre");
				F.Codex.Title = FromTable(TextTable::Heritage, "patrimoine." + O->Key + ".nom");
				F.Codex.Body = FromTable(TextTable::Heritage, "codex." + O->Key);
			}
		}
		if (In.NowMs < EndBannerUntilMs)
		{
			F.EndBanner.bVisible = true;
			F.EndBanner.Text = Ui("fin.autolaveuse");
			F.EndBanner.BannerTone = Tone::Good;
		}

		BuildMatrix(In, F);
		BuildHints(In, F);
		Current = std::move(F);
	}

	void VisorModel::BuildObjective(const VisorInputs& In, VisorFrame& F)
	{
		const ObjectiveInput& O = In.Objective;
		if (!O.bValid)
		{
			return;
		}
		ObjectiveBlock& B = F.Objective;
		B.bVisible = true;
		B.Label = Ui("objectif.titre");
		B.Title = FromTable(TextTable::Narrative, O.View.TitleKey);
		LastObjectiveKey = O.View.TitleKey;
		LastObjectiveId = O.View.Objective;

		if (O.Unit == ObjectiveUnit::Area && O.View.Target > 0)
		{
			B.Progress = Ui("objectif.progression", { AreaText(std::min(O.View.Progress, O.View.Target)), AreaText(O.View.Target) });
			B.ProgressPermil = Permil(O.View.Progress, O.View.Target);
			B.bProgressBar = true;
		}
		else if (O.Unit == ObjectiveUnit::Count && O.View.Target > 1)
		{
			B.Progress = Ui("objectif.progression", { Num(std::min(O.View.Progress, O.View.Target), 0), Num(O.View.Target, 0) });
			B.ProgressPermil = Permil(O.View.Progress, O.View.Target);
			B.bProgressBar = true;
		}

		if (O.Marker == ObjectiveMarker::World && O.View.bHasMarker)
		{
			B.bWorldMarker = true;
			B.MarkerWhere = O.View.Marker;
			if (In.bHasPosition)
			{
				const double D = Ct::DistanceM(In.Position, O.View.Marker);
				B.MarkerDistance = DistanceText(D);
				if (D < Settings.MarkerHereM)
				{
					B.Marker = Ui("objectif.repere_ici");
					B.MarkerTone = Tone::Good;
				}
				else
				{
					const Ct::LocalXY L = Ct::ToLocalXY(In.Position, O.View.Marker);
					B.Marker = Ui("objectif.repere", { DistanceText(D), DirectionText(CompassSector(L.EastM, L.NorthM)) });
					B.MarkerTone = Tone::Dim;
				}
			}
		}
		else if (O.Marker == ObjectiveMarker::Matrix)
		{
			B.MarkerTone = Tone::Accent;
			const int Next = In.bHasEconomy ? PickNextPurchase(In.Matrix, In.Wallet, O.TargetTool, O.TargetMachine) : -1;
			if (Next < 0)
			{
				B.Marker = Ui("objectif.matrice", { In.Keys.Visor });
			}
			else
			{
				const Ct::MatrixNodeView& N = In.Matrix[static_cast<size_t>(Next)];
				const Ct::CurrencyAmounts Lack = Missing(N.Cost, In.Wallet);
				if (IsZero(Lack))
				{
					B.Marker = Ui("objectif.matrice_dispo", { In.Keys.Visor, NodeName(N, Table) });
					B.MarkerTone = Tone::Good;
				}
				else
				{
					B.Marker = Ui("objectif.matrice_manque", { CostText(Lack), NodeName(N, Table) });
					B.MarkerTone = Tone::Dim;
				}
			}
		}
	}

	void VisorModel::BuildTeam(const VisorInputs& In, VisorFrame& F)
	{
		if (!In.bHasTeam) return;
		TeamBlock& B = F.Team;
		B.bVisible = true;
		TeamMeter.Sample(In.NowMs, In.TeamCleanedCm2);
		B.TeamRateMm2PerS = TeamMeter.RateMm2PerS();
		B.Label = In.NumPlayers >= 2 ? Ui("equipe.titre_n", { Num(In.NumPlayers, 0) }) : Ui("equipe.titre");
		B.TeamRate = RateText(B.TeamRateMm2PerS);
		B.TeamTotal = Ui("equipe.total", { AreaText(In.TeamCleanedCm2) });
		if (In.bHasTool)
		{
			OwnMeter.Sample(In.NowMs, In.Tool.PlayerCleanedCm2);
			B.OwnRateMm2PerS = OwnMeter.RateMm2PerS();
			// Seul, son débit est celui de l'équipe : une ligne de moins à lire.
			if (In.NumPlayers >= 2) B.OwnRate = Ui("equipe.vous", { RateText(B.OwnRateMm2PerS) });
		}
		if (In.bHasCell && In.Cell.TotalCm2 > 0)
		{
			B.Cell = Ui("cellule.nettoye", { AreaText(In.Cell.CleanedCm2), AreaText(In.Cell.TotalCm2) });
			const int32_t Here = Permil(In.Cell.CleanedCm2, In.Cell.TotalCm2);
			int Dirtiest = -1;
			int32_t DirtiestPermil = 0;
			for (int I = 0; I < In.NumNeighbors && I < 8; ++I)
			{
				const Ct::CellView& V = In.Neighbors[I].View;
				if (V.TotalCm2 <= 0) continue;
				const int32_t P = Permil(V.CleanedCm2, V.TotalCm2);
				if (Dirtiest < 0 || P < DirtiestPermil)
				{
					Dirtiest = I;
					DirtiestPermil = P;
				}
			}
			if (Dirtiest >= 0 && Here - DirtiestPermil >= Settings.NeighborDiffPermil)
			{
				B.Neighbor = Ui("cellule.voisine", { DirectionText(In.Neighbors[Dirtiest].Direction) });
			}
		}
	}

	void VisorModel::BuildTool(const VisorInputs& In, VisorFrame& F)
	{
		if (!In.bHasTool) return;
		ToolBlock& B = F.ToolPanel;
		B.bVisible = true;
		B.ToolName = ToolName(In.Tool.Equipped);
		B.Label = Ui("reserve.titre");
		B.Reserve = ReserveText(In.Tool.ReserveG, In.Tool.ReserveCapacityG);
		B.ReservePermil = Permil(In.Tool.ReserveG, In.Tool.ReserveCapacityG);
		const bool bFull = In.Tool.ReserveCapacityG > 0 && In.Tool.ReserveG >= In.Tool.ReserveCapacityG;
		if (bFull)
		{
			B.ReserveTone = Tone::Warning;
			if (In.bHasDepot && In.bHasPosition && !In.bDepotInReach)
			{
				const Ct::LocalXY L = Ct::ToLocalXY(In.Position, In.Depot);
				B.Hint = Ui("reserve.pleine_dist", { In.Keys.Interact, DistanceText(Ct::DistanceM(In.Position, In.Depot)),
					DirectionText(CompassSector(L.EastM, L.NorthM)) });
			}
			else
			{
				B.Hint = Ui("reserve.pleine", { In.Keys.Interact });
			}
		}
		else if (B.ReservePermil >= Settings.ReserveAlmostPermil)
		{
			B.ReserveTone = Tone::Accent;
			B.Hint = Ui("reserve.presque");
		}
	}

	void VisorModel::BuildWallet(const VisorInputs& In, VisorFrame& F)
	{
		if (!In.bHasEconomy) return;
		WalletBlock& B = F.Wallet;
		B.bVisible = true;
		B.Credits = AmountText(Ct::Currency::Credits, In.Wallet.Balances[Ct::Currency::Credits]);
		std::vector<VisorText> Others;
		if (In.Wallet.Balances[Ct::Currency::Certification] != 0)
			Others.push_back(AmountText(Ct::Currency::Certification, In.Wallet.Balances[Ct::Currency::Certification]));
		if (In.Wallet.Balances[Ct::Currency::Heritage] != 0)
			Others.push_back(AmountText(Ct::Currency::Heritage, In.Wallet.Balances[Ct::Currency::Heritage]));
		B.Others = Join("fmt.point", Others);

		const int Next = PickNextPurchase(In.Matrix, In.Wallet, In.Objective.bValid ? In.Objective.TargetTool : Ct::ToolId::None,
			In.Objective.bValid ? In.Objective.TargetMachine : Ct::MachineId::None);
		if (Next < 0)
		{
			if (!In.Matrix.empty())
			{
				B.NextPurchase = Ui("achat.tout_acquis");
				B.NextTone = Tone::Good;
			}
			return;
		}
		const Ct::MatrixNodeView& N = In.Matrix[static_cast<size_t>(Next)];
		const Ct::CurrencyAmounts Lack = Missing(N.Cost, In.Wallet);
		if (IsZero(Lack))
		{
			B.NextPurchase = Ui("achat.prochain", { Ui("achat.dispo", { NodeName(N, Table), In.Keys.Visor }) });
			B.NextTone = Tone::Good;
		}
		else
		{
			B.NextPurchase = Ui("achat.prochain", { Ui("achat.manque", { NodeName(N, Table), CostText(Lack) }) });
			B.NextTone = Tone::Normal;
		}
	}

	void VisorModel::BuildHeritage(const VisorInputs& In, VisorFrame& F)
	{
		const Ct::ForbiddenZone* Inside = nullptr;
		const Ct::ForbiddenZone* Near = nullptr;
		double NearEdgeM = 0.0;
		if (In.bHasPosition)
		{
			for (const Ct::ForbiddenZone& Z : Zones)
			{
				if (Ct::ZoneContains(Z, In.Position))
				{
					Inside = &Z;
					break;
				}
				const Ct::LocalXY L = Ct::ToLocalXY(Z.Center, In.Position);
				const double Edge = std::sqrt(L.EastM * L.EastM + L.NorthM * L.NorthM) - Z.RadiusM;
				if (Edge < Settings.ZoneWarnM && (!Near || Edge < NearEdgeM))
				{
					Near = &Z;
					NearEdgeM = Edge < 0.0 ? 0.0 : Edge;
				}
			}
		}
		const bool bRecentRefusal = (ZoneRefusalMs >= 0 && In.NowMs - ZoneRefusalMs < Settings.ZoneRefusalMs)
			|| (In.LastRefusal == static_cast<uint8_t>(Ct::CleanRefusal::ForbiddenZone) && In.LastRefusalMs >= 0
				&& In.NowMs - In.LastRefusalMs < Settings.ZoneRefusalMs);
		if (!Inside && bRecentRefusal) Inside = Near;

		Banner& B = F.HeritageBanner;
		if (Inside)
		{
			B.bVisible = true;
			B.BannerTone = Tone::Heritage;
			B.Text = Ui("patrimoine.zone_dedans", { DistanceText(Inside->RadiusM), SiteName(Inside->Site) });
		}
		else if (bRecentRefusal)
		{
			B.bVisible = true;
			B.BannerTone = Tone::Heritage;
			B.Text = Ui("patrimoine.zone_refus");
		}
		else if (Near)
		{
			B.bVisible = true;
			B.BannerTone = Tone::Heritage;
			B.Text = Ui("patrimoine.zone_proche", { DistanceText(NearEdgeM), SiteName(Near->Site) });
		}
	}

	void VisorModel::BuildMatrix(const VisorInputs& In, VisorFrame& F)
	{
		MatrixScreen& M = F.Matrix;
		M.bOpen = bMatrixOpen;
		if (!bMatrixOpen) return;

		M.Title = Ui("matrice.titre");
		M.Legend = Ui("matrice.legende");
		M.ToolsLabel = Ui("matrice.outils");
		M.BuyLabel = Ui("matrice.acheter");
		M.CloseHint = Ui("matrice.fermer", { In.Keys.Visor });

		std::vector<VisorText> Balance{ AmountText(Ct::Currency::Credits, LastWallet.Balances[Ct::Currency::Credits]) };
		if (LastWallet.Balances[Ct::Currency::Certification] != 0)
			Balance.push_back(AmountText(Ct::Currency::Certification, LastWallet.Balances[Ct::Currency::Certification]));
		if (LastWallet.Balances[Ct::Currency::Heritage] != 0)
			Balance.push_back(AmountText(Ct::Currency::Heritage, LastWallet.Balances[Ct::Currency::Heritage]));
		M.Balance = Ui("matrice.solde", { Join("fmt.point", Balance) });

		uint64_t Sig = 1469598103934665603ull;

		// Outils (choix sur la visière : aucun outil n'a de touche à lui).
		for (int I = 0; I < LastNumTools; ++I)
		{
			const ToolChoice& C = LastTools[I];
			ToolRow R;
			R.Tool = C.Tool;
			R.Name = ToolName(C.Tool);
			R.Rate = RateText(C.Effective.ThroughputMm2PerS());
			R.bUnlocked = C.bUnlocked;
			R.bEquipped = In.bHasTool && In.Tool.Equipped == C.Tool;
			if (R.bEquipped) R.Action = Ui("matrice.equipe");
			else if (R.bUnlocked) R.Action = Ui("matrice.equiper");
			Sig = Mix(Sig, (static_cast<uint64_t>(C.Tool) << 8) | (R.bUnlocked ? 1u : 0u) | (R.bEquipped ? 2u : 0u));
			M.Tools.push_back(std::move(R));
		}

		// Nœuds, dans l'ordre d'affichage.
		std::vector<size_t> Order(LastMatrix.size());
		for (size_t I = 0; I < Order.size(); ++I) Order[I] = I;
		std::stable_sort(Order.begin(), Order.end(), [this](size_t A, size_t B)
		{
			const Ct::MatrixNodeView& NA = LastMatrix[A];
			const Ct::MatrixNodeView& NB = LastMatrix[B];
			const auto KA = std::make_tuple(GroupOf(NA), IsUnlockNode(NA) ? 0 : 1, NA.Cost.Values[0], NA.Key);
			const auto KB = std::make_tuple(GroupOf(NB), IsUnlockNode(NB) ? 0 : 1, NB.Cost.Values[0], NB.Key);
			return KA < KB;
		});

		const int Next = PickNextPurchase(LastMatrix, LastWallet, In.Objective.bValid ? In.Objective.TargetTool : Ct::ToolId::None,
			In.Objective.bValid ? In.Objective.TargetMachine : Ct::MachineId::None);
		const Ct::MatrixNodeId NextNode = Next >= 0 ? LastMatrix[static_cast<size_t>(Next)].Node : 0;

		if (bSelectOnNextUpdate || FindMatrixIndex(SelectedNode) < 0)
		{
			SelectedNode = NextNode;
			bSelectOnNextUpdate = false;
		}

		for (size_t OI : Order)
		{
			const Ct::MatrixNodeView& N = LastMatrix[OI];
			MatrixRow R;
			R.Node = N.Node;
			R.State = N.State;
			R.Name = NodeName(N, Table);
			R.Cost = CostText(N.Cost);
			const Ct::CurrencyAmounts Lack = Missing(N.Cost, LastWallet);
			R.bAffordable = N.State == Ct::MatrixNodeState::Available && IsZero(Lack);
			R.bPending = PendingNode != 0 && PendingNode == N.Node;
			R.bHighlighted = N.Node == NextNode;
			R.bSelected = N.Node == SelectedNode;

			const Ct::MatrixEffect* E = FirstEffect(N);
			if (E && N.State != Ct::MatrixNodeState::Purchased)
			{
				const ToolChoice* C = FindTool(LastTools, LastNumTools, E->Tool);
				if (E->Kind == Ct::MatrixEffectKind::UnlockMachine && IsRocket(E->Machine))
				{
					R.Effect = Ui("matrice.fusee");
				}
				else if (E->Kind == Ct::MatrixEffectKind::UnlockMachine)
				{
					R.Effect = Ui("matrice.machine");
				}
				else if (C && E->Kind == Ct::MatrixEffectKind::UnlockTool)
				{
					R.Effect = Ui("matrice.debit", { RateText(C->Effective.ThroughputMm2PerS()) });
				}
				else if (C && E->Kind == Ct::MatrixEffectKind::ToolModifier)
				{
					if (E->Stat == Ct::ToolStat::ReserveCapacity)
					{
						const Ct::ToolSpec Before = SpecAfterPrerequisites(LastMatrix, N, C->Effective, E->Tool);
						// Second effet éventuel : allure outil rangé (Proposition E0-17).
						const Ct::MatrixEffect* Allure = nullptr;
						for (const Ct::MatrixEffect& X : N.Effects)
							if (X.Kind == Ct::MatrixEffectKind::ToolModifier && X.Stat == Ct::ToolStat::TransitSpeed)
								Allure = &X;
						if (Allure)
							R.Effect = Ui("matrice.reserve_allure_gain", { MassText(Before.ReserveCapacityG),
								MassText(Ct::MulPermil(Before.ReserveCapacityG, E->Factor)), FactorText(Allure->Factor) });
						else
							R.Effect = Ui("matrice.reserve_gain", { MassText(Before.ReserveCapacityG),
								MassText(Ct::MulPermil(Before.ReserveCapacityG, E->Factor)) });
					}
					else if (E->Stat == Ct::ToolStat::TransitSpeed)
					{
						R.Effect = Ui("matrice.modif", { ToolName(E->Tool), Ui("stat.allure"), FactorText(E->Factor) });
					}
					else
					{
						// Valeur de départ : l'outil tel qu'il sera après les améliorations
						// encore à acheter avant celle-ci (poils 1 avant poils 2).
						const Ct::ToolSpec Before = SpecAfterPrerequisites(LastMatrix, N, C->Effective, E->Tool);
						Ct::ToolSpec After = Before;
						if (E->Stat == Ct::ToolStat::Width) After.WidthMm = static_cast<Ct::LengthMm>(Ct::MulPermil(After.WidthMm, E->Factor));
						else After.HeadSpeedMmPerS = static_cast<Ct::SpeedMmPerS>(Ct::MulPermil(After.HeadSpeedMmPerS, E->Factor));
						R.Effect = Ui("matrice.debit_gain", { RateText(Before.ThroughputMm2PerS()), RateText(After.ThroughputMm2PerS()) });
					}
				}
			}

			if (N.State == Ct::MatrixNodeState::Purchased)
			{
				R.Status = Ui("matrice.acquis");
				R.StatusTone = Tone::Good;
			}
			else if (R.bPending)
			{
				R.Status = Ui("matrice.en_cours");
				R.StatusTone = Tone::Accent;
			}
			else if (N.State == Ct::MatrixNodeState::Locked)
			{
				std::vector<VisorText> Needs;
				for (Ct::MatrixNodeId Req : N.Requires)
				{
					const int RI = FindMatrixIndex(Req);
					if (RI >= 0 && LastMatrix[static_cast<size_t>(RI)].State != Ct::MatrixNodeState::Purchased)
						Needs.push_back(NodeName(LastMatrix[static_cast<size_t>(RI)], Table));
				}
				R.Status = Ui("matrice.verrouille", { Join("fmt.liste", Needs) });
				R.StatusTone = Tone::Dim;
			}
			else if (!R.bAffordable)
			{
				R.Status = Ui("matrice.manque", { CostText(Lack) });
				R.StatusTone = Tone::Warning;
			}
			else
			{
				R.StatusTone = Tone::Good;
			}

			if (R.bHighlighted) M.Highlighted = static_cast<int>(M.Rows.size());
			if (R.bSelected) M.Selected = static_cast<int>(M.Rows.size());
			Sig = Mix(Sig, (static_cast<uint64_t>(N.Node) << 8) | static_cast<uint64_t>(N.State));
			M.Rows.push_back(std::move(R));
		}
		Sig = Mix(Sig, static_cast<uint64_t>(M.Highlighted + 1));
		Sig = Mix(Sig, static_cast<uint64_t>(M.Selected + 1));
		M.Signature = Sig;

		if (M.Selected >= 0)
		{
			const MatrixRow& S = M.Rows[static_cast<size_t>(M.Selected)];
			M.bCanBuySelected = S.bAffordable && !S.bPending;
			M.SelectedStatus = S.Status;
		}
	}

	void VisorModel::BuildHints(const VisorInputs& In, VisorFrame& F)
	{
		if (bMatrixOpen)
		{
			F.KeyHint = Ui("matrice.fermer", { In.Keys.Visor });
			return;
		}
		if (In.bHasTool && In.bDepotInReach && In.Tool.ReserveG > 0)
		{
			F.KeyHint = Ui("aide.vider", { In.Keys.Interact });
			return;
		}
		const bool bNothingCleaned = (In.bHasTeam ? In.TeamCleanedCm2 == 0 : true) && (In.bHasTool ? In.Tool.PlayerCleanedCm2 == 0 : true);
		if ((In.bHasTeam || In.bHasTool) && bNothingCleaned)
		{
			F.KeyHint = Ui("aide.nettoyer", { In.Keys.Primary });
			return;
		}
		if (In.bHasEconomy)
		{
			const int Next = PickNextPurchase(In.Matrix, In.Wallet, In.Objective.bValid ? In.Objective.TargetTool : Ct::ToolId::None,
				In.Objective.bValid ? In.Objective.TargetMachine : Ct::MachineId::None);
			if (Next >= 0 && IsZero(Missing(In.Matrix[static_cast<size_t>(Next)].Cost, In.Wallet)))
			{
				F.KeyHint = Ui("aide.matrice", { In.Keys.Visor, NodeName(In.Matrix[static_cast<size_t>(Next)], Table) });
			}
		}
	}

	// --- Écran de la Matrice ---------------------------------------------------

	void VisorModel::ToggleMatrix()
	{
		if (bMatrixOpen)
		{
			CloseMatrix();
			return;
		}
		bMatrixOpen = true;
		bSelectOnNextUpdate = true;
		Actions = 1;
	}

	void VisorModel::CloseMatrix()
	{
		bMatrixOpen = false;
	}

	bool VisorModel::SelectNode(Ct::MatrixNodeId Node)
	{
		++Actions;
		if (FindMatrixIndex(Node) < 0) return false;
		SelectedNode = Node;
		bSelectOnNextUpdate = false;
		return true;
	}

	bool VisorModel::ConfirmPurchase(uint32_t Seq, Ct::TxRequest& Out)
	{
		++Actions;
		if (!bMatrixOpen || Seq == 0 || PendingNode != 0) return false;
		if (bSelectOnNextUpdate)
		{
			// Ouvert et confirmé avant la mise à jour suivante : le prochain achat conseillé.
			const int Next = PickNextPurchase(LastMatrix, LastWallet, LastTargetTool, LastTargetMachine);
			const int Sel = FindMatrixIndex(SelectedNode);
			if (Sel < 0 && Next >= 0) SelectedNode = LastMatrix[static_cast<size_t>(Next)].Node;
		}
		const int I = FindMatrixIndex(SelectedNode);
		if (I < 0) return false;
		const Ct::MatrixNodeView& N = LastMatrix[static_cast<size_t>(I)];
		if (N.State != Ct::MatrixNodeState::Available || !IsZero(Missing(N.Cost, LastWallet))) return false;
		Out = Ct::TxRequest();
		Out.Id.Player = LocalPlayer;
		Out.Id.Seq = Seq;
		Out.Kind = Ct::TxKind::Purchase;
		Out.Target = N.Node;
		Out.Quantity = 1;
		Out.TimeMs = ClockMs;
		PendingNode = N.Node;
		PendingSinceMs = ClockMs;
		return true;
	}

	bool VisorModel::CanEquip(Ct::ToolId Tool) const
	{
		const ToolChoice* C = FindTool(LastTools, LastNumTools, Tool);
		return C && C->bUnlocked;
	}
}
