// Pansélinos - Économie de l'ère 0 (lot E0-4)
// La Vérité de l'économie (voir PanEconomyAuthority.h). Entiers seulement.
#include "Economy/PanEconomyAuthority.h"

#include <limits>

namespace Pan::Economy
{
	namespace
	{
		constexpr int64_t kInt64Max = std::numeric_limits<int64_t>::max();

		/** A + B sans débordement (A, B >= 0). */
		bool AddChecked(int64_t A, int64_t B, int64_t& Out)
		{
			if (B > 0 && A > kInt64Max - B) return false;
			Out = A + B;
			return true;
		}

		int ToolIndex(ToolId T)
		{
			for (int I = 0; I < kNumEra0Tools; ++I)
			{
				if (kEra0Tools[I] == T) return I;
			}
			return -1;
		}

		bool SameDelta(const CurrencyAmounts& A, const CurrencyAmounts& B)
		{
			for (int C = 0; C < kNumCurrencies; ++C)
			{
				if (A.Values[C] != B.Values[C]) return false;
			}
			return true;
		}
	}

	uint64_t HashTxRecord(uint64_t H, const TxRecord& R)
	{
		H = HashU64(H, R.LedgerIndex);
		H = HashU64(H, R.Request.Id.Key());
		H = HashU64(H, uint64_t(R.Request.Kind));
		H = HashU64(H, R.Request.Target);
		H = HashU64(H, uint64_t(R.Request.Quantity));
		H = HashU64(H, uint64_t(R.Request.TimeMs));
		H = HashU64(H, uint64_t(R.Status));
		for (Amount A : R.Delta.Values) H = HashU64(H, uint64_t(A));
		return H;
	}

	const char* TxStatusName(TxStatus Status)
	{
		switch (Status)
		{
		case TxStatus::Accepted: return "accepte";
		case TxStatus::StaleSequence: return "sequence_perimee";
		case TxStatus::InsufficientFunds: return "fonds_insuffisants";
		case TxStatus::Locked: return "verrouille";
		case TxStatus::AlreadyOwned: return "deja_achete";
		case TxStatus::AlreadyScanned: return "deja_scanne";
		case TxStatus::UnknownTarget: return "cible_inconnue";
		case TxStatus::InvalidQuantity: return "quantite_invalide";
		case TxStatus::NotAuthority: return "pas_autorite";
		default: return "inconnu";
		}
	}

	EconomyAuthority::EconomyAuthority(const EconomyCatalog& InCatalog, const EconomyOptions& InOptions)
		: Catalog(InCatalog)
		, Options(InOptions)
	{
		if (Options.DedupWindow == 0) Options.DedupWindow = 1;
		ResetState();
	}

	void EconomyAuthority::ResetState()
	{
		Balances = CurrencyAmounts();
		Owned.clear();
		Scanned.clear();
		SaleCarryMilliCredits.clear();
		CertificationCarryCm2 = 0;
		HostSeq = 0;
		Ledger.clear();
		LedgerDigest = kFnvOffset;
		Channels.clear();
		RecomputeDerived();
	}

	void EconomyAuthority::RecomputeDerived()
	{
		for (int I = 0; I < kNumEra0Tools; ++I)
		{
			Mods[I] = ToolModifiers();
			ToolUnlocked[I] = Catalog.Tools[I].bUnlockedAtStart;
		}
		Machines.clear();
		PlayerMods = PlayerModifiers();
		Features = 0;
		// Ordre du catalogue : la composition entière (troncature au millième)
		// ne dépend ainsi ni de l'ordre des achats ni d'un chargement.
		for (const MatrixNodeDef& N : Catalog.Nodes)
		{
			if (!Owned.count(N.Id)) continue;
			for (const MatrixEffect& E : N.Effects)
			{
				const int T = ToolIndex(E.Tool);
				switch (E.Kind)
				{
				case MatrixEffectKind::UnlockTool:
					if (T >= 0) ToolUnlocked[T] = true;
					break;
				case MatrixEffectKind::ToolModifier:
					if (T >= 0) Mods[T].Compose(E.Stat, E.Factor);
					break;
				case MatrixEffectKind::UnlockMachine:
					Machines.insert(E.Machine);
					break;
				case MatrixEffectKind::PlayerModifier:
					PlayerMods.Compose(E.Player, E.Factor);
					break;
				case MatrixEffectKind::UnlockFeature:
					Features |= FeatureBit(E.Feature);
					break;
				}
			}
		}
	}

