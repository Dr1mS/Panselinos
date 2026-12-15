// Pansélinos - QG évolutif (lot E0-18)
// Autorité du QG : états, capsules, modules, dépôts avancés, casiers.
#include "Hq/PanHq.h"

#include "../GroundPatch/PanFloatModel.h"

#include <algorithm>
#include <cstring>
#include <string>

// Positions des modules et des capsules : même résultat sur chaque PC, même si
// Unreal compile ce fichier en /fp:fast (empreinte comparée par la CI).
PAN_FP_STRICT_BEGIN

namespace Pan::Hq
{
	DepotId ForwardDepotId(uint32_t Rank)
	{
		const std::string Key = "depot_avance_" + std::to_string(Rank);
		return KeyToId(Key.c_str());
	}

	const char* HqEventName(HqEventType Type)
	{
		switch (Type)
		{
		case HqEventType::StageReached: return "qg_etape";
		case HqEventType::CapsuleQueued: return "capsule_en_attente";
		case HqEventType::CapsuleDescending: return "capsule_descend";
		case HqEventType::CapsuleLanded: return "capsule_posee";
		case HqEventType::NodeDelivered: return "livraison";
		case HqEventType::SlotNeedsCleaning: return "emplacement_a_nettoyer";
		case HqEventType::ModuleBuilt: return "module_construit";
		case HqEventType::BeaconPlaced: return "balise_posee";
		case HqEventType::ForwardDepotOpened: return "depot_avance_ouvert";
		case HqEventType::LockerAssigned: return "casier_attribue";
		case HqEventType::AgencyFull: return "agence_complete";
		default: return nullptr;
		}
	}

	GameEvent HqEventToGameEvent(const HqEvent& Event)
	{
		GameEvent Out;
		if (!HqEventName(Event.Type)) return Out;
		Out.Type = static_cast<GameEventType>(89 + static_cast<int>(Event.Type));
		Out.Player = Event.Player;
		Out.TimeMs = Event.TimeMs;
		Out.Value = Event.Value;
		Out.Ref = Event.Ref;
		Out.bHasWhere = Event.bHasWhere;
		Out.Where = Event.Where;
		return Out;
	}

	void HqEventRelay::OnHqEvent(const HqEvent& Event)
	{
		if (!Sink) return;
		const GameEvent E = HqEventToGameEvent(Event);
		if (E.Type != GameEventType::None) Sink->OnGameEvent(E);
	}

	HqAuthority::HqAuthority(const HqData& InData, IHqEventSink* InEvents)
		: Cfg(InData), Events(InEvents)
	{
	}

	void HqAuthority::Emit(HqEventType Type, PlayerId Player, GameTimeMs NowMs, int64_t Value, uint64_t Ref, const Vec3d* Where)
	{
		if (!Events) return;
		HqEvent E;
		E.Type = Type;
		E.Player = Player;
		E.TimeMs = NowMs;
		E.Value = Value;
		E.Ref = Ref;
		if (Where)
		{
			E.bHasWhere = true;
			E.Where = *Where;
		}
		Events->OnHqEvent(E);
	}

	// ------------------------------------------------------------------------
	// Lecture.
	// ------------------------------------------------------------------------

	const HqSite* HqAuthority::FindHq(HqId Hq) const
	{
		for (const HqSite& S : SitesList) if (S.Id == Hq) return &S;
		return nullptr;
	}

	HqSite* HqAuthority::FindHqMut(HqId Hq)
	{
		for (HqSite& S : SitesList) if (S.Id == Hq) return &S;
		return nullptr;
	}

	ModuleRecord* HqAuthority::FindRecord(HqSite& Site, HqKey Slot)
	{
		for (ModuleRecord& R : Site.Modules) if (R.Slot == Slot) return &R;
		return nullptr;
	}

	const LockerRecord* HqAuthority::LockerOf(PlayerId Player) const
	{
		for (const LockerRecord& L : LockerList) if (L.Player == Player) return &L;
		return nullptr;
	}

	uint32_t HqAuthority::LockerCapacity(HqId Hq) const
	{
		const HqSite* Site = FindHq(Hq);
		if (!Site) return 0;
		uint32_t Capacity = Cfg.LockersPerHq;
		for (const ModuleRecord& R : Site->Modules)
		{
			if (R.State != ModuleState::Built) continue;
			if (const ModuleDef* M = Cfg.FindModule(R.Module)) Capacity += M->Lockers;
		}
		return Capacity;
	}

	uint32_t HqAuthority::LockersUsed(HqId Hq) const
	{
		uint32_t N = 0;
		for (const LockerRecord& L : LockerList) if (L.Hq == Hq) ++N;
		return N;
	}

