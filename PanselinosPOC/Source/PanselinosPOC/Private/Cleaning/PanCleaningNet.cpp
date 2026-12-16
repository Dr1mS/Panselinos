// Pansélinos - propreté de la partie, coop (E0-10) et rendu du masque (E0-2) : voir PanCleaningNet.h.
#include "Cleaning/PanCleaningNet.h"

#include "Cleanliness/PanCleanliness.h"
#include "Misc/Guid.h"
#include "Economy/PanEconomyAuthority.h"
#include "Depot/PanDepot.h"
#include "Depot/PanDepotActor.h"
#include "CleaningTools/PanCleaningToolComponent.h"
#include "Coop/PanCoopProtocol.h"
#include "Coop/PanCoopClient.h"
#include "Coop/PanCoopHost.h"
#include "CleaningTools/PanPlayerTools.h"
#include "Slice/PanEra0Subsystem.h"
#include "Heritage/PanHeritageCatalog.h"
#include "CleanFeel/PanCleanFeelSubsystem.h"
#include "GroundDetail/PanFootprints.h"
#include "Map/PanMapSubsystem.h"
#include "Components/DecalComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MoonCharacter.h"
#include "GameFramework/PlayerState.h"
#include "CleaningTools/PanToolBalance.h"
#include "CesiumGeoreference.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "PanMoon.h"
#include "PanPlayerController.h"
#include "RenderingThread.h"

#include <algorithm>

DEFINE_LOG_CATEGORY_STATIC(LogPanClean, Log, All);

namespace
{
	Pan::Contracts::Vec3d ToVec(const FVector& V) { return { V.X, V.Y, V.Z }; }
	FVector FromVec(const Pan::Contracts::Vec3d& V) { return FVector(V.X, V.Y, V.Z); }

}

FPanNetStroke APanCleaningNet::FromContract(const Pan::Contracts::CleanStroke& S)
{
	FPanNetStroke Out;
	Out.From = FromVec(S.From);
	Out.To = FromVec(S.To);
	Out.Up = FromVec(S.Up);
	Out.WidthMm = S.WidthMm;
	Out.Tool = int32(S.Tool);
	Out.Player = int32(S.Id.Player);
	Out.Seq = int32(S.Id.Seq);
	Out.TimeMs = S.TimeMs;
	Out.DurationMs = int32(S.DurationMs);
	return Out;
}

APanCleaningNet::APanCleaningNet()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.f);
}

APanCleaningNet::~APanCleaningNet() = default;

APanCleaningNet* APanCleaningNet::Get(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	for (TActorIterator<APanCleaningNet> It(World); It; ++It)
	{
		return *It;
	}
	return nullptr;
}

void APanCleaningNet::BeginPlay()
{
	Super::BeginPlay();
	// Autorité de propreté du lot E0-1 : l'hôte fait autorité, un client rejoue les passages diffusés
	// sur les tuiles qu'il a autour de lui. Densité de poussière : valeur par défaut du lot, égale à
	// dust.surface_density_g_per_m2 de Data/Balance/ere0.json (100 g/m² au 5 décembre 2026).
	Pan::Cleanliness::CleanlinessConfig Cfg;
	Cfg.bAuthority = HasAuthority();
	// Couche entamée (PR 15, décision du 6 décembre 2026) : quarts de couche par passage, lus dans
	// Data/Balance/ere0.json (layer_quarters_per_pass, 4 s'il manque). Même valeur sur toutes les
	// machines : elle entre dans l'état partagé.
	const Pan::CleaningTools::ToolBalance Balance = UPanCleaningToolComponent::LoadToolBalance();
	for (int32 I = 0; I < Pan::CleaningTools::kNumEra0Tools; ++I)
	{
		Cfg.QuartersPerPass[I + 1] = uint8(FMath::Clamp(Balance.QuartersPerPass[I], 1, 4));
	}
	State = MakeShared<Pan::Cleanliness::CleanlinessAuthority>(Cfg);
	// Événements de l'autorité (hôte) : premier_m2, palier_surface, refus de E0-1 (zone interdite…). Sans
	// ce branchement, ni la visière, ni P.É.N.É.L.O.P.E., ni la télémétrie ne voyaient le premier m².
	if (Cfg.bAuthority)
	{
		if (UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld()))
		{
			State->SetEventSink(&Era0->GetBus());
		}
	}
	// Ressenti du nettoyage (PR 15) : le creusé lit ce masque et prédit les passages du joueur local.
	if (UPanCleanFeelSubsystem* Feel = UPanCleanFeelSubsystem::Get(GetWorld()))
	{
		Feel->SetMask(State.Get());
		for (int32 I = 0; I < Pan::CleaningTools::kNumEra0Tools; ++I)
		{
			Feel->SetQuartersPerPass(Pan::Contracts::ToolId(I + 1), Balance.QuartersPerPass[I]);
		}
	}
	// Zones patrimoniales (lot E0-8) : les outils s'y coupent (75 m autour de l'étage de descente).
	State->SetForbiddenZones(Pan::Heritage::HeritageCatalog::LoadBuiltIn().Zones());
	MaskTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Regolith/T_CleanMask.T_CleanMask"));
	FarMaskTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Regolith/T_CleanMaskFar.T_CleanMaskFar"));
	// Fenêtres du rendu (E0-2) : proche 64 m à 4 cm (texel du masque), lointaine 320 m à 20 cm (GDD :
	// traces visibles jusqu'à 150 m), 4 × 4 sous-échantillons par texel lointain.
	Near.Prefix = TEXT("CleanMask"); Near.SizeM = 64.0; Near.Texels = 1600; Near.Samples = 1; Near.RecenterM = 16.0; Near.MinIntervalS = 0.1;
	Near.Texture = MaskTexture;
	Far.Prefix = TEXT("CleanFar"); Far.SizeM = 320.0; Far.Texels = 1600; Far.Samples = 4; Far.RecenterM = 80.0; Far.MinIntervalS = 0.5;
	Far.Texture = FParse::Param(FCommandLine::Get(), TEXT("PanCleanNoFar")) ? nullptr : FarMaskTexture.Get(); // diagnostic
	MoonParameters = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Regolith/MPC_Lune.MPC_Lune"));
	if (!MaskTexture)
	{
		UE_LOG(LogPanClean, Warning, TEXT("Texture /Game/Regolith/T_CleanMask absente : le sol nettoyé ne s'affichera pas (lancer tools/regolith_integrate.py)."));
	}
}

// ---------------------------------------------------------------------------------------------
// Coop (lot E0-10) : protocole du lot (Pan::Coop::HostSession / ClientSession) transporté par deux
// RPC fiables du contrôleur (ServerCoop / ClientCoop). Tout ce qui touche au nettoyage, aux tuiles,
// à l'économie et aux événements d'hôte passe par là, dans l'ordre (voir tools/coop/INTEGRATION.md).
// ---------------------------------------------------------------------------------------------

namespace
{
	uint64 MakePlayerKey()
	{
		// Clé stable pour la durée du processus (un joueur qui se reconnecte avec le même processus
		// garde ses séquences). Proposition : la clé du compte (Steam / EOS) la remplacera.
		static const FGuid Guid = FGuid::NewGuid();
		return (uint64(Guid.A) << 32 | uint64(Guid.B)) ^ (uint64(Guid.C) << 32 | uint64(Guid.D));
	}
}