	TxStatus EconomyAuthority::Evaluate(const TxRequest& Request, CurrencyAmounts& OutDelta, int64_t& OutNewCarry) const
	{
		OutDelta = CurrencyAmounts();
		OutNewCarry = 0;
		switch (Request.Kind)
		{
		case TxKind::Sale:
		{
			const ProductDef* P = Catalog.FindProduct(static_cast<ProductId>(Request.Target));
			if (!P) return TxStatus::UnknownTarget;
			if (Request.Quantity <= 0) return TxStatus::InvalidQuantity;
			auto It = SaleCarryMilliCredits.find(Request.Target);
			const int64_t Carry = It == SaleCarryMilliCredits.end() ? 0 : It->second;
			// Milli-Crédits = reste + g × prix au kg (1 Crédit/kg = 1 milli-Crédit/g).
			const int64_t Price = P->PriceCreditsPerKg;
			if (Price > 0 && Request.Quantity > (kInt64Max - Carry) / Price) return TxStatus::InvalidQuantity;
			const int64_t Milli = Carry + Request.Quantity * Price;
			const int64_t Credits = Milli / 1000;
			int64_t NewBalance = 0;
			if (!AddChecked(Balances[Currency::Credits], Credits, NewBalance)) return TxStatus::InvalidQuantity;
			OutDelta[Currency::Credits] = Credits;
			OutNewCarry = Milli % 1000;
			return TxStatus::Accepted;
		}
		case TxKind::Purchase:
		{
			const MatrixNodeDef* N = Catalog.FindNode(Request.Target);
			if (!N || Request.Target == 0) return TxStatus::UnknownTarget;
			if (Request.Quantity != 1) return TxStatus::InvalidQuantity;
			if (Owned.count(N->Id)) return TxStatus::AlreadyOwned;
			for (MatrixNodeId Q : N->Requires)
			{
				if (!Owned.count(Q)) return TxStatus::Locked;
			}
			for (int C = 0; C < kNumCurrencies; ++C)
			{
				if (Balances.Values[C] < N->Cost.Values[C]) return TxStatus::InsufficientFunds;
			}
			for (int C = 0; C < kNumCurrencies; ++C) OutDelta.Values[C] = -N->Cost.Values[C];
			return TxStatus::Accepted;
		}
		case TxKind::Scan:
		{
			if (Request.Target == 0) return TxStatus::UnknownTarget;
			if (bHasHeritageList && !HeritageObjects.count(Request.Target)) return TxStatus::UnknownTarget;
			if (Request.Quantity != 1) return TxStatus::InvalidQuantity;
			if (Scanned.count(Request.Target)) return TxStatus::AlreadyScanned;
			int64_t NewBalance = 0;
			if (!AddChecked(Balances[Currency::Heritage], Catalog.DossiersPerScan, NewBalance)) return TxStatus::InvalidQuantity;
			OutDelta[Currency::Heritage] = Catalog.DossiersPerScan;
			return TxStatus::Accepted;
		}
		case TxKind::Build:
		{
			// Achat répétable d'un bâtiment du hub (contrats v1.2, lot E0-22) : le
			// coût est celui du catalogue (Data/Balance/hub_ere0.json), jamais un
			// montant venu du client ; ce qui se construit, c'est le QG qui le décide.
			const BuildDef* B = Catalog.FindBuild(Request.Target);
			if (!B) return TxStatus::UnknownTarget;
			if (Request.Quantity != 1) return TxStatus::InvalidQuantity;
			for (int C = 0; C < kNumCurrencies; ++C)
			{
				if (Balances.Values[C] < B->Cost.Values[C]) return TxStatus::InsufficientFunds;
			}
			for (int C = 0; C < kNumCurrencies; ++C) OutDelta.Values[C] = -B->Cost.Values[C];
			return TxStatus::Accepted;
		}
		case TxKind::Certification:
		{
			if (Request.Id.Player != kNoPlayer) return TxStatus::NotAuthority;
			if (Request.Target != 0 || Catalog.CertificationCm2PerPoint <= 0) return TxStatus::UnknownTarget;
			if (Request.Quantity <= 0) return TxStatus::InvalidQuantity;
			int64_t Total = 0;
			if (!AddChecked(CertificationCarryCm2, Request.Quantity, Total)) return TxStatus::InvalidQuantity;
			const int64_t Points = Total / Catalog.CertificationCm2PerPoint;
			int64_t NewBalance = 0;
			if (!AddChecked(Balances[Currency::Certification], Points, NewBalance)) return TxStatus::InvalidQuantity;
			OutDelta[Currency::Certification] = Points;
			OutNewCarry = Total % Catalog.CertificationCm2PerPoint;
			return TxStatus::Accepted;
		}
		default:
			return TxStatus::UnknownTarget;
		}
	}

