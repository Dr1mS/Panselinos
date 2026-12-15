// Pansélinos - simulateur de progression de l'ère 0 (lot E0-5)
#include "PsEconomyStub.h"

namespace Pan::ProgSim
{
	EconomyStub::EconomyStub(const Balance& InBalance)
		: Bal(InBalance), Purchased(InBalance.Matrix.size(), false)
	{
	}

	C::TxRecord EconomyStub::Submit(const C::TxRequest& Request)
	{
		auto It = Processed.find(Request.Id.Key());
		if (It != Processed.end())
			return It->second; // idempotence : rien ne change
		C::TxRecord Rec = Process(Request);
		Processed[Request.Id.Key()] = Rec;
		return Rec;
	}

	C::TxRecord EconomyStub::Process(const C::TxRequest& Request)
	{
		C::TxRecord Rec;
		Rec.Request = Request;
		auto Refuse = [&](C::TxStatus Status) { Rec.Status = Status; return Rec; };
		if (!Request.Id.IsValid())
			return Refuse(C::TxStatus::InvalidQuantity);

		switch (Request.Kind)
		{
		case C::TxKind::Sale:
		{
			if (Request.Target != uint32_t(C::ProductId::RawDust))
				return Refuse(C::TxStatus::UnknownTarget);
			if (Request.Quantity <= 0)
				return Refuse(C::TxStatus::InvalidQuantity);
			int64_t Milli = SaleCarryMilli + Request.Quantity * Bal.RawDustPriceCreditsPerKg;
			Rec.Delta[C::Currency::Credits] = Milli / 1000;
			SaleCarryMilli = Milli % 1000;
			break;
		}
		case C::TxKind::Purchase:
		{
			int Index = -1;
			for (size_t I = 0; I < Bal.Matrix.size(); ++I)
				if (Bal.Matrix[I].Id == Request.Target)
					Index = static_cast<int>(I);
			if (Index < 0)
				return Refuse(C::TxStatus::UnknownTarget);
			const MatrixNodeBalance& Node = Bal.Matrix[size_t(Index)];
			if (Purchased[size_t(Index)])
				return Refuse(C::TxStatus::AlreadyOwned);
			for (const std::string& R : Node.Requires)
				if (!Purchased[size_t(Bal.FindNode(R))])
					return Refuse(C::TxStatus::Locked);
			for (int Cur = 0; Cur < C::kNumCurrencies; ++Cur)
				if (Balances.Values[Cur] < Node.Cost.Values[Cur])
					return Refuse(C::TxStatus::InsufficientFunds);
			for (int Cur = 0; Cur < C::kNumCurrencies; ++Cur)
				Rec.Delta.Values[Cur] = -Node.Cost.Values[Cur];
			Purchased[size_t(Index)] = true;
			break;
		}
		case C::TxKind::Scan:
		{
			if (Request.Target == 0)
				return Refuse(C::TxStatus::UnknownTarget);
			if (Scanned.count(Request.Target))
				return Refuse(C::TxStatus::AlreadyScanned);
			Scanned.insert(Request.Target);
			Rec.Delta[C::Currency::Heritage] = Bal.DossiersPerScan;
			break;
		}
		case C::TxKind::Certification:
		{
			if (Request.Id.Player != C::kNoPlayer)
				return Refuse(C::TxStatus::NotAuthority); // émise par l'hôte seulement
			if (Request.Quantity < 0 || Bal.Cm2PerCertificationPoint <= 0)
				return Refuse(C::TxStatus::InvalidQuantity);
			int64_t Total = CertificationCarryCm2 + Request.Quantity;
			Rec.Delta[C::Currency::Certification] = Total / Bal.Cm2PerCertificationPoint;
			CertificationCarryCm2 = Total % Bal.Cm2PerCertificationPoint;
			break;
		}
		default:
			return Refuse(C::TxStatus::UnknownTarget);
		}
		for (int Cur = 0; Cur < C::kNumCurrencies; ++Cur)
			Balances.Values[Cur] += Rec.Delta.Values[Cur];
		Rec.LedgerIndex = ++LedgerSize;
		return Rec;
	}