struct APanCleaningNet::FCoop final : public Pan::Coop::IClientListener
{
	// Hôte.
	TUniquePtr<Pan::Coop::HostSession> Host;
	TMap<TWeakObjectPtr<APanPlayerController>, Pan::Coop::ConnectionId> Conns;
	Pan::Contracts::PlayerId LocalId = Pan::Contracts::kNoPlayer;
	uint32 StrokeOffset = 0;
	uint32 NextTx = 1;
	Pan::Contracts::IGameEventSink* RelaySubscribed = nullptr;
	// Client.
	TUniquePtr<Pan::Coop::ClientSession> Client;
	bool bReady = false;
	// Joueur local.
	TWeakObjectPtr<UPanCleaningToolComponent> Tools;
	// Ressenti du nettoyage (PR 15).
	TWeakObjectPtr<UPanCleanFeelSubsystem> Feel;
	// Empreintes (PR 17).
	TWeakObjectPtr<APanCleaningNet> Net;

	void OnWelcome(Pan::Contracts::PlayerId Player) override
	{
		UE_LOG(LogPanClean, Display, TEXT("Coop : accueilli par l'hôte comme joueur %u."), Player);
		if (Feel.IsValid()) { Feel->SetLocalPlayer(Player); }
	}
	void OnRefused(Pan::Coop::RefuseReason Reason) override
	{
		UE_LOG(LogPanClean, Warning, TEXT("Coop : refusé par l'hôte (raison %d)."), int32(Reason));
	}
	void OnReady() override
	{
		bReady = true;
		UE_LOG(LogPanClean, Display, TEXT("Coop : prêt (état initial reçu)."));
		if (Tools.IsValid()) { Tools->RefreshEconomy(); }
	}
	void OnStrokeResult(const Pan::Contracts::CleanResult& Result, Pan::Contracts::MassG ReserveG) override
	{
		if (!Result.IsAccepted() && Client && Feel.IsValid())
		{
			// Le creusé prédit est rangé sous la séquence du réseau.
			Pan::Contracts::CommandId Wire = Result.Stroke;
			Wire.Player = Client->Player();
			Wire.Seq += Client->StrokeSeqOffset();
			Feel->OnStrokeRejected(Wire);
		}
		if (Tools.IsValid())
		{
			Tools->ReceiveStrokeResult(Result);
			Tools->ReceiveReserveFromHost(ReserveG);
		}
	}
	void OnReserve(Pan::Contracts::MassG ReserveG) override
	{
		if (Tools.IsValid()) { Tools->ReceiveReserveFromHost(ReserveG); }
	}
	void OnStrokeReplayed(const Pan::Contracts::ReplicatedStroke& Repl, const Pan::Contracts::CleanResult& Local) override
	{
		if (Feel.IsValid()) { Feel->OnStrokeConfirmed(Repl.Stroke, Local); }
		if (Net.IsValid()) { Net->OnStrokeAppliedForFootprints(Repl.Stroke); }
	}
	void OnFootprint(const std::vector<uint8_t>& Payload) override
	{
		if (Net.IsValid()) { Net->OnFootprintReceived(Payload); }
	}
	void OnFootprintTile(Pan::Contracts::MaskTileId Tile, const uint8_t* Data, size_t Size) override
	{
		if (Net.IsValid()) { Net->OnFootprintTileReceived(Tile, Data, Size); }
	}
	void OnTileReleased(Pan::Contracts::MaskTileId Tile) override
	{
		if (Net.IsValid()) { Net->OnFootprintTileReleased(Tile); }
	}
	void OnLedgerRecord(const Pan::Contracts::TxRecord& Record) override
	{
		if (Tools.IsValid()) { Tools->RefreshEconomy(); }
	}
	void OnMapCoverage(const std::vector<uint8_t>& Payload) override
	{
		// Carte de l'équipe (E0-19) : état complet à l'arrivée, puis pixels changés.
		UPanMapSubsystem* Map = Net.IsValid() ? UPanMapSubsystem::Get(Net->GetWorld()) : nullptr;
		if (Map) { Map->ReceiveCoverage(TArray<uint8>(Payload.data(), int32(Payload.size()))); }
	}
};

void APanCleaningNet::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (State) State->SetEventSink(nullptr);
	if (Coop && Coop->RelaySubscribed)
	{
		if (UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld()))
		{
			Era0->GetBus().Unsubscribe(Coop->RelaySubscribed);
		}
	}
	Super::EndPlay(EndPlayReason);
}

int64 APanCleaningNet::CoopNowMs() const
{
	const UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld());
	return Era0 ? Era0->NowMs() : int64(GetWorld()->GetTimeSeconds() * 1000.0);
}

FVector APanCleaningNet::FeetEcef(const APawn* Pawn) const
{
	const FVector Up = FPanMoon::UpAt(Georeference, Pawn->GetActorLocation());
	return Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Pawn->GetActorLocation() - Up * Pawn->GetSimpleCollisionHalfHeight());
}

void APanCleaningNet::TickCoop()
{
	UWorld* World = GetWorld();
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
	if (!State || !Era0 || !Georeference)
	{
		return;
	}
	if (!Coop)
	{
		Coop = MakeShared<FCoop>();
		Coop->Net = this;
	}
	const int64 Now = CoopNowMs();

	if (HasAuthority())
	{
		if (!Coop->Host)
		{
			if (!Era0->GetToolHost() || !Era0->GetEconomy())
			{
				return;
			}
			Pan::Coop::HostCores Cores;
			Cores.Mask = State.Get();
			Cores.Tools = Era0->GetToolHost();
			Cores.Economy = Era0->GetEconomy();
			for (TActorIterator<APanDepotActor> It(World); It; ++It)
			{
				if (Pan::Depot::Depot* Core = It->GetMutableCore()) { Cores.Depots.push_back(Core); }
			}
			Cores.Events = &Era0->GetBus();
			TWeakObjectPtr<UPanCleanFeelSubsystem> WeakFeel(UPanCleanFeelSubsystem::Get(World));
			TWeakObjectPtr<APanCleaningNet> WeakSelf(this);
			Cores.OnStrokeApplied = [WeakFeel, WeakSelf](const Pan::Contracts::CleanStroke& S, const Pan::Contracts::CleanResult& R)
			{
				if (WeakFeel.IsValid()) { WeakFeel->OnStrokeConfirmed(S, R); }
				if (WeakSelf.IsValid()) { WeakSelf->OnStrokeAppliedForFootprints(S); }
			};
			// Empreintes déjà au sol : envoyées avec chaque tuile du masque (arrivée, demande, réparation).
			Cores.ExportFootprintTile = [WeakSelf](Pan::Contracts::MaskTileId Tile, std::vector<uint8_t>& Out)
			{
				return WeakSelf.IsValid() && WeakSelf->Footprints && WeakSelf->Footprints->ExportTile(Tile, Out);
			};
			// Carte de l'équipe (E0-19) : état complet pour chaque joueur qui arrive, juste après Ready.
			TWeakObjectPtr<UPanMapSubsystem> WeakMap(UPanMapSubsystem::Get(World));
			Cores.ExportMapCoverage = [WeakMap](std::vector<uint8_t>& Out)
			{
				if (!WeakMap.IsValid()) { return false; }
				TArray<uint8> Bytes;
				WeakMap->ExportCoverage(Bytes);
				Out.assign(Bytes.GetData(), Bytes.GetData() + Bytes.Num());
				return !Out.empty();
			};
			Coop->Host = MakeUnique<Pan::Coop::HostSession>(Cores);
			// ... et ses pixels changés, toutes les 1,5 s, à tous les joueurs arrivés.
			if (WeakMap.IsValid())
			{
				WeakMap->CoverageSender = [WeakSelf](const TArray<uint8>& Payload)
				{
					APanCleaningNet* Self = WeakSelf.Get();
					if (Self && Self->Coop && Self->Coop->Host)
					{
						Self->Coop->Host->BroadcastMapCoverage(std::vector<uint8_t>(Payload.GetData(), Payload.GetData() + Payload.Num()));
					}
				};
			}
			Coop->RelaySubscribed = &Coop->Host->EventRelay();
			Era0->GetBus().Subscribe(Coop->RelaySubscribed);
			UE_LOG(LogPanClean, Display, TEXT("Coop : session d'hôte ouverte (%d dépôt(s))."), int32(Cores.Depots.size()));
		}
		Pan::Coop::HostSession& Host = *Coop->Host;

		// Connexions : une par contrôleur distant.
		for (TActorIterator<APanPlayerController> It(World); It; ++It)
		{
			if (!It->IsLocalController() && !Coop->Conns.Contains(*It))
			{
				Coop->Conns.Add(*It, Host.OpenConnection());
			}
		}
		for (auto It = Coop->Conns.CreateIterator(); It; ++It)
		{
			if (!It.Key().IsValid())
			{
				Host.CloseConnection(It.Value(), Now);
				It.RemoveCurrent();
			}
		}

		// Positions des joueurs (pieds lune-fixes), puis la session.
		for (const auto& Pair : Coop->Conns)
		{
			const APawn* Pawn = Pair.Key->GetPawn();
			const Pan::Contracts::PlayerId Player = Host.PlayerOf(Pair.Value);
			if (Pawn && Player != Pan::Contracts::kNoPlayer)
			{
				Host.SetPlayerPosition(Player, ToVec(FeetEcef(Pawn)), Now);
			}
		}
		if (Coop->LocalId != Pan::Contracts::kNoPlayer)
		{
			if (const APlayerController* PC = World->GetFirstPlayerController())
			{
				if (const APawn* Pawn = PC->GetPawn()) { Host.SetPlayerPosition(Coop->LocalId, ToVec(FeetEcef(Pawn)), Now); }
			}
		}
		Host.Tick(Now);
		std::vector<uint8_t> Buf;
		for (const auto& Pair : Coop->Conns)
		{
			while (Host.TakePacket(Pair.Value, Buf))
			{
				Pair.Key->ClientCoop(TArray<uint8>(Buf.data(), int32(Buf.size())));
			}
		}
		return;
	}

	// Client : la session démarre avec le contrôleur local.
	APanPlayerController* PC = Cast<APanPlayerController>(World->GetFirstPlayerController());
	if (!PC || !PC->IsLocalController())
	{
		return;
	}
	if (!Coop->Client)
	{
		Pan::Coop::ClientCores Cores;
		Cores.Mask = State.Get();
		Cores.Economy = Era0->GetEconomy();
		Cores.Events = &Era0->GetBus();
		Coop->Client = MakeUnique<Pan::Coop::ClientSession>(Cores, Coop.Get());
		Coop->Client->Start(MakePlayerKey());
	}
	Coop->Client->Tick(Now);
	std::vector<uint8_t> Buf;
	while (Coop->Client->TakePacket(Buf))
	{
		PC->ServerCoop(TArray<uint8>(Buf.data(), int32(Buf.size())));
	}
}