	HqStage HqAuthority::TeamStage() const
	{
		HqStage Best = HqStage::None;
		for (const HqSite& S : SitesList) if (S.Stage > Best) Best = S.Stage;
		return Best;
	}

	bool HqAuthority::IsNodeDelivered(MatrixNodeId Node) const
	{
		if (!Cfg.bToolOnLanding || !Cfg.FindCapsule(Node)) return true;
		return std::binary_search(Delivered.begin(), Delivered.end(), Node);
	}

	void HqAuthority::GetSalePoints(std::vector<SalePoint>& Out) const
	{
		Out.clear();
		for (size_t I = 0; I < SitesList.size(); ++I)
		{
			Out.push_back(SalePoint{ HqDepots[I], true, SitesList[I].Id, SitesList[I].Origin });
		}
		for (const ForwardDepot& D : Depots)
		{
			if (D.bOpen) Out.push_back(SalePoint{ D.Depot, false, D.Hq, D.Where });
		}
	}

	Vec3d HqAuthority::LocalToWorld(const HqSite& Site, int32_t EastCm, int32_t NorthCm) const
	{
		Vec3d East, North, Up;
		LocalFrameAt(Site.Origin, East, North, Up);
		const double E = EastCm / 100.0;
		const double N = NorthCm / 100.0;
		return Vec3d{ Site.Origin.X + E * East.X + N * North.X, Site.Origin.Y + E * East.Y + N * North.Y, Site.Origin.Z + E * East.Z + N * North.Z };
	}

	Vec3d HqAuthority::SlotWorld(const HqSite& Site, const SlotDef& Slot) const
	{
		return LocalToWorld(Site, Slot.EastCm, Slot.NorthCm);
	}

	double HqAuthority::CapsuleAltitudeM(const Capsule& Cap, GameTimeMs NowMs) const
	{
		const double H = static_cast<double>(Cfg.DescentAltitudeM);
		if (Cap.State == CapsuleState::Queued) return H;
		if (Cap.State != CapsuleState::Descending) return 0.0;
		const GameTimeMs Span = Cap.LandMs - Cap.DepartMs;
		if (Span <= 0 || NowMs >= Cap.LandMs) return 0.0;
		if (NowMs <= Cap.DepartMs) return H;
		const double S = static_cast<double>(NowMs - Cap.DepartMs) / static_cast<double>(Span);
		return H * (1.0 - S) * (1.0 - S);
	}

	// ------------------------------------------------------------------------
	// QG et états.
	// ------------------------------------------------------------------------

	HqId HqAuthority::AddHq(const std::string& Key, const Vec3d& Origin, DepotId HqDepot, GameTimeMs NowMs)
	{
		const HqId Id = KeyToId(Key.c_str());
		if (Key.empty() || FindHq(Id)) return 0;
		HqSite Site;
		Site.Id = Id;
		Site.Key = Key;
		Site.Origin = Origin;
		Site.Stage = HqStage::None;
		Site.FoundedMs = NowMs;
		for (const SlotDef& S : Cfg.Slots)
		{
			ModuleRecord R;
			R.Slot = S.Id;
			R.Module = S.Module;
			if (S.bInitial)
			{
				R.State = ModuleState::Built;
				R.BuiltMs = NowMs;
				R.LastCleanPermil = 1000;
			}
			Site.Modules.push_back(R);
		}
		SitesList.push_back(Site);
		HqDepots.push_back(HqDepot);
		RefreshStage(SitesList.back(), NowMs);
		AssignWaiting(NowMs);
		return Id;
	}

	void HqAuthority::RefreshStage(HqSite& Site, GameTimeMs NowMs)
	{
		HqStage Best = Site.Stage;
		for (const ModuleRecord& R : Site.Modules)
		{
			if (R.State != ModuleState::Built) continue;
			const ModuleDef* M = Cfg.FindModule(R.Module);
			if (M && M->Stage > Best) Best = M->Stage;
		}
		if (Best == Site.Stage) return;
		Site.Stage = Best;
		Emit(HqEventType::StageReached, kNoPlayer, NowMs, static_cast<int64_t>(Best), Site.Id, &Site.Origin);
	}

	int HqAuthority::FindFreeSlot(const HqSite& Site, HqKey Module) const
	{
		for (size_t I = 0; I < Site.Modules.size(); ++I)
		{
			const ModuleRecord& R = Site.Modules[I];
			if (R.Module == Module && R.State == ModuleState::Planned && !Cfg.Slots[I].bInitial) return static_cast<int>(I);
		}
		return -1;
	}

	// ------------------------------------------------------------------------
	// Capsules.
	// ------------------------------------------------------------------------