	C::WalletView EconomyStub::GetWallet() const
	{
		C::WalletView W;
		W.Balances = Balances;
		W.LedgerSize = LedgerSize;
		return W;
	}

	void EconomyStub::GetMatrix(std::vector<C::MatrixNodeView>& Out) const
	{
		Out.clear();
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
		{
			const MatrixNodeBalance& N = Bal.Matrix[I];
			C::MatrixNodeView V;
			V.Node = N.Id;
			V.Key = N.Key;
			V.Cost = N.Cost;
			V.Effects = N.Effects;
			bool Ready = true;
			for (const std::string& R : N.Requires)
			{
				int Ri = Bal.FindNode(R);
				V.Requires.push_back(Bal.Matrix[size_t(Ri)].Id);
				Ready = Ready && Purchased[size_t(Ri)];
			}
			V.State = Purchased[I] ? C::MatrixNodeState::Purchased : Ready ? C::MatrixNodeState::Available : C::MatrixNodeState::Locked;
			Out.push_back(V);
		}
	}

	C::ToolModifiers EconomyStub::GetToolModifiers(C::ToolId Tool) const
	{
		C::ToolModifiers M;
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
			if (Purchased[I])
				for (const C::MatrixEffect& E : Bal.Matrix[I].Effects)
					if (E.Kind == C::MatrixEffectKind::ToolModifier && E.Tool == Tool)
						M.Compose(E.Stat, E.Factor);
		return M;
	}

	bool EconomyStub::IsToolUnlocked(C::ToolId Tool) const
	{
		if (Tool == C::ToolId::None)
			return false;
		if (Bal.Tool(Tool).bUnlockedAtStart)
			return true;
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
			if (Purchased[I])
				for (const C::MatrixEffect& E : Bal.Matrix[I].Effects)
					if (E.Kind == C::MatrixEffectKind::UnlockTool && E.Tool == Tool)
						return true;
		return false;
	}

	bool EconomyStub::IsMachineUnlocked(C::MachineId Machine) const
	{
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
			if (Purchased[I])
				for (const C::MatrixEffect& E : Bal.Matrix[I].Effects)
					if (E.Kind == C::MatrixEffectKind::UnlockMachine && E.Machine == Machine)
						return true;
		return false;
	}

	C::PlayerModifiers EconomyStub::GetPlayerModifiers() const
	{
		// Ordre du catalogue, comme E0-4 (composition entière, plafonnée).
		C::PlayerModifiers M;
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
			if (Purchased[I])
				for (const C::MatrixEffect& E : Bal.Matrix[I].Effects)
					if (E.Kind == C::MatrixEffectKind::PlayerModifier)
						M.Compose(E.Player, E.Factor);
		return M;
	}

	bool EconomyStub::IsFeatureUnlocked(C::FeatureId Feature) const
	{
		for (size_t I = 0; I < Bal.Matrix.size(); ++I)
			if (Purchased[I])
				for (const C::MatrixEffect& E : Bal.Matrix[I].Effects)
					if (E.Kind == C::MatrixEffectKind::UnlockFeature && E.Feature == Feature)
						return true;
		return false;
	}

	uint64_t EconomyStub::StateHash() const
	{
		uint64_t H = C::kFnvOffset;
		for (int Cur = 0; Cur < C::kNumCurrencies; ++Cur)
			H = C::HashU64(H, uint64_t(Balances.Values[Cur]));
		H = C::HashU64(H, LedgerSize);
		for (size_t I = 0; I < Purchased.size(); ++I)
			H = C::HashU64(H, Purchased[I] ? Bal.Matrix[I].Id : 0u);
		for (uint32_t S : Scanned)
			H = C::HashU64(H, S);
		H = C::HashU64(H, uint64_t(CertificationCarryCm2));
		H = C::HashU64(H, uint64_t(SaleCarryMilli));
		return H;
	}

	C::TxRecord EconomyStub::CertifyCleanedArea(C::AreaCm2 Cm2, C::GameTimeMs TimeMs)
	{
		C::TxRequest Rq;
		Rq.Id = { C::kNoPlayer, ++HostSeq };
		Rq.Kind = C::TxKind::Certification;
		Rq.Quantity = Cm2;
		Rq.TimeMs = TimeMs;
		return Submit(Rq);
	}
}