void APanCleaningNet::HostReceive(APanPlayerController* From, const TArray<uint8>& Packet)
{
	if (!Coop || !Coop->Host)
	{
		return;
	}
	const Pan::Coop::ConnectionId* Conn = Coop->Conns.Find(From);
	if (!Conn)
	{
		Conn = &Coop->Conns.Add(From, Coop->Host->OpenConnection());
	}
	Coop->Host->Receive(*Conn, Packet.GetData(), size_t(Packet.Num()), CoopNowMs());
	if (Coop->Host->ShouldClose(*Conn))
	{
		Coop->Host->CloseConnection(*Conn, CoopNowMs());
		Coop->Conns.Remove(From);
	}
}

void APanCleaningNet::ClientReceive(const TArray<uint8>& Packet)
{
	if (Coop && Coop->Client)
	{
		Coop->Client->Receive(Packet.GetData(), size_t(Packet.Num()), CoopNowMs());
	}
}

bool APanCleaningNet::WireLocalTools(UPanCleaningToolComponent* Tools)
{
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld());
	if (!Tools || !Coop || !Era0)
	{
		return false;
	}
	TWeakObjectPtr<APanCleaningNet> Self(this);
	TWeakObjectPtr<UPanCleaningToolComponent> WeakTools(Tools);
	Coop->Tools = Tools;
	Coop->Feel = UPanCleanFeelSubsystem::Get(GetWorld());
	Tools->SetEconomy(Era0->GetToolEconomy());  // outils livrés à l'atterrissage de leur capsule (QG E0-18)

	if (HasAuthority())
	{
		if (!Coop->Host)
		{
			return false;
		}
		if (Coop->LocalId == Pan::Contracts::kNoPlayer)
		{
			Coop->LocalId = Coop->Host->AddLocalPlayer(MakePlayerKey(), CoopNowMs());
			Coop->StrokeOffset = Coop->Host->NextStrokeSeq(Coop->LocalId) - 1;
			Coop->NextTx = Coop->Host->NextTxSeq(Coop->LocalId);
		}
		if (Coop->Feel.IsValid()) { Coop->Feel->SetLocalPlayer(Coop->LocalId); }
		// Passages du joueur de l'hôte : mêmes contrôles qu'un passage reçu, puis diffusion.
		Tools->StrokeRouter = [Self, WeakTools](const Pan::Contracts::CleanStroke& S)
		{
			if (!Self.IsValid() || !Self->Coop || !Self->Coop->Host || !WeakTools.IsValid()) return;
			FCoop& C = *Self->Coop;
			Pan::Contracts::CleanStroke W = S;
			W.Id.Player = C.LocalId;
			W.Id.Seq += C.StrokeOffset;
			UPanCleanFeelSubsystem* Feel = C.Feel.Get();
			if (Feel) { Feel->OnLocalStroke(W); }
			Pan::Contracts::CleanResult R = C.Host->SubmitLocalStroke(W, Self->CoopNowMs());
			if (Feel && !R.IsAccepted()) { Feel->OnStrokeRejected(W.Id); } // accepté : HostCores::OnStrokeApplied
			R.Stroke.Seq -= C.StrokeOffset;
			WeakTools->ReceiveStrokeResult(R);
			if (const UPanEra0Subsystem* E = UPanEra0Subsystem::Get(Self->GetWorld()))
			{
				if (Pan::CleaningTools::ToolHost* Host = E->GetToolHost()) { WeakTools->ReceiveReserveFromHost(Host->ReserveOf(C.LocalId).AmountG()); }
			}
		};
		Tools->NextTxSeq = [Self]() { return (Self.IsValid() && Self->Coop) ? Self->Coop->NextTx++ : 1u; };
		Tools->UnloadRouter = [Self, WeakTools](const Pan::Contracts::CommandId& Id, APanDepotActor* Depot)
		{
			if (!Self.IsValid() || !Self->Coop || !Self->Coop->Host || !WeakTools.IsValid() || !Depot || !Depot->GetCore()) return;
			Pan::Coop::UnloadMsg U;
			U.Id = Pan::Contracts::CommandId{ Self->Coop->LocalId, Id.Seq };
			U.Depot = Depot->GetCore()->Config().Depot;
			U.TimeMs = Self->CoopNowMs();
			const Pan::Coop::UnloadResultMsg R = Self->Coop->Host->SubmitLocalUnload(U, U.TimeMs);
			WeakTools->ReceiveReserveFromHost(R.ReserveG);
		};
		return true;
	}

	if (!Coop->Client)
	{
		return false;
	}
	if (Coop->Feel.IsValid() && Coop->Client->Player() != Pan::Contracts::kNoPlayer) { Coop->Feel->SetLocalPlayer(Coop->Client->Player()); }
	// Client : la session décale elle-même les séquences des passages.
	Tools->StrokeRouter = [Self](const Pan::Contracts::CleanStroke& S)
	{
		if (!Self.IsValid() || !Self->Coop || !Self->Coop->Client) return;
		FCoop& C = *Self->Coop;
		if (C.Client->IsReady() && S.Id.Seq != 0)
		{
			if (UPanCleanFeelSubsystem* Feel = C.Feel.Get())
			{
				Pan::Contracts::CleanStroke W = S;
				W.Id.Player = C.Client->Player();
				W.Id.Seq += C.Client->StrokeSeqOffset();
				Feel->OnLocalStroke(W);
			}
		}
		C.Client->SendStroke(S);
	};
	Tools->NextTxSeq = [Self]() { return (Self.IsValid() && Self->Coop && Self->Coop->Client) ? Self->Coop->Client->AllocateTxSeq() : 1u; };
	Tools->UnloadRouter = [Self](const Pan::Contracts::CommandId& Id, APanDepotActor* Depot)
	{
		if (!Self.IsValid() || !Self->Coop || !Self->Coop->Client || !Depot || !Depot->GetCore()) return;
		Pan::Coop::UnloadMsg U;
		U.Id = Id;
		U.Depot = Depot->GetCore()->Config().Depot;
		U.TimeMs = Self->CoopNowMs();
		Self->Coop->Client->SendUnload(U);
	};
	return true;
}