	bool HqAuthority::PadBusy(HqId Hq, HqKey Pad) const
	{
		for (const Capsule& C : CapsuleList)
		{
			if (C.Hq == Hq && C.Pad == Pad && (C.State == CapsuleState::Descending || C.State == CapsuleState::Landed)) return true;
		}
		return false;
	}

	bool HqAuthority::TryDepart(Capsule& Cap, GameTimeMs NowMs)
	{
		if (Cap.State != CapsuleState::Queued) return false;
		if (Cap.DepotRank == 0)
		{
			const HqSite* Site = FindHq(Cap.Hq);
			if (!Site) return false;
			const PadDef* Free = nullptr;
			for (const PadDef& P : Cfg.Pads)
			{
				if (Site->Stage >= P.MinStage && !PadBusy(Cap.Hq, P.Id))
				{
					Free = &P;
					break;
				}
			}
			if (!Free) return false;
			Cap.Pad = Free->Id;
			Cap.LandAt = LocalToWorld(*Site, Free->EastCm, Free->NorthCm);
		}
		Cap.State = CapsuleState::Descending;
		Cap.DepartMs = NowMs;
		Cap.LandMs = NowMs + Cfg.DescentMs;
		Emit(HqEventType::CapsuleDescending, Cap.By, NowMs, Cap.LandMs, Cap.Id, &Cap.LandAt);
		return true;
	}

	uint32_t HqAuthority::OnMatrixPurchase(MatrixNodeId Node, PlayerId Buyer, GameTimeMs NowMs)
	{
		const CapsuleDef* Def = Cfg.FindCapsule(Node);
		if (!Def) return 0;  // amélioration immédiate
		for (const Capsule& C : CapsuleList)
		{
			if (C.Build == BuildKind::None && C.Node == Node) return C.Id;
		}
		if (SitesList.empty()) return 0;

		HqSite* Site = &SitesList.front();
		if (const LockerRecord* L = LockerOf(Buyer))
		{
			if (HqSite* Home = FindHqMut(L->Hq)) Site = Home;
		}

		Capsule Cap;
		Cap.Id = static_cast<uint32_t>(CapsuleList.size() + 1);
		Cap.Node = Node;
		Cap.Hq = Site->Id;
		Cap.By = Buyer;
		Cap.OrderedMs = NowMs;
		const int Slot = FindFreeSlot(*Site, Def->Module);
		if (Slot >= 0)
		{
			ModuleRecord& R = Site->Modules[static_cast<size_t>(Slot)];
			R.State = ModuleState::Reserved;
			R.Capsule = Cap.Id;
			R.By = Buyer;
			Cap.TargetSlot = R.Slot;
		}
		CapsuleList.push_back(Cap);
		if (!TryDepart(CapsuleList.back(), NowMs)) Emit(HqEventType::CapsuleQueued, Buyer, NowMs, 0, Cap.Id);
		return Cap.Id;
	}

	void HqAuthority::Land(Capsule& Cap, GameTimeMs NowMs)
	{
		Cap.State = CapsuleState::Landed;
		Emit(HqEventType::CapsuleLanded, Cap.By, NowMs, 0, Cap.Id, &Cap.LandAt);
		if (Cap.Build == BuildKind::None)
		{
			const auto It = std::lower_bound(Delivered.begin(), Delivered.end(), Cap.Node);
			if (It == Delivered.end() || *It != Cap.Node) Delivered.insert(It, Cap.Node);
			Emit(HqEventType::NodeDelivered, Cap.By, NowMs, 0, Cap.Node, &Cap.LandAt);
		}
		if (Cap.DepotRank != 0)
		{
			ForwardDepot& D = Depots[Cap.DepotRank - 1];
			D.bOpen = true;
			Emit(HqEventType::ForwardDepotOpened, D.FoundedBy, NowMs, D.Rank, D.Depot, &D.Where);
			Cap.State = CapsuleState::Done;
		}
		else if (Cap.TargetSlot == 0)
		{
			Cap.State = CapsuleState::Done;  // pas d'emplacement : l'aire se libère
		}
	}

	bool HqAuthority::TryBuild(Capsule& Cap, GameTimeMs NowMs, const IFootprintProbe& Probe)
	{
		if (Cap.State != CapsuleState::Landed || Cap.TargetSlot == 0) return false;
		HqSite* Site = FindHqMut(Cap.Hq);
		const SlotDef* Slot = Cfg.FindSlot(Cap.TargetSlot);
		if (!Site || !Slot) return false;
		ModuleRecord* R = FindRecord(*Site, Cap.TargetSlot);
		if (!R) return false;
		const Vec3d Where = SlotWorld(*Site, *Slot);
		const Permil Clean = Probe.CleanPermil(Where, Slot->RadiusCm / 100.0);
		R->LastCleanPermil = Clean;
		if (Clean < Cfg.BuildCleanPermil)
		{
			if (!R->bAskedCleaning)
			{
				R->bAskedCleaning = true;
				Emit(HqEventType::SlotNeedsCleaning, Cap.By, NowMs, Clean, Slot->Id, &Where);
			}
			return false;
		}
		R->State = ModuleState::Built;
		R->BuiltMs = NowMs;
		Cap.State = CapsuleState::Done;
		HqStage After = Site->Stage;
		if (const ModuleDef* M = Cfg.FindModule(R->Module)) After = std::max(After, M->Stage);
		Emit(HqEventType::ModuleBuilt, Cap.By, NowMs, static_cast<int64_t>(After), R->Module, &Where);
		RefreshStage(*Site, NowMs);
		return true;
	}