	void EconomyAuthority::Commit(TxRecord& Record, int64_t NewCarry)
	{
		for (int C = 0; C < kNumCurrencies; ++C) Balances.Values[C] += Record.Delta.Values[C];
		switch (Record.Request.Kind)
		{
		case TxKind::Sale: SaleCarryMilliCredits[Record.Request.Target] = NewCarry; break;
		case TxKind::Certification: CertificationCarryCm2 = NewCarry; break;
		case TxKind::Purchase:
			Owned.insert(Record.Request.Target);
			RecomputeDerived();
			break;
		case TxKind::Scan: Scanned.insert(Record.Request.Target); break;
		default: break;
		}
		Record.LedgerIndex = uint64_t(Ledger.size()) + 1;
		Ledger.push_back(Record);
		LedgerDigest = HashTxRecord(LedgerDigest, Record);
	}

	void EconomyAuthority::Remember(const TxRecord& Record)
	{
		PlayerChannel& Ch = Channels[Record.Request.Id.Player];
		const uint32_t Seq = Record.Request.Id.Seq;
		Ch.Recent[Seq] = Record;
		if (Seq > Ch.MaxSeq) Ch.MaxSeq = Seq;
		if (Record.Request.Id.Player == kNoPlayer && Seq > HostSeq) HostSeq = Seq;
		if (Ch.MaxSeq > Options.DedupWindow)
		{
			const uint32_t Oldest = Ch.MaxSeq - Options.DedupWindow;  // séquences <= Oldest : oubliées
			Ch.Recent.erase(Ch.Recent.begin(), Ch.Recent.upper_bound(Oldest));
		}
	}

	void EconomyAuthority::Emit(GameEventType Type, const TxRequest& Request, int64_t Value, uint64_t Ref) const
	{
		if (!EventSink) return;
		GameEvent E;
		E.Type = Type;
		E.Player = Request.Id.Player;
		E.TimeMs = Request.TimeMs;
		E.Value = Value;
		E.Ref = Ref;
		EventSink->OnGameEvent(E);
	}