bool APanCleaningNet::SubmitPurchase(const Pan::Contracts::TxRequest& Request)
{
	if (!Coop)
	{
		return false;
	}
	if (Coop->Host && Coop->LocalId != Pan::Contracts::kNoPlayer)
	{
		Pan::Contracts::TxRequest R = Request;
		R.Id = Pan::Contracts::CommandId{ Coop->LocalId, Coop->NextTx++ };
		Coop->Host->SubmitLocalTx(R, CoopNowMs());
		// Achat du joueur de l'hôte : l'outil débloqué doit passer dans ses outils tout de suite (un client
		// l'apprend par OnLedgerRecord). Sans ça, la balayette achetée restait inutilisable (banc P).
		if (Coop->Tools.IsValid()) { Coop->Tools->RefreshEconomy(); }
		return true;
	}
	if (Coop->Client)
	{
		Pan::Contracts::TxRequest R = Request;
		R.Id.Seq = Coop->Client->AllocateTxSeq();
		return Coop->Client->SendTx(R);
	}
	return false;
}

int64 APanCleaningNet::GetTotalCleanedCm2() const
{
	if (Coop && Coop->Client)
	{
		return Coop->Client->TeamCleanedCm2();
	}
	return State ? State->TeamCleanedCm2() : 0;
}

bool APanCleaningNet::IsCoopReady() const
{
	return HasAuthority() ? (Coop && Coop->Host) : (Coop && Coop->bReady);
}

uint64 APanCleaningNet::GetStateHash() const
{
	// Empreinte des tuiles chargées qui portent des traces : elle se compare entre l'hôte et un client
	// tant qu'ils ont ces tuiles (les tuiles vierges et l'état propre à l'hôte n'y entrent pas).
	if (!State)
	{
		return 0;
	}
	std::vector<Pan::Contracts::MaskTileId> Tiles;
	State->TilesNear(Pan::Contracts::Vec3d{ Pan::Contracts::kMoonRadiusM, 0, 0 }, 1e7, Tiles);
	std::sort(Tiles.begin(), Tiles.end());
	// Tuiles retenues : celles qui ont des texels propres ou entamés (brosse en quarts, PR 15) ; le
	// TileHash couvre les deux.
	TArray<uint8> Texels;
	Texels.SetNumUninitialized(int32(Pan::Cleanliness::kTileBytes) * 2);
	uint64 Hash = 1469598103934665603ull;
	for (const Pan::Contracts::MaskTileId Tile : Tiles)
	{
		State->CopyRemovalTexels(Tile, 0, 0, Pan::Cleanliness::kTexelsPerSide, Pan::Cleanliness::kTexelsPerSide, Texels.GetData());
		bool bAny = false;
		for (const uint8 V : Texels) { if (V) { bAny = true; break; } }
		if (!bAny)
		{
			continue;
		}
		const uint64 Parts[2] = { uint64(Tile), State->TileHash(Tile) };
		for (const uint64 Part : Parts)
		{
			for (int32 B = 0; B < 8; ++B)
			{
				Hash = (Hash ^ ((Part >> (8 * B)) & 0xFF)) * 1099511628211ull;
			}
		}
	}
	return Hash;
}

void APanCleaningNet::UpdateResidency()
{
	// Tuiles du masque autour des joueurs : tous sur l'hôte, le joueur local sur un client.
	UWorld* World = GetWorld();
	if (!Georeference)
	{
		Georeference = FPanMoon::Find(World);
	}
	if (!State || !Georeference)
	{
		return;
	}
	std::vector<Pan::Contracts::Vec3d> Focus;
	for (TActorIterator<APawn> It(World); It; ++It)
	{
		if (HasAuthority() || It->IsLocallyControlled())
		{
			Focus.push_back(ToVec(Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(It->GetActorLocation())));
		}
	}
	State->UpdateResidency(Focus);
}

void APanCleaningNet::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	ResidencyTimer += DeltaSeconds;
	if (ResidencyTimer >= 0.25)
	{
		ResidencyTimer = 0.0;
		UpdateResidency();
	}
	TickCoop();
	TickFootprints(DeltaSeconds);
	DisplayAccum += DeltaSeconds;
	UpdateDisplay(false);
}

// ---------------------------------------------------------------------------------------------
// Rendu du masque (lot E0-2) : deux fenêtres autour du joueur local, remplies en « gather » depuis
// les tuiles du masque fin. Chaque texel de fenêtre est rapporté au point du sol qu'il couvre, puis
// projeté sur chaque tuile qui le couvre par la projection centrale du tracé (WorldToTexel) : pas de
// couture entre tuiles ni de décalage au bord. Les marges des tuiles voisines portent les mêmes
// traces, on garde le maximum.
// ---------------------------------------------------------------------------------------------

struct APanCleaningNet::FTileCache
{
	uint32 TileRevision = 0;
	Pan::Contracts::MaskTileFrame Frame;
	TArray<uint8> Texels;
	bool bAny = false;
	int32 X0 = 0, Y0 = 0, X1 = -1, Y1 = -1; // boîte des texels non nuls (inclus)
};