	void HqAuthority::Tick(GameTimeMs NowMs, const IFootprintProbe& Probe)
	{
		// 1. Atterrissages, dans l'ordre des capsules (heure d'atterrissage exacte).
		for (Capsule& C : CapsuleList)
		{
			if (C.State == CapsuleState::Descending && NowMs >= C.LandMs)
			{
				Land(C, C.LandMs);
				TryBuild(C, NowMs, Probe);
			}
		}
		// 2. Coques en attente d'un emplacement propre, à la fréquence de mesure.
		if (NowMs >= NextCheckMs)
		{
			NextCheckMs = NowMs + Cfg.CheckEveryMs;
			for (Capsule& C : CapsuleList) TryBuild(C, NowMs, Probe);
		}
		// 3. Départs des capsules qui attendaient une aire (premières commandées, premières parties).
		for (Capsule& C : CapsuleList) TryDepart(C, NowMs);
		// 4. Casiers libérés ou ajoutés.
		AssignWaiting(NowMs);
	}

	// ------------------------------------------------------------------------
	// Commandes de construction.
	// ------------------------------------------------------------------------

	const BuildResult* HqAuthority::FindReplay(const CommandId& Id) const
	{
		const auto It = Journal.find(Id.Key());
		return It == Journal.end() ? nullptr : &It->second;
	}

	BuildResult HqAuthority::Remember(const BuildResult& Result)
	{
		Journal[Result.Id.Key()] = Result;
		return Result;
	}

	BuildResult HqAuthority::PlaceBeacon(const BeaconRequest& Request, const IFootprintProbe& Probe, IHqTreasury& Treasury)
	{
		BuildResult Out;
		Out.Id = Request.Id;
		Out.Kind = BuildKind::ForwardDepot;
		if (!Request.Id.IsValid())
		{
			Out.Status = BuildStatus::Malformed;
			return Out;
		}
		if (const BuildResult* Old = FindReplay(Request.Id))
		{
			BuildResult Copy = *Old;
			Copy.bReplayed = true;
			return Copy;
		}
		if (SitesList.empty())
		{
			Out.Status = BuildStatus::UnknownHq;
			return Remember(Out);
		}
		if (TeamStage() < Cfg.DepotMinStage)
		{
			Out.Status = BuildStatus::Locked;
			return Remember(Out);
		}

		// Écart avec tous les points de vente, ouverts ou en route.
		const HqSite* Nearest = nullptr;
		double NearestHqM = 0.0;
		double NearestM = -1.0;
		for (const HqSite& S : SitesList)
		{
			const double D = DistanceM(S.Origin, Request.Where);
			if (!Nearest || D < NearestHqM)
			{
				Nearest = &S;
				NearestHqM = D;
			}
			if (NearestM < 0.0 || D < NearestM) NearestM = D;
		}
		for (const ForwardDepot& Dp : Depots)
		{
			const double D = DistanceM(Dp.Where, Request.Where);
			if (D < NearestM) NearestM = D;
		}
		Out.NearestM = NearestM;
		if (NearestM < static_cast<double>(Cfg.DepotMinSpacingM))
		{
			Out.Status = BuildStatus::TooClose;
			return Remember(Out);
		}

		Out.MeasuredPermil = Probe.CleanPermil(Request.Where, Cfg.DepotRadiusCm / 100.0);
		if (Out.MeasuredPermil < Cfg.DepotCleanPermil)
		{
			Out.Status = BuildStatus::NotClean;
			return Remember(Out);
		}

		Out.Tx = Treasury.Charge(Request.Id, BuildKind::ForwardDepot, Cfg.DepotCost, Request.TimeMs);
		if (Out.Tx != TxStatus::Accepted)
		{
			Out.Status = BuildStatus::Refused;
			return Remember(Out);
		}

		ForwardDepot Dp;
		Dp.Rank = static_cast<uint32_t>(Depots.size() + 1);
		Dp.Depot = ForwardDepotId(Dp.Rank);
		Dp.Hq = Nearest->Id;
		Dp.Where = Request.Where;
		Dp.FoundedBy = Request.Id.Player;
		Dp.FoundedMs = Request.TimeMs;

		Capsule Cap;
		Cap.Id = static_cast<uint32_t>(CapsuleList.size() + 1);
		Cap.Build = BuildKind::ForwardDepot;
		Cap.Hq = Dp.Hq;
		Cap.DepotRank = Dp.Rank;
		Cap.LandAt = Request.Where;
		Cap.By = Request.Id.Player;
		Cap.OrderedMs = Request.TimeMs;
		Dp.Capsule = Cap.Id;
		Depots.push_back(Dp);
		CapsuleList.push_back(Cap);
		Emit(HqEventType::BeaconPlaced, Dp.FoundedBy, Request.TimeMs, Dp.Rank, Dp.Depot, &Dp.Where);
		TryDepart(CapsuleList.back(), Request.TimeMs);

		Out.Capsule = Cap.Id;
		Out.DepotRank = Dp.Rank;
		Out.Depot = Dp.Depot;
		return Remember(Out);
	}

