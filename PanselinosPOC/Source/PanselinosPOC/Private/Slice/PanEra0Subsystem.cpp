// Pansélinos - E0-12 : voir PanEra0Subsystem.h.
#include "Slice/PanEra0Subsystem.h"

#include "CleaningTools/PanCleaningToolComponent.h"
#include "CleaningTools/PanPlayerTools.h"
#include "Contracts/PanContracts.h"
#include "Depot/PanDepotActor.h"
#include "Economy/PanEconomyAuthority.h"
#include "Economy/PanEconomyCatalog.h"
#include "Hq/PanHq.h"
#include "Hub/PanHubActor.h"
#include "Misc/CommandLine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Telemetry/PanTelemetrySubsystem.h"

#include <string>
#include <vector>

DEFINE_LOG_CATEGORY_STATIC(LogPanSlice, Log, All);

/** Après chaque achat : l'hôte des outils et les composants d'outils relisent l'économie (E0-3). */
struct UPanEra0Subsystem::FSink final : public Pan::Contracts::IGameEventSink
{
	UPanEra0Subsystem* Owner = nullptr;
	void OnGameEvent(const Pan::Contracts::GameEvent& Event) override
	{
		if (Event.Type != Pan::Contracts::GameEventType::PurchaseCompleted || !Owner)
		{
			return;
		}
		Owner->ResyncTools();
	}
};

/** L'économie telle que la voient les outils : un nœud qui arrive en capsule (QG, E0-18) n'est
 *  débloqué qu'à l'atterrissage. Tout le reste passe tel quel. */
struct UPanEra0Subsystem::FToolEconomyView final : public Pan::Contracts::IEconomyAuthority
{
	UPanEra0Subsystem* Owner = nullptr;
	Pan::Contracts::IEconomyAuthority* Inner() const { return Owner ? Owner->Economy.Get() : nullptr; }
	Pan::Contracts::TxRecord Submit(const Pan::Contracts::TxRequest& Request) override
	{
		return Inner() ? Inner()->Submit(Request) : Pan::Contracts::TxRecord{};
	}
	Pan::Contracts::WalletView GetWallet() const override { return Inner() ? Inner()->GetWallet() : Pan::Contracts::WalletView{}; }
	void GetMatrix(std::vector<Pan::Contracts::MatrixNodeView>& Out) const override { if (Inner()) Inner()->GetMatrix(Out); }
	Pan::Contracts::ToolModifiers GetToolModifiers(Pan::Contracts::ToolId Tool) const override
	{
		return Inner() ? Inner()->GetToolModifiers(Tool) : Pan::Contracts::ToolModifiers{};
	}
	bool IsToolUnlocked(Pan::Contracts::ToolId Tool) const override
	{
		if (!Inner() || !Inner()->IsToolUnlocked(Tool)) return false;
		return !Owner->Hq || Owner->Hq->IsNodeDelivered(Pan::Contracts::KeyToId(Pan::Contracts::ToolKey(Tool)));
	}
	bool IsMachineUnlocked(Pan::Contracts::MachineId Machine) const override
	{
		if (!Inner() || !Inner()->IsMachineUnlocked(Machine)) return false;
		return !Owner->Hq || Owner->Hq->IsNodeDelivered(Pan::Contracts::KeyToId(Pan::Contracts::MachineKey(Machine)));
	}
	uint64_t StateHash() const override { return Inner() ? Inner()->StateHash() : 0; }
};

const Pan::Contracts::IEconomyAuthority* UPanEra0Subsystem::GetToolEconomy() const
{
	return Economy ? static_cast<const Pan::Contracts::IEconomyAuthority*>(ToolEconomy.Get()) : nullptr;
}

void UPanEra0Subsystem::SetHq(const Pan::Hq::HqAuthority* InHq, bool bResync)
{
	Hq = InHq;
	if (bResync) ResyncTools();
}

void UPanEra0Subsystem::ResyncTools()
{
	if (Tools && Economy)
	{
		Tools->SyncEconomy(GetToolEconomy());
	}
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<APawn> It(World); It; ++It)
		{
			if (UPanCleaningToolComponent* Comp = It->FindComponentByClass<UPanCleaningToolComponent>())
			{
				Comp->RefreshEconomy();
			}
		}
	}
}

UPanEra0Subsystem::UPanEra0Subsystem() = default;
UPanEra0Subsystem::~UPanEra0Subsystem() = default;

UPanEra0Subsystem* UPanEra0Subsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UPanEra0Subsystem>() : nullptr;
}

bool UPanEra0Subsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UPanEra0Subsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Bus = MakeUnique<Pan::Contracts::GameEventBus>();
	ToolEconomy = MakeShared<FToolEconomyView>();
	ToolEconomy->Owner = this;
}

Pan::Economy::EconomyAuthority* UPanEra0Subsystem::GetEconomy() const
{
	return Economy.Get();
}

int64 UPanEra0Subsystem::NowMs() const
{
	const UWorld* World = GetWorld();
	return World ? int64(World->GetTimeSeconds() * 1000.0) : 0;
}