void APanCleaningNet::RefreshTileCache(const std::vector<uint64_t>& Tiles, bool bPrune)
{
	using namespace Pan::Contracts;
	TSet<uint64> Wanted;
	for (const uint64_t Tile : Tiles)
	{
		Wanted.Add(Tile);
		TSharedPtr<FTileCache>& Entry = TileCache.FindOrAdd(Tile);
		const uint32 Rev = State->TileRevision(Tile);
		if (Entry.IsValid() && Entry->TileRevision == Rev)
		{
			continue;
		}
		if (!Entry.IsValid())
		{
			Entry = MakeShared<FTileCache>();
		}
		FTileCache& C = *Entry;
		C.TileRevision = Rev;
		C.bAny = false;
		if (!State->GetTileFrame(Tile, C.Frame))
		{
			continue;
		}
		const uint32 S = C.Frame.TexelsPerSide;
		C.Texels.SetNumUninitialized(int32(S * S));
		if (!State->CopyTexels(Tile, 0, 0, S, S, C.Texels.GetData()))
		{
			continue;
		}
		// Boîte des texels non nuls, par mots de 8 octets (l'essentiel d'une tuile est sale).
		C.X0 = int32(S); C.Y0 = int32(S); C.X1 = -1; C.Y1 = -1;
		for (uint32 Y = 0; Y < S; ++Y)
		{
			const uint8* Row = C.Texels.GetData() + size_t(Y) * S;
			for (uint32 X = 0; X < S; X += 8)
			{
				uint64 Word = 0;
				FMemory::Memcpy(&Word, Row + X, FMath::Min<uint32>(8, S - X));
				if (Word == 0)
				{
					continue;
				}
				for (uint32 K = X; K < FMath::Min<uint32>(X + 8, S); ++K)
				{
					if (Row[K])
					{
						C.X0 = FMath::Min(C.X0, int32(K)); C.X1 = FMath::Max(C.X1, int32(K));
						C.Y0 = FMath::Min(C.Y0, int32(Y)); C.Y1 = FMath::Max(C.Y1, int32(Y));
					}
				}
			}
		}
		C.bAny = C.X1 >= 0;
	}
	// Purge : seulement depuis la fenêtre lointaine, dont les tuiles contiennent celles de la proche. Purger
	// depuis la proche faisait recopier ~160 tuiles (36 ms) à chaque mise à jour de la lointaine.
	for (auto It = TileCache.CreateIterator(); bPrune && It; ++It)
	{
		if (!Wanted.Contains(It.Key()))
		{
			It.RemoveCurrent();
		}
	}
}