	TxRecord EconomyAuthority::Submit(const TxRequest& Request)
	{
		TxRecord Record;
		Record.Request = Request;
		if (!Options.bIsAuthority)
		{
			Record.Status = TxStatus::NotAuthority;
			return Record;
		}
		if (!Request.Id.IsValid())
		{
			Record.Status = TxStatus::StaleSequence;
			return Record;
		}
		auto ChIt = Channels.find(Request.Id.Player);
		if (ChIt != Channels.end())
		{
			auto Seen = ChIt->second.Recent.find(Request.Id.Seq);
			if (Seen != ChIt->second.Recent.end()) return Seen->second;  // doublon : issue d'origine, rien ne change
			const uint32_t MaxSeq = ChIt->second.MaxSeq;
			if (MaxSeq > Options.DedupWindow && Request.Id.Seq <= MaxSeq - Options.DedupWindow)
			{
				Record.Status = TxStatus::StaleSequence;
				return Record;
			}
		}

		int64_t NewCarry = 0;
		Record.Status = Evaluate(Request, Record.Delta, NewCarry);
		if (Record.Status != TxStatus::Accepted)
		{
			Record.Delta = CurrencyAmounts();
			Remember(Record);
			if (Request.Kind == TxKind::Purchase)
			{
				Emit(GameEventType::PurchaseRefused, Request, int64_t(Record.Status), Request.Target);
			}
			return Record;
		}

		bool ToolsBefore[kNumEra0Tools];
		for (int I = 0; I < kNumEra0Tools; ++I) ToolsBefore[I] = ToolUnlocked[I];
		const std::set<MachineId> MachinesBefore = Machines;

		Commit(Record, NewCarry);
		Remember(Record);

		if (Request.Kind == TxKind::Sale)
		{
			Emit(GameEventType::SaleCompleted, Request, Record.Delta[Currency::Credits], Request.Target);
		}
		else if (Request.Kind == TxKind::Purchase)
		{
			Emit(GameEventType::PurchaseCompleted, Request, -Record.Delta[Currency::Credits], Request.Target);
			for (int I = 0; I < kNumEra0Tools; ++I)
			{
				if (ToolUnlocked[I] && !ToolsBefore[I]) Emit(GameEventType::ToolUnlocked, Request, 0, uint64_t(kEra0Tools[I]));
			}
			for (MachineId M : Machines)
			{
				if (!MachinesBefore.count(M)) Emit(GameEventType::MachineUnlocked, Request, 0, uint64_t(M));
			}
		}
		return Record;
	}

	TxRecord EconomyAuthority::SubmitAsHost(TxKind Kind, uint32_t Target, int64_t Quantity, GameTimeMs TimeMs)
	{
		TxRequest R;
		R.Id.Player = kNoPlayer;
		R.Id.Seq = HostSeq + 1;
		R.Kind = Kind;
		R.Target = Target;
		R.Quantity = Quantity;
		R.TimeMs = TimeMs;
		TxRecord Out = Submit(R);
		if (Out.Status == TxStatus::NotAuthority) return Out;
		if (HostSeq < R.Id.Seq) HostSeq = R.Id.Seq;
		return Out;
	}

	TxRecord EconomyAuthority::CertifyCleanedArea(AreaCm2 Cm2, GameTimeMs TimeMs)
	{
		return SubmitAsHost(TxKind::Certification, 0, Cm2, TimeMs);
	}

	void EconomyAuthority::SetHeritageObjects(const std::vector<HeritageObjectId>& Objects)
	{
		bHasHeritageList = true;
		HeritageObjects.clear();
		for (HeritageObjectId O : Objects)
		{
			if (O != 0) HeritageObjects.insert(O);
		}
	}

	bool EconomyAuthority::ApplyReplicated(const TxRecord& Record)
	{
		if (!Record.IsAccepted()) return false;
		if (Record.LedgerIndex != uint64_t(Ledger.size()) + 1) return false;
		if (!Record.Request.Id.IsValid()) return false;
		CurrencyAmounts Delta;
		int64_t NewCarry = 0;
		if (Evaluate(Record.Request, Delta, NewCarry) != TxStatus::Accepted) return false;
		if (!SameDelta(Delta, Record.Delta)) return false;
		TxRecord Copy = Record;
		Commit(Copy, NewCarry);
		Remember(Copy);
		return true;
	}

	WalletView EconomyAuthority::GetWallet() const
	{
		WalletView W;
		W.Balances = Balances;
		W.LedgerSize = Ledger.size();
		return W;
	}