	BuildResult HqAuthority::BuyChanging(const ChangingRequest& Request, IHqTreasury& Treasury)
	{
		BuildResult Out;
		Out.Id = Request.Id;
		Out.Kind = BuildKind::Changing;
		if (!Request.Id.IsValid())
		{
			Out.Status = BuildStatus::Malformed;
			return Out;
		}
		if (const BuildResult* Old = FindReplay(Request.Id))
		{
			BuildResult Copy = *Old;
			Copy.bReplayed = true;
			return Copy;
		}
		HqSite* Site = FindHqMut(Request.Hq);
		if (!Site)
		{
			Out.Status = BuildStatus::UnknownHq;
			return Remember(Out);
		}
		const int Slot = FindFreeSlot(*Site, KeyToId(BuildKindKey(BuildKind::Changing)));
		if (Slot < 0)
		{
			Out.Status = BuildStatus::NoSlot;
			return Remember(Out);
		}
		Out.Tx = Treasury.Charge(Request.Id, BuildKind::Changing, Cfg.ChangingCost, Request.TimeMs);
		if (Out.Tx != TxStatus::Accepted)
		{
			Out.Status = BuildStatus::Refused;
			return Remember(Out);
		}

		Capsule Cap;
		Cap.Id = static_cast<uint32_t>(CapsuleList.size() + 1);
		Cap.Build = BuildKind::Changing;
		Cap.Hq = Site->Id;
		Cap.By = Request.Id.Player;
		Cap.OrderedMs = Request.TimeMs;
		ModuleRecord& R = Site->Modules[static_cast<size_t>(Slot)];
		R.State = ModuleState::Reserved;
		R.Capsule = Cap.Id;
		R.By = Cap.By;
		Cap.TargetSlot = R.Slot;
		CapsuleList.push_back(Cap);
		if (!TryDepart(CapsuleList.back(), Request.TimeMs)) Emit(HqEventType::CapsuleQueued, Cap.By, Request.TimeMs, 0, Cap.Id);

		Out.Capsule = Cap.Id;
		return Remember(Out);
	}

	// ------------------------------------------------------------------------
	// QG d'attache et casiers.
	// ------------------------------------------------------------------------

	uint32_t HqAuthority::SmallestFreeLocker(HqId Hq) const
	{
		const uint32_t Capacity = LockerCapacity(Hq);
		std::vector<bool> Used(static_cast<size_t>(Capacity) + 1, false);
		for (const LockerRecord& L : LockerList)
		{
			if (L.Hq == Hq && L.Number <= Capacity) Used[L.Number] = true;
		}
		for (uint32_t N = 1; N <= Capacity; ++N) if (!Used[N]) return N;
		return 0;
	}

	HqId HqAuthority::SuggestHome(const Vec3d& From) const
	{
		const HqSite* Best = nullptr;
		double BestM = 0.0;
		for (const HqSite& S : SitesList)
		{
			if (SmallestFreeLocker(S.Id) == 0) continue;
			const double D = DistanceM(S.Origin, From);
			if (!Best || D < BestM)
			{
				Best = &S;
				BestM = D;
			}
		}
		return Best ? Best->Id : 0;
	}

	namespace
	{
		void InsertLocker(std::vector<LockerRecord>& List, const LockerRecord& L)
		{
			const auto It = std::lower_bound(List.begin(), List.end(), L, [](const LockerRecord& A, const LockerRecord& B) { return A.Player < B.Player; });
			List.insert(It, L);
		}
	}