void APanCleaningNet::UpdateWindow(FMaskWindow& W, const FVector& PawnEcef, double DeltaSeconds)
{
	using namespace Pan::Contracts;
	using Pan::Cleanliness::CleanlinessAuthority;
	W.SinceUpdateS += DeltaSeconds;
	W.SinceFullS += DeltaSeconds;
	if (!W.Texture || W.SinceUpdateS < W.MinIntervalS)
	{
		return;
	}

	// Centre : le pied du joueur, ramené sur sa verticale. Le plan de la fenêtre passe à la hauteur du sol
	// local, pour que la projection orthogonale du matériau et la projection centrale du tracé coïncident.
	bool bRecentered = false;
	if (!W.bValid || FVector::Dist(PawnEcef, W.Center) > W.RecenterM)
	{
		W.Center = PawnEcef;
		Vec3d E, N, U;
		LocalFrameAt(ToVec(W.Center), E, N, U);
		W.East = FromVec(E);
		W.North = FromVec(N);
		W.Origin = W.Center - (W.East + W.North) * (W.SizeM * 0.5);
		W.bValid = true;
		bRecentered = true;
		W.Data.SetNumZeroed(W.Texels * W.Texels);
	}

	const double ProfT0 = FPlatformTime::Seconds();
	std::vector<MaskTileId> Tiles;
	State->TilesNear(ToVec(W.Center), W.SizeM * 0.75, Tiles);
	std::sort(Tiles.begin(), Tiles.end());
	uint64 Stamp = 1469598103934665603ull;
	for (const MaskTileId Tile : Tiles)
	{
		Stamp = (Stamp ^ Tile) * 1099511628211ull;
		Stamp = (Stamp ^ State->TileRevision(Tile)) * 1099511628211ull;
	}
	if (!bRecentered && Stamp == W.Stamp)
	{
		return;
	}
	W.Stamp = Stamp;
	W.SinceUpdateS = 0.0;
	const double ProfT1 = FPlatformTime::Seconds();
	RefreshTileCache(Tiles, &W == &Far);
	const double ProfT2 = FPlatformTime::Seconds();

	// Incrémental : sans recentrage, seules les tuiles modifiées depuis le dernier dessin (les saccades de
	// 36-47 ms mesurées le 6 décembre venaient du redessin de toute la fenêtre lointaine).
	const bool bFull = bRecentered || W.SinceFullS > 5.0;
	if (bFull)
	{
		FMemory::Memzero(W.Data.GetData(), W.Data.Num());
		W.DrawnRev.Reset();
		W.SinceFullS = 0.0;
	}
	const double R = W.SizeM / W.Texels; // m par texel de fenêtre
	const int32 S = FMath::Max(1, W.Samples);
	const double InvSamples2 = 1.0 / double(S * S);
	int32 CleanTexels = 0;
	for (const MaskTileId Tile : Tiles)
	{
		const TSharedPtr<FTileCache>* Found = TileCache.Find(Tile);
		if (!Found || !Found->IsValid() || !(*Found)->bAny)
		{
			continue;
		}
		const FTileCache& C = **Found;
		if (const uint32* Drawn = W.DrawnRev.Find(Tile); Drawn && *Drawn == C.TileRevision)
		{
			continue;
		}
		W.DrawnRev.Add(Tile, C.TileRevision);
		const int32 TS = int32(C.Frame.TexelsPerSide);

		// Fenêtre (i, j en texels, depuis le coin) -> tuile (x, y en texels) : affine, calée sur la
		// projection centrale en trois points (écart à la vraie projection < 1e-6 texel sur 320 m).
		auto Ground = [&](double I, double J) { return ToVec(W.Origin + W.East * (I * R) + W.North * (J * R)); };
		double X00, Y00, X10, Y10, X01, Y01;
		if (!CleanlinessAuthority::WorldToTexel(C.Frame, Ground(0, 0), X00, Y00)
			|| !CleanlinessAuthority::WorldToTexel(C.Frame, Ground(W.Texels, 0), X10, Y10)
			|| !CleanlinessAuthority::WorldToTexel(C.Frame, Ground(0, W.Texels), X01, Y01))
		{
			continue;
		}
		const double Ax = (X10 - X00) / W.Texels, Bx = (X01 - X00) / W.Texels;
		const double Ay = (Y10 - Y00) / W.Texels, By = (Y01 - Y00) / W.Texels;
		const double Det = Ax * By - Bx * Ay;
		if (FMath::Abs(Det) < 1e-12)
		{
			continue;
		}

		// Rectangle de la fenêtre couvert par la boîte des texels non nuls de la tuile.
		double IMin = 1e30, IMax = -1e30, JMin = 1e30, JMax = -1e30;
		const double Cx[2] = { double(C.X0), double(C.X1 + 1) }, Cy[2] = { double(C.Y0), double(C.Y1 + 1) };
		for (const double X : Cx)
		{
			for (const double Y : Cy)
			{
				const double Dx = X - X00, Dy = Y - Y00;
				const double I = (Dx * By - Dy * Bx) / Det, J = (Ax * Dy - Ay * Dx) / Det;
				IMin = FMath::Min(IMin, I); IMax = FMath::Max(IMax, I);
				JMin = FMath::Min(JMin, J); JMax = FMath::Max(JMax, J);
			}
		}
		const int32 I0 = FMath::Clamp(FMath::FloorToInt32(IMin) - 1, 0, W.Texels), I1 = FMath::Clamp(FMath::CeilToInt32(IMax) + 1, 0, W.Texels);
		const int32 J0 = FMath::Clamp(FMath::FloorToInt32(JMin) - 1, 0, W.Texels), J1 = FMath::Clamp(FMath::CeilToInt32(JMax) + 1, 0, W.Texels);

		const uint8* Src = C.Texels.GetData();
		for (int32 J = J0; J < J1; ++J)
		{
			uint8* Dst = W.Data.GetData() + size_t(J) * W.Texels;
			for (int32 I = I0; I < I1; ++I)
			{
				int32 Sum = 0;
				for (int32 Sj = 0; Sj < S; ++Sj)
				{
					const double Jf = J + (Sj + 0.5) / S;
					for (int32 Si = 0; Si < S; ++Si)
					{
						const double If = I + (Si + 0.5) / S;
						// Interpolation bilinéaire entre centres de texels de la tuile : le bord d'une bande,
						// légèrement oblique sur la grille de 4 cm, ne fait plus d'escalier d'un texel.
						const double Xf = X00 + Ax * If + Bx * Jf - 0.5, Yf = Y00 + Ay * If + By * Jf - 0.5;
						const int32 X = FMath::FloorToInt32(Xf), Y = FMath::FloorToInt32(Yf);
						if (X >= -1 && Y >= -1 && X < TS && Y < TS)
						{
							const double Fx = Xf - X, Fy = Yf - Y;
							auto At = [&](int32 Px, int32 Py) -> double
							{
								return (Px >= 0 && Py >= 0 && Px < TS && Py < TS) ? double(Src[size_t(Py) * TS + Px]) : 0.0;
							};
							Sum += int32((At(X, Y) * (1.0 - Fx) + At(X + 1, Y) * Fx) * (1.0 - Fy)
								+ (At(X, Y + 1) * (1.0 - Fx) + At(X + 1, Y + 1) * Fx) * Fy + 0.5);
						}
					}
				}
				// Affichage : couverture doublée (un texel de 4 cm à moitié brossé s'affiche plein), pour qu'une
				// trace de brosse à dents (2 cm) se voie autant que le bord d'un balai.
				const uint8 V = uint8(FMath::Min(255.0, 2.0 * Sum * InvSamples2 + 0.5));
				if (V > Dst[I])
				{
					CleanTexels += Dst[I] == 0;
					Dst[I] = V;
				}
			}
		}
	}

	const double ProfT3 = FPlatformTime::Seconds();
	static int32 LastLogged[2] = { -1, -1 };
	int32& Last = LastLogged[&W == &Far ? 1 : 0];
	if (FMath::Abs(CleanTexels - Last) > 1000 || (Last != 0 && CleanTexels == 0))
	{
		Last = CleanTexels;
		UE_LOG(LogPanClean, Display, TEXT("Fenêtre %s : %d tuiles, %d texels propres"), W.Prefix, int32(Tiles.size()), CleanTexels);
	}

	// Diagnostic : -PanCleanTestBlock blanchit un carré de 1 m à 3 m à l'est du centre de la fenêtre proche.
	static const bool bTestBlock = FParse::Param(FCommandLine::Get(), TEXT("PanCleanTestBlock"));
	if (bTestBlock && &W == &Near)
	{
		for (int32 J = 800 - 12; J < 800 + 13; ++J)
		{
			for (int32 I = 800 + 75 - 12; I < 800 + 75 + 13; ++I) { W.Data[J * W.Texels + I + 175] = 255; }
			for (int32 I = 800 + 75 - 12; I < 800 + 75 + 13; ++I) { W.Data[J * W.Texels + I] = 255; }
		}
	}

	// Diagnostic : -PanCleanDump écrit la fenêtre en PGM (Saved/Measurements/<Prefix>.pgm).
	static const bool bDump = FParse::Param(FCommandLine::Get(), TEXT("PanCleanDump"));
	if (bDump)
	{
		TArray<uint8> Pgm;
		const FString Header = FString::Printf(TEXT("P5\n%d %d\n255\n"), W.Texels, W.Texels);
		const FTCHARToUTF8 H(*Header);
		Pgm.Append(reinterpret_cast<const uint8*>(H.Get()), H.Length());
		Pgm.Append(W.Data);
		FFileHelper::SaveArrayToFile(Pgm, *(FPaths::ProjectSavedDir() / TEXT("Measurements") / (FString(W.Prefix) + TEXT(".pgm"))));
	}

	// Envoi au GPU (texture G8 non compressée, sans mips).
	const int32 N = W.Texels;
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, N, N);
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(W.Data.Num()));
	FMemory::Memcpy(Copy, W.Data.GetData(), W.Data.Num());
	W.Texture->UpdateTextureRegions(0, 1, Region, N, 1, Copy,
		[](uint8* Data, const FUpdateTextureRegion2D* Regions) { FMemory::Free(Data); delete Regions; });
	const double ProfT4 = FPlatformTime::Seconds();
	if ((ProfT4 - ProfT0) > 0.005 && FParse::Param(FCommandLine::Get(), TEXT("PanLatency")))
	{
		UE_LOG(LogPanClean, Display, TEXT("Latence (masque E0-2) : fenêtre %s lente %.1f ms : %d tuiles, empreinte %.1f ms, cache %.1f ms, dessin %.1f ms (%s), envoi %.1f ms"),
			W.Prefix, (ProfT4 - ProfT0) * 1000.0, int32(Tiles.size()), (ProfT1 - ProfT0) * 1000.0, (ProfT2 - ProfT1) * 1000.0, (ProfT3 - ProfT2) * 1000.0,
			bFull ? TEXT("complet") : TEXT("incrémental"), (ProfT4 - ProfT3) * 1000.0);
	}

	// Repère de la fenêtre pour le matériau, en coordonnées Unreal (cm). L'origine est coupée en une partie
	// grossière (multiple de 4 096 cm, exacte en flottant) et un reste, pour garder la précision loin de
	// l'origine du monde.
	const FVector OriginU = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(W.Origin);
	const FVector EastU = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(W.East).GetSafeNormal();
	const FVector NorthU = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(W.North).GetSafeNormal();
	const FVector Hi(FMath::RoundToDouble(OriginU.X / 4096.0) * 4096.0, FMath::RoundToDouble(OriginU.Y / 4096.0) * 4096.0,
		FMath::RoundToDouble(OriginU.Z / 4096.0) * 4096.0);
	const FVector Lo = OriginU - Hi;
	const FString P(W.Prefix);
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, FName(P + TEXT("Hi")), FLinearColor(Hi.X, Hi.Y, Hi.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, FName(P + TEXT("Lo")), FLinearColor(Lo.X, Lo.Y, Lo.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, FName(P + TEXT("East")), FLinearColor(EastU.X, EastU.Y, EastU.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, FName(P + TEXT("North")), FLinearColor(NorthU.X, NorthU.Y, NorthU.Z, 0.f));
	UKismetMaterialLibrary::SetScalarParameterValue(this, MoonParameters, FName(P + TEXT("SizeCm")), float(W.SizeM * 100.0));
}

void APanCleaningNet::UpdateDisplay(bool bForce)
{
	UWorld* World = GetWorld();
	if (!Georeference)
	{
		Georeference = FPanMoon::Find(World);
	}
	const APlayerController* PC = World->GetFirstPlayerController();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!State || !Georeference || !Pawn || !MoonParameters)
	{
		return;
	}
	// Pied du joueur (le plan des fenêtres passe par le sol local).
	const FVector Up = FPanMoon::UpAt(Georeference, Pawn->GetActorLocation());
	const FVector Feet = Pawn->GetActorLocation() - Up * Pawn->GetSimpleCollisionHalfHeight();
	const FVector FeetEcef = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Feet);
	const double Dt = bForce ? 1e9 : DisplayAccum;
	DisplayAccum = 0.0;
	const double T0 = FPlatformTime::Seconds();
	UpdateWindow(Near, FeetEcef, Dt);
	const double T1 = FPlatformTime::Seconds();
	UpdateWindow(Far, FeetEcef, Dt);
	const double T2 = FPlatformTime::Seconds();
	if (FParse::Param(FCommandLine::Get(), TEXT("PanLatency")))
	{
		// Mesure (-PanLatency) : coût des fenêtres E0-2 sur le fil de jeu.
		static double SumN = 0, MaxN = 0, SumF = 0, MaxF = 0, Since = T0;
		static int32 Calls = 0;
		SumN += (T1 - T0) * 1000.0; MaxN = FMath::Max(MaxN, (T1 - T0) * 1000.0);
		SumF += (T2 - T1) * 1000.0; MaxF = FMath::Max(MaxF, (T2 - T1) * 1000.0);
		++Calls;
		if (T2 - Since >= 5.0)
		{
			UE_LOG(LogPanClean, Display, TEXT("Latence (masque E0-2) : fenêtre proche %.2f ms en moyenne, %.1f ms au plus ; lointaine %.2f ms, %.1f ms au plus (%d appels)"),
				Calls ? SumN / Calls : 0.0, MaxN, Calls ? SumF / Calls : 0.0, MaxF, Calls);
			SumN = MaxN = SumF = MaxF = 0; Calls = 0; Since = T2;
		}
	}
}