void UPanEra0Subsystem::Publish(uint16 Type, uint32 Player, int64 Value, uint64 Ref)
{
	Pan::Contracts::GameEvent E;
	E.Type = static_cast<Pan::Contracts::GameEventType>(Type);
	E.Player = Player;
	E.TimeMs = NowMs();
	E.Value = Value;
	E.Ref = Ref;
	Bus->Publish(E);
}

void UPanEra0Subsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	const bool bAuthority = InWorld.GetNetMode() != NM_Client;

	{
		// Économie (E0-4), lue dans Data/Balance/ere0.json (E0-5) : la Vérité sur l'hôte et en solo, un
		// miroir sur un client (tenu à jour par la coop E0-10).
		FString Json;
		const FString Path = FPaths::Combine(FPaths::ProjectDir(), TEXT("Data"), TEXT("Balance"), TEXT("ere0.json"));
		Pan::Economy::EconomyCatalog Catalog;
		std::vector<std::string> Errors;
		if (FFileHelper::LoadFileToString(Json, *Path))
		{
			const FTCHARToUTF8 Utf8(*Json);
			if (Pan::Economy::LoadCatalogFromJson(std::string(Utf8.Get(), Utf8.Length()), Catalog, Errors))
			{
				Pan::Economy::EconomyOptions Options;
				Options.bIsAuthority = bAuthority;
				Economy = MakeShared<Pan::Economy::EconomyAuthority>(Catalog, Options);
				// Achats, ventes et déblocages sur le bus : le QG (capsules), le son, le récit et la
				// télémétrie les attendent. Rien ne les y branchait jusqu'ici.
				Economy->SetEventSink(Bus.Get());
			}
		}
		if (!Economy)
		{
			UE_LOG(LogPanSlice, Error, TEXT("Économie : %s illisible (%s)."), *Path,
				Errors.empty() ? TEXT("fichier absent") : UTF8_TO_TCHAR(Errors.front().c_str()));
		}
	}
	if (bAuthority)
	{

		// Hôte des outils (E0-3).
		Tools = MakeShared<Pan::CleaningTools::ToolHost>(UPanCleaningToolComponent::LoadToolBalance());
		if (Economy)
		{
			Tools->SyncEconomy(GetToolEconomy());
		}
		PurchaseSink = MakeShared<FSink>();
		PurchaseSink->Owner = this;
		Bus->Subscribe(PurchaseSink.Get());

		// Dépôts de la carte.
		for (TActorIterator<APanDepotActor> It(&InWorld); It; ++It)
		{
			It->SetEconomy(Economy.Get());
		}
	}

	// Hub (vague 3) : QG, pas de tir, art et son, sur chaque machine d'une carte qui a un dépôt.
	if (!FParse::Param(FCommandLine::Get(), TEXT("PanSansHub")))
	{
		bool bHasDepot = false;
		for (TActorIterator<APanDepotActor> It(&InWorld); It; ++It) { bHasDepot = true; break; }
		if (bHasDepot)
		{
			FActorSpawnParameters Params;
			Params.Name = TEXT("PanHub");
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			InWorld.SpawnActor<APanHubActor>(APanHubActor::StaticClass(), FTransform::Identity, Params);
		}
	}

	// Télémétrie (E0-11) : une session par partie, clé = carte + heure de lancement de l'hôte.
	if (UGameInstance* GI = InWorld.GetGameInstance())
	{
		if (UPanTelemetrySubsystem* Telemetry = GI->GetSubsystem<UPanTelemetrySubsystem>())
		{
			const FString MapName = InWorld.GetMapName();
			Telemetry->StartSession(FString::Printf(TEXT("%s-%s"), *MapName, *FDateTime::UtcNow().ToString(TEXT("%Y%m%d-%H%M"))),
				MapName, 1, bAuthority, 1);
			if (Pan::Contracts::IGameEventSink* Sink = Telemetry->GetEventSink())
			{
				Bus->Subscribe(Sink);
				bTelemetry = true;
			}
		}
	}

	UE_LOG(LogPanSlice, Display, TEXT("Ère 0 : bus prêt (%s), économie %s, hôte des outils %s."),
		bAuthority ? TEXT("hôte") : TEXT("client"), Economy ? TEXT("oui") : TEXT("non"), Tools ? TEXT("oui") : TEXT("non"));
}

void UPanEra0Subsystem::StartSessionOnce()
{
	// Publié quand le joueur local est branché (récit, son, visière abonnés) : sinon l'accueil de
	// P.É.N.É.L.O.P.E. et le premier objectif partiraient dans le vide.
	if (bSessionStarted || !Tools)
	{
		return;
	}
	bSessionStarted = true;
	Publish(uint16(Pan::Contracts::GameEventType::SessionStarted), Pan::Contracts::kNoPlayer, 0, 42);
}

void UPanEra0Subsystem::Deinitialize()
{
	if (bTelemetry)
	{
		if (UWorld* World = GetWorld())
		{
			if (UGameInstance* GI = World->GetGameInstance())
			{
				if (UPanTelemetrySubsystem* Telemetry = GI->GetSubsystem<UPanTelemetrySubsystem>())
				{
					Bus->Unsubscribe(Telemetry->GetEventSink());
					Telemetry->EndSession();
				}
			}
		}
	}
	if (PurchaseSink)
	{
		Bus->Unsubscribe(PurchaseSink.Get());
	}
	Super::Deinitialize();
}