	HomeResult HqAuthority::OnPlayerJoined(PlayerId Player, GameTimeMs NowMs)
	{
		HomeResult Out;
		if (const LockerRecord* L = LockerOf(Player))
		{
			Out.Status = HomeStatus::AlreadyHome;
			Out.Hq = L->Hq;
			Out.Number = L->Number;
			return Out;
		}
		for (const HqSite& S : SitesList)
		{
			const uint32_t N = SmallestFreeLocker(S.Id);
			if (N == 0) continue;
			InsertLocker(LockerList, LockerRecord{ Player, S.Id, N });
			Waiting.erase(std::remove(Waiting.begin(), Waiting.end(), Player), Waiting.end());
			Emit(HqEventType::LockerAssigned, Player, NowMs, N, S.Id);
			Out.Hq = S.Id;
			Out.Number = N;
			return Out;
		}
		if (std::find(Waiting.begin(), Waiting.end(), Player) == Waiting.end()) Waiting.push_back(Player);
		Emit(HqEventType::AgencyFull, Player, NowMs, 0, 0);
		Out.Status = HomeStatus::Full;
		return Out;
	}

	HomeResult HqAuthority::ChooseHome(PlayerId Player, HqId Hq, GameTimeMs NowMs)
	{
		HomeResult Out;
		Out.Hq = Hq;
		const HqSite* Site = FindHq(Hq);
		if (!Site)
		{
			Out.Status = HomeStatus::UnknownHq;
			return Out;
		}
		const LockerRecord* Current = LockerOf(Player);
		if (Current && Current->Hq == Hq)
		{
			Out.Status = HomeStatus::AlreadyHome;
			Out.Number = Current->Number;
			return Out;
		}
		const uint32_t N = SmallestFreeLocker(Hq);
		if (N == 0)
		{
			Out.Status = HomeStatus::Full;
			Out.Suggested = SuggestHome(Site->Origin);
			Emit(HqEventType::AgencyFull, Player, NowMs, 0, Out.Suggested);
			return Out;
		}
		LockerList.erase(std::remove_if(LockerList.begin(), LockerList.end(), [Player](const LockerRecord& L) { return L.Player == Player; }), LockerList.end());
		Waiting.erase(std::remove(Waiting.begin(), Waiting.end(), Player), Waiting.end());
		InsertLocker(LockerList, LockerRecord{ Player, Hq, N });
		Emit(HqEventType::LockerAssigned, Player, NowMs, N, Hq);
		Out.Number = N;
		// Le casier quitté se libère : un joueur en attente peut le prendre.
		AssignWaiting(NowMs);
		return Out;
	}

	void HqAuthority::AssignWaiting(GameTimeMs NowMs)
	{
		while (!Waiting.empty())
		{
			const PlayerId Next = Waiting.front();
			bool bPlaced = false;
			for (const HqSite& S : SitesList)
			{
				const uint32_t N = SmallestFreeLocker(S.Id);
				if (N == 0) continue;
				InsertLocker(LockerList, LockerRecord{ Next, S.Id, N });
				Emit(HqEventType::LockerAssigned, Next, NowMs, N, S.Id);
				bPlaced = true;
				break;
			}
			if (!bPlaced) return;
			Waiting.erase(Waiting.begin());
		}
	}

	// ------------------------------------------------------------------------
	// Instantané : petit-boutiste, flottants par leurs bits (IEEE 754).
	// ------------------------------------------------------------------------

	namespace
	{
		constexpr uint32_t kSnapshotMagic = 0x31514850u;  // « PHQ1 »
		constexpr uint32_t kSnapshotVersion = 1;

		struct Writer
		{
			std::vector<uint8_t>& Out;
			void U8(uint8_t V) { Out.push_back(V); }
			void U32(uint32_t V)
			{
				for (int I = 0; I < 4; ++I) Out.push_back(static_cast<uint8_t>((V >> (8 * I)) & 0xFFu));
			}
			void U64(uint64_t V)
			{
				for (int I = 0; I < 8; ++I) Out.push_back(static_cast<uint8_t>((V >> (8 * I)) & 0xFFu));
			}
			void I64(int64_t V) { U64(static_cast<uint64_t>(V)); }
			void F64(double V)
			{
				uint64_t Bits = 0;
				std::memcpy(&Bits, &V, sizeof(Bits));
				U64(Bits);
			}
			void Vec(const Vec3d& V)
			{
				F64(V.X);
				F64(V.Y);
				F64(V.Z);
			}
			void Str(const std::string& S)
			{
				U32(static_cast<uint32_t>(S.size()));
				Out.insert(Out.end(), S.begin(), S.end());
			}
		};

		struct ByteReader
		{
			const std::vector<uint8_t>& In;
			size_t Pos = 0;
			bool bOk = true;