	void EconomyAuthority::GetMatrix(std::vector<MatrixNodeView>& Out) const
	{
		Out.clear();
		Out.reserve(Catalog.Nodes.size());
		for (const MatrixNodeDef& N : Catalog.Nodes)
		{
			MatrixNodeView V;
			V.Node = N.Id;
			V.Key = N.Key;
			V.Cost = N.Cost;
			V.Requires = N.Requires;
			V.Effects = N.Effects;
			if (Owned.count(N.Id)) V.State = MatrixNodeState::Purchased;
			else
			{
				V.State = MatrixNodeState::Available;
				for (MatrixNodeId Q : N.Requires)
				{
					if (!Owned.count(Q)) { V.State = MatrixNodeState::Locked; break; }
				}
			}
			Out.push_back(std::move(V));
		}
	}

	ToolModifiers EconomyAuthority::GetToolModifiers(ToolId Tool) const
	{
		const int T = ToolIndex(Tool);
		return T < 0 ? ToolModifiers() : Mods[T];
	}

	bool EconomyAuthority::IsToolUnlocked(ToolId Tool) const
	{
		const int T = ToolIndex(Tool);
		return T >= 0 && ToolUnlocked[T];
	}

	bool EconomyAuthority::IsMachineUnlocked(MachineId Machine) const
	{
		return Machines.count(Machine) != 0;
	}

	CurrencyAmounts EconomyAuthority::MissingFor(MatrixNodeId Node) const
	{
		CurrencyAmounts Missing;
		const MatrixNodeDef* N = Catalog.FindNode(Node);
		if (!N) return Missing;
		for (int C = 0; C < kNumCurrencies; ++C)
		{
			const Amount Gap = N->Cost.Values[C] - Balances.Values[C];
			Missing.Values[C] = Gap > 0 ? Gap : 0;
		}
		return Missing;
	}

	ToolSpec EconomyAuthority::GetEffectiveToolSpec(ToolId Tool) const
	{
		const ToolDef* T = Catalog.FindTool(Tool);
		if (!T) return ToolSpec();
		return ApplyModifiers(T->Base, GetToolModifiers(Tool));
	}

	uint64_t EconomyAuthority::StateHash() const
	{
		uint64_t H = kFnvOffset;
		H = HashU64(H, 0x314F4345ull);  // « ECO1 »
		H = HashU64(H, Catalog.Fingerprint);
		for (Amount A : Balances.Values) H = HashU64(H, uint64_t(A));
		H = HashU64(H, Ledger.size());
		H = HashU64(H, LedgerDigest);
		H = HashU64(H, Owned.size());
		for (MatrixNodeId N : Owned) H = HashU64(H, N);
		H = HashU64(H, Scanned.size());
		for (HeritageObjectId O : Scanned) H = HashU64(H, O);
		H = HashU64(H, SaleCarryMilliCredits.size());
		for (const auto& C : SaleCarryMilliCredits)
		{
			H = HashU64(H, C.first);
			H = HashU64(H, uint64_t(C.second));
		}
		H = HashU64(H, uint64_t(CertificationCarryCm2));
		return H;
	}

	bool EconomyAuthority::ReplayLedger(const EconomyCatalog& InCatalog, const std::vector<TxRecord>& Records,
		EconomyAuthority& OutEconomy, std::string& OutError)
	{
		EconomyAuthority Fresh(InCatalog);
		for (size_t I = 0; I < Records.size(); ++I)
		{
			const TxRecord& Want = Records[I];
			const TxRecord Got = Fresh.Submit(Want.Request);
			if (!Got.IsAccepted() || Got.LedgerIndex != Want.LedgerIndex || !SameDelta(Got.Delta, Want.Delta))
			{
				OutError = "écart au rang " + std::to_string(I + 1) + " : " + TxStatusName(Got.Status)
					+ ", rang " + std::to_string(Got.LedgerIndex) + " au lieu de " + std::to_string(Want.LedgerIndex);
				return false;
			}
		}
		OutEconomy = Fresh;
		return true;
	}
}