const Pan::Contracts::ICleanAuthority* APanCleaningNet::GetCleanliness() const
{
	return State.Get();
}

// ---------------------------------------------------------------------------------------------
// Empreintes de pas (sol proche, PR 17, tools/grounddetail/INTEGRATION.md « Chantier 2 »).
// ---------------------------------------------------------------------------------------------

int32 APanCleaningNet::InjectTestFootprints(int32 Count, double RadiusM)
{
	// Banc E (-PanEmpreintesCharge=N) : N empreintes posées au hasard (graine fixe) à moins de RadiusM
	// du joueur local, appliquées sur cette machine seulement, pour mesurer le coût sous charge.
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || !State || !Georeference || !HasAuthority()) return 0;
	if (!Footprints) { Footprints = MakeShared<Pan::GroundDetail::FootprintStore>(); }
	const FVector Up = FPanMoon::UpAt(Georeference, Pawn->GetActorLocation());
	const FVector Feet = Pawn->GetActorLocation() - Up * Pawn->GetSimpleCollisionHalfHeight();
	const FVector East = FVector::CrossProduct(Up, FVector::ForwardVector).GetSafeNormal();
	const FVector North = FVector::CrossProduct(East, Up).GetSafeNormal();
	FRandomStream Rng(1969);
	int32 Made = 0;
	for (int32 I = 0; I < Count; ++I)
	{
		const double R = RadiusM * 100.0 * FMath::Sqrt(Rng.GetFraction());
		const double A = Rng.GetFraction() * 2.0 * PI;
		const FVector Where = Feet + East * (R * FMath::Cos(A)) + North * (R * FMath::Sin(A));
		const double Yaw = Rng.GetFraction() * 2.0 * PI;
		const FVector Fwd = East * FMath::Cos(Yaw) + North * FMath::Sin(Yaw);
		const FVector WhereEcef = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Where);
		const FVector FwdEcef = Georeference->TransformUnrealDirectionToEarthCenteredEarthFixed(Fwd).GetSafeNormal();
		Pan::GroundDetail::FootprintEvent Ev;
		if (!Footprints->MakeFootprint(State.Get(), Pan::Contracts::Vec3d{ WhereEcef.X, WhereEcef.Y, WhereEcef.Z },
			Pan::Contracts::Vec3d{ FwdEcef.X, FwdEcef.Y, FwdEcef.Z }, 0.006 + 0.016 * Rng.GetFraction(), (I & 1) != 0, ++FootprintOrder, Ev)) continue;
		Footprints->Apply(Ev);
		++Made;
	}
	return Made;
}

FPanFootprintStats APanCleaningNet::GetFootprintStats() const
{
	FPanFootprintStats S = FootprintStats;
	S.Prints = Footprints ? int32(Footprints->TotalPrints()) : 0;
	return S;
}

void APanCleaningNet::ResetFootprintTiming()
{
	FootprintStats.Frames = 0;
	FootprintStats.TotalMs = 0.0;
	FootprintStats.MaxMs = 0.0;
}

void APanCleaningNet::OnStrokeAppliedForFootprints(const Pan::Contracts::CleanStroke& Stroke)
{
	if (Footprints && State)
	{
		FootprintStats.Strokes++;
		FootprintStats.Erased += Footprints->ApplyStroke(*State, Stroke);
	}
}

void APanCleaningNet::OnFootprintTileReceived(uint64 Tile, const uint8_t* Data, size_t Size)
{
	if (!Footprints) { Footprints = MakeShared<Pan::GroundDetail::FootprintStore>(); }
	if (!Footprints->ImportTile(std::vector<uint8_t>(Data, Data + Size)))
	{
		UE_LOG(LogPanClean, Warning, TEXT("Empreintes : instantané de la tuile %llu refusé (%d octets)"), uint64(Tile), int32(Size));
	}
	FootprintStats.TilesImported++;
}

void APanCleaningNet::OnFootprintTileReleased(uint64 Tile)
{
	if (Footprints) { Footprints->ReleaseTile(Tile); }
}

void APanCleaningNet::OnFootprintReceived(const std::vector<uint8_t>& Payload)
{
	if (!Footprints) { Footprints = MakeShared<Pan::GroundDetail::FootprintStore>(); }
	Pan::GroundDetail::FootprintEvent Ev;
	if (Pan::GroundDetail::DecodeFootprintEvent(Payload.data(), Payload.size(), Ev)) { Footprints->Apply(Ev); }
}

void APanCleaningNet::TickFootprints(float DeltaSeconds)
{
	if (!State || !Georeference || FParse::Param(FCommandLine::Get(), TEXT("PanSansEmpreintes"))) return;
	const double T0 = FPlatformTime::Seconds();
	ON_SCOPE_EXIT
	{
		const double Ms = (FPlatformTime::Seconds() - T0) * 1000.0;
		FootprintStats.Frames++;
		FootprintStats.TotalMs += Ms;
		FootprintStats.MaxMs = FMath::Max(FootprintStats.MaxMs, Ms);
	};
	if (!Footprints) { Footprints = MakeShared<Pan::GroundDetail::FootprintStore>(); }
	UWorld* World = GetWorld();
	// Hôte (et solo) : les pas de tous les personnages, simulés ici.
	if (HasAuthority())
	{
		std::vector<Pan::GroundDetail::StepOut> Steps;
		for (TActorIterator<AMoonCharacter> It(World); It; ++It)
		{
			AMoonCharacter* C = *It;
			TSharedPtr<Pan::GroundDetail::StepTracker>& T = StepTrackers.FindOrAdd(C);
			if (!T) { T = MakeShared<Pan::GroundDetail::StepTracker>(); }
			const FVector Up = FPanMoon::UpAt(Georeference, C->GetActorLocation());
			const FVector Feet = C->GetActorLocation() - Up * C->GetSimpleCollisionHalfHeight();
			const FVector FeetEcef = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Feet);
			const FVector UpEcef = Georeference->TransformUnrealDirectionToEarthCenteredEarthFixed(Up).GetSafeNormal();
			const bool bGrounded = C->GetCharacterMovement() && !C->GetCharacterMovement()->IsFalling();
			const Pan::Contracts::PlayerId Player = C->GetPlayerState() ? Pan::Contracts::PlayerId(C->GetPlayerState()->GetPlayerId()) : 1u;
			Steps.clear();
			T->Update(Pan::Contracts::Vec3d{ FeetEcef.X, FeetEcef.Y, FeetEcef.Z }, Pan::Contracts::Vec3d{ UpEcef.X, UpEcef.Y, UpEcef.Z },
				bGrounded, DeltaSeconds, 1969u, Player, Steps);
			for (const Pan::GroundDetail::StepOut& S : Steps)
			{
				Pan::GroundDetail::FootprintEvent Ev;
				if (!Footprints->MakeFootprint(State.Get(), S.Where, S.Forward, S.DepthM, S.bLeft, ++FootprintOrder, Ev)) continue;
				Footprints->Apply(Ev);
				if (Coop && Coop->Host)
				{
					std::vector<uint8_t> Payload(Pan::GroundDetail::kFootprintEventBytes);
					Pan::GroundDetail::EncodeFootprintEvent(Ev, Payload.data());
					Coop->Host->BroadcastFootprint(Ev.Tile, Payload);
				}
			}
		}
	}
	FootprintDecalTimer += DeltaSeconds;
	if (FootprintDecalTimer >= 0.1)
	{
		FootprintDecalTimer = 0.0;
		UpdateFootprintDecals();
	}
}