			bool Need(size_t N)
			{
				if (!bOk || In.size() - Pos < N) bOk = false;
				return bOk;
			}
			uint8_t U8()
			{
				if (!Need(1)) return 0;
				return In[Pos++];
			}
			uint32_t U32()
			{
				if (!Need(4)) return 0;
				uint32_t V = 0;
				for (int I = 0; I < 4; ++I) V |= uint32_t(In[Pos++]) << (8 * I);
				return V;
			}
			uint64_t U64()
			{
				if (!Need(8)) return 0;
				uint64_t V = 0;
				for (int I = 0; I < 8; ++I) V |= uint64_t(In[Pos++]) << (8 * I);
				return V;
			}
			int64_t I64() { return static_cast<int64_t>(U64()); }
			double F64()
			{
				const uint64_t Bits = U64();
				double V = 0.0;
				std::memcpy(&V, &Bits, sizeof(V));
				return V;
			}
			Vec3d Vec()
			{
				Vec3d V;
				V.X = F64();
				V.Y = F64();
				V.Z = F64();
				return V;
			}
			std::string Str()
			{
				const uint32_t N = U32();
				if (!Need(N)) return std::string();
				std::string S(In.begin() + static_cast<std::ptrdiff_t>(Pos), In.begin() + static_cast<std::ptrdiff_t>(Pos + N));
				Pos += N;
				return S;
			}
			/** Nombre d'éléments, borné par les octets restants (MinBytes par élément). */
			uint32_t Count(size_t MinBytes)
			{
				const uint32_t N = U32();
				if (bOk && MinBytes > 0 && size_t(N) > (In.size() - Pos) / MinBytes) bOk = false;
				return bOk ? N : 0;
			}
		};
	}

	void HqAuthority::WriteSnapshot(std::vector<uint8_t>& Out) const
	{
		Out.clear();
		Writer W{ Out };
		W.U32(kSnapshotMagic);
		W.U32(kSnapshotVersion);
		W.U32(static_cast<uint32_t>(SitesList.size()));
		for (size_t I = 0; I < SitesList.size(); ++I)
		{
			const HqSite& S = SitesList[I];
			W.U32(S.Id);
			W.Str(S.Key);
			W.Vec(S.Origin);
			W.U8(static_cast<uint8_t>(S.Stage));
			W.I64(S.FoundedMs);
			W.U32(HqDepots[I]);
			W.U32(static_cast<uint32_t>(S.Modules.size()));
			for (const ModuleRecord& R : S.Modules)
			{
				W.U32(R.Slot);
				W.U32(R.Module);
				W.U8(static_cast<uint8_t>(R.State));
				W.U32(R.Capsule);
				W.U32(R.By);
				W.I64(R.BuiltMs);
				W.U32(static_cast<uint32_t>(R.LastCleanPermil));
				W.U8(R.bAskedCleaning ? 1 : 0);
			}
		}
		W.U32(static_cast<uint32_t>(CapsuleList.size()));
		for (const Capsule& C : CapsuleList)
		{
			W.U32(C.Id);
			W.U8(static_cast<uint8_t>(C.State));
			W.U8(static_cast<uint8_t>(C.Build));
			W.U32(C.Node);
			W.U32(C.Hq);
			W.U32(C.Pad);
			W.U32(C.TargetSlot);
			W.U32(C.DepotRank);
			W.Vec(C.LandAt);
			W.U32(C.By);
			W.I64(C.OrderedMs);
			W.I64(C.DepartMs);
			W.I64(C.LandMs);
		}
		W.U32(static_cast<uint32_t>(Depots.size()));
		for (const ForwardDepot& D : Depots)
		{
			W.U32(D.Rank);
			W.U32(D.Depot);
			W.U32(D.Hq);
			W.Vec(D.Where);
			W.U32(D.FoundedBy);
			W.I64(D.FoundedMs);
			W.U8(D.bOpen ? 1 : 0);
			W.U32(D.Capsule);
		}
		W.U32(static_cast<uint32_t>(LockerList.size()));
		for (const LockerRecord& L : LockerList)
		{
			W.U32(L.Player);
			W.U32(L.Hq);
			W.U32(L.Number);
		}
		W.U32(static_cast<uint32_t>(Waiting.size()));
		for (PlayerId P : Waiting) W.U32(P);
		W.U32(static_cast<uint32_t>(Delivered.size()));
		for (MatrixNodeId N : Delivered) W.U32(N);
	}