void APanCleaningNet::UpdateFootprintDecals()
{
	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || !Footprints) return;
	if (!FootprintMaterial)
	{
		if (bFootprintMaterialMissing) return;
		FootprintMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/GroundDetail/M_Empreinte.M_Empreinte"));
		if (!FootprintMaterial)
		{
			bFootprintMaterialMissing = true;   // ne pas retenter un chargement à chaque dixième de seconde
			UE_LOG(LogPanClean, Warning, TEXT("Empreintes : /Game/GroundDetail/M_Empreinte introuvable (tools/grounddetail/footprint_material.py), pas de décalques"));
			return;
		}
	}
	const FVector PawnEcef = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Pawn->GetActorLocation());
	// Les tuiles du masque sont posées sur la sphère de référence (E0-1) : une empreinte y a sa place
	// en plan, pas sa hauteur. On la remonte au rayon des pieds du joueur, puis au sol par une trace courte.
	const double FeetRadiusM = PawnEcef.Length() - Pawn->GetSimpleCollisionHalfHeight() / 100.0;
	std::vector<Pan::Contracts::MaskTileId> Tiles;
	State->TilesNear(Pan::Contracts::Vec3d{ PawnEcef.X, PawnEcef.Y, PawnEcef.Z }, 40.0, Tiles);
	bool bChanged = false;
	for (const Pan::Contracts::MaskTileId Tile : Tiles)
	{
		const uint32 Rev = Footprints->TileRevision(Tile);
		uint32& Seen = FootprintTileRev.FindOrAdd(Tile);
		if (Seen != Rev) { Seen = Rev; bChanged = true; }
	}
	if (!bChanged && FVector::Dist(FootprintLastPawn, Pawn->GetActorLocation()) < 300.0) return;
	FootprintLastPawn = Pawn->GetActorLocation();

	// Empreintes à moins de 25 m, les plus proches d'abord, 400 décalques au plus. Tri et plafond sur la
	// position remontée au rayon des pieds (la trace au sol ne change presque que la hauteur) ; la trace,
	// elle, n'est faite qu'une fois par empreinte (cache) et seulement pour les décalques retenus.
	struct FShown { FVector Where; FVector Fwd; FVector Up; double Depth; uint8 Flags; double Dist2; uint64 Tile; uint32 Key; };
	TArray<FShown> Shown;
	FootprintStats.Tiles = int32(Tiles.size());
	FootprintStats.TilesWithPrints = 0;
	FootprintStats.Framed = 0;
	FootprintStats.NearestM = -1.0;
	FootprintStats.Hash = 0;
	for (const Pan::Contracts::MaskTileId Tile : Tiles) { FootprintStats.Hash ^= Footprints->TileHash(Tile) * 0x9E3779B97F4A7C15ull; }
	const FVector PawnLoc = Pawn->GetActorLocation();
	for (const Pan::Contracts::MaskTileId Tile : Tiles)
	{
		const std::vector<Pan::GroundDetail::Footprint>* Prints = Footprints->TilePrints(Tile);
		if (!Prints || Prints->empty()) continue;
		FootprintStats.TilesWithPrints++;
		Pan::Contracts::MaskTileFrame Frame;
		if (!State->GetTileFrame(Tile, Frame)) continue;
		const FVector E = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(FVector(Frame.East.X, Frame.East.Y, Frame.East.Z)).GetSafeNormal();
		const FVector N = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(FVector(Frame.North.X, Frame.North.Y, Frame.North.Z)).GetSafeNormal();
		const FVector U = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(FVector(Frame.Up.X, Frame.Up.Y, Frame.Up.Z)).GetSafeNormal();
		for (const Pan::GroundDetail::Footprint& P : *Prints)
		{
			Pan::Contracts::Vec3d C;
			if (!Pan::GroundDetail::FootprintCenterAtRadius(Frame, P, FeetRadiusM, C)) continue;
			FootprintStats.Framed++;
			const FVector W = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector(C.X, C.Y, C.Z));
			const double D2 = FVector::DistSquared(W, PawnLoc);
			const double DM = FMath::Sqrt(D2) / 100.0;
			if (FootprintStats.NearestM < 0.0 || DM < FootprintStats.NearestM) { FootprintStats.NearestM = DM; }
			if (D2 > 2500.0 * 2500.0) continue;
			const double Yaw = Pan::GroundDetail::FootprintYawRad(P);
			Shown.Add({ W, (E * FMath::Cos(Yaw) + N * FMath::Sin(Yaw)).GetSafeNormal(), U, Pan::GroundDetail::FootprintDepthM(P), P.Flags, D2,
				uint64(Tile), (uint32(P.X) << 16) | uint32(P.Y) });
		}
	}
	Shown.Sort([](const FShown& A, const FShown& B) { return A.Dist2 < B.Dist2; });
	for (int32 K = 0; K < FMath::Min(Shown.Num(), 400); ++K)
	{
		FShown& S = Shown[K];
		const TPair<uint64, uint32> CacheKey(S.Tile, S.Key);
		if (const FVector* Cached = FootprintGround.Find(CacheKey))
		{
			S.Where = *Cached;
			continue;
		}
		FHitResult Hit;
		if (World->LineTraceSingleByObjectType(Hit, S.Where + S.Up * 300.0, S.Where - S.Up * 300.0,
			FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionQueryParams(SCENE_QUERY_STAT(PanFootprintGround), false)))
		{
			S.Where = Hit.ImpactPoint;
			FootprintGround.Add(CacheKey, S.Where);   // sans sol chargé (pas de collision), on retentera
		}
	}
	const int32 Count = FMath::Min(Shown.Num(), 400);
	FootprintStats.Decals = Count;
	FootprintStats.Nearest.Reset();
	for (int32 K = 0; K < FMath::Min(Count, 8); ++K) { FootprintStats.Nearest.Add(Shown[K].Where); }
	while (FootprintDecals.Num() < Count)
	{
		UDecalComponent* D = NewObject<UDecalComponent>(this);
		D->SetDecalMaterial(FootprintMaterial);
		D->DecalSize = FVector(10.0, 9.0, 19.0);   // demi-tailles (cm) : profondeur de projection, largeur, longueur
		D->SetUsingAbsoluteLocation(true);
		D->SetUsingAbsoluteRotation(true);
		D->RegisterComponent();
		FootprintDecals.Add(D);
	}
	for (int32 K = 0; K < FootprintDecals.Num(); ++K)
	{
		UDecalComponent* D = FootprintDecals[K];
		if (K >= Count) { D->SetVisibility(false); continue; }
		const FShown& S = Shown[K];
		// Le décalque projette le long de son X local (vers le bas). Ses UV (DeferredDecal.usf) suivent
		// Z local en x et Y local en y : Z vers la pointe du pied, Y vers sa droite (UV.y croît à droite).
		const FRotator R = FRotationMatrix::MakeFromXZ(-S.Up, S.Fwd).Rotator();
		D->SetWorldLocationAndRotation(S.Where, R);
		// Profondeur (0 à 3 cm) et drapeaux passent par la couleur du décalque (DecalColor du matériau).
		D->SetDecalColor(FLinearColor(float(S.Depth / 0.03), float(S.Flags) / 255.f, 0.f, 1.f));
		D->SetVisibility(true);
	}
}