	bool HqAuthority::ApplySnapshot(const std::vector<uint8_t>& In)
	{
		ByteReader R{ In };
		if (R.U32() != kSnapshotMagic || R.U32() != kSnapshotVersion) return false;

		std::vector<HqSite> NewSites;
		std::vector<DepotId> NewHqDepots;
		const uint32_t NumSites = R.Count(4 + 4 + 24 + 1 + 8 + 4 + 4);
		for (uint32_t I = 0; I < NumSites && R.bOk; ++I)
		{
			HqSite S;
			S.Id = R.U32();
			S.Key = R.Str();
			S.Origin = R.Vec();
			const uint8_t Stage = R.U8();
			if (Stage > kNumStages) return false;
			S.Stage = static_cast<HqStage>(Stage);
			S.FoundedMs = R.I64();
			NewHqDepots.push_back(R.U32());
			const uint32_t NumModules = R.Count(4 + 4 + 1 + 4 + 4 + 8 + 4 + 1);
			if (NumModules != Cfg.Slots.size()) return false;
			for (uint32_t M = 0; M < NumModules && R.bOk; ++M)
			{
				ModuleRecord Rec;
				Rec.Slot = R.U32();
				Rec.Module = R.U32();
				const uint8_t State = R.U8();
				if (State > static_cast<uint8_t>(ModuleState::Built)) return false;
				Rec.State = static_cast<ModuleState>(State);
				Rec.Capsule = R.U32();
				Rec.By = R.U32();
				Rec.BuiltMs = R.I64();
				Rec.LastCleanPermil = static_cast<Permil>(R.U32());
				Rec.bAskedCleaning = R.U8() != 0;
				if (Rec.Slot != Cfg.Slots[M].Id) return false;
				S.Modules.push_back(Rec);
			}
			NewSites.push_back(std::move(S));
		}

		std::vector<Capsule> NewCaps;
		const uint32_t NumCaps = R.Count(4 + 1 + 1 + 4 * 5 + 24 + 4 + 24);
		for (uint32_t I = 0; I < NumCaps && R.bOk; ++I)
		{
			Capsule C;
			C.Id = R.U32();
			const uint8_t State = R.U8();
			const uint8_t Build = R.U8();
			if (State > static_cast<uint8_t>(CapsuleState::Done) || Build > static_cast<uint8_t>(BuildKind::Changing)) return false;
			C.State = static_cast<CapsuleState>(State);
			C.Build = static_cast<BuildKind>(Build);
			C.Node = R.U32();
			C.Hq = R.U32();
			C.Pad = R.U32();
			C.TargetSlot = R.U32();
			C.DepotRank = R.U32();
			C.LandAt = R.Vec();
			C.By = R.U32();
			C.OrderedMs = R.I64();
			C.DepartMs = R.I64();
			C.LandMs = R.I64();
			NewCaps.push_back(C);
		}

		std::vector<ForwardDepot> NewDepots;
		const uint32_t NumDepots = R.Count(4 * 3 + 24 + 4 + 8 + 1 + 4);
		for (uint32_t I = 0; I < NumDepots && R.bOk; ++I)
		{
			ForwardDepot D;
			D.Rank = R.U32();
			D.Depot = R.U32();
			D.Hq = R.U32();
			D.Where = R.Vec();
			D.FoundedBy = R.U32();
			D.FoundedMs = R.I64();
			D.bOpen = R.U8() != 0;
			D.Capsule = R.U32();
			if (D.Rank != I + 1) return false;
			NewDepots.push_back(D);
		}
		for (const Capsule& C : NewCaps)
		{
			if (C.DepotRank > NewDepots.size()) return false;
		}

		std::vector<LockerRecord> NewLockers;
		const uint32_t NumLockers = R.Count(12);
		for (uint32_t I = 0; I < NumLockers && R.bOk; ++I)
		{
			LockerRecord L;
			L.Player = R.U32();
			L.Hq = R.U32();
			L.Number = R.U32();
			NewLockers.push_back(L);
		}
		std::vector<PlayerId> NewWaiting;
		const uint32_t NumWaiting = R.Count(4);
		for (uint32_t I = 0; I < NumWaiting && R.bOk; ++I) NewWaiting.push_back(R.U32());
		std::vector<MatrixNodeId> NewDelivered;
		const uint32_t NumDelivered = R.Count(4);
		for (uint32_t I = 0; I < NumDelivered && R.bOk; ++I) NewDelivered.push_back(R.U32());
		if (!R.bOk || R.Pos != In.size()) return false;

		SitesList = std::move(NewSites);
		HqDepots = std::move(NewHqDepots);
		CapsuleList = std::move(NewCaps);
		Depots = std::move(NewDepots);
		LockerList = std::move(NewLockers);
		Waiting = std::move(NewWaiting);
		Delivered = std::move(NewDelivered);
		std::sort(Delivered.begin(), Delivered.end());
		NextCheckMs = 0;
		return true;
	}

	uint64_t HqAuthority::StateHash() const
	{
		std::vector<uint8_t> Bytes;
		WriteSnapshot(Bytes);
		return HashBytes(Bytes.data(), Bytes.size());
	}
}

PAN_FP_STRICT_END
