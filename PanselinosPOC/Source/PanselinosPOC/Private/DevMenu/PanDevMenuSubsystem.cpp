// Pansélinos - Menu de test (lot E0-13, Proposition) : voir PanDevMenuSubsystem.h.
#include "DevMenu/PanDevMenuSubsystem.h"

#include "DevMenu/PanDevMenuCore.h"
#include "DevMenu/PanDevMenuRelay.h"

#include "Cleaning/PanCleaningNet.h"
#include "Cleanliness/PanCleanliness.h"
#include "Economy/PanEconomyAuthority.h"
#include "Heritage/PanHeritageCatalog.h"
#include "Slice/PanEra0Subsystem.h"

#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY(LogPanDevMenu);

namespace
{
	// Survit au rechargement de la carte en hôte (le sous-système, lui, est recréé).
	bool GPendingSecondPlayer = false;
	bool GPendingSecondPlayerHidden = false;
}

UPanDevMenuSubsystem::UPanDevMenuSubsystem() = default;
UPanDevMenuSubsystem::~UPanDevMenuSubsystem() = default;

UPanDevMenuSubsystem* UPanDevMenuSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UPanDevMenuSubsystem>() : nullptr;
}

bool UPanDevMenuSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
#if UE_BUILD_SHIPPING
	return false;
#else
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE)
		&& !FParse::Param(FCommandLine::Get(), TEXT("PanNoDevMenu"));
#endif
}

void UPanDevMenuSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Collection.InitializeDependency(UPanEra0Subsystem::StaticClass());
	Super::Initialize(Collection);
	PostLoginHandle = FGameModeEvents::GameModePostLoginEvent.AddUObject(this, &UPanDevMenuSubsystem::OnPostLogin);
}

void UPanDevMenuSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	if (InWorld.GetNetMode() == NM_Client)
	{
		return;
	}
	// Contrôleurs déjà là (joueur de l'hôte connecté avant le début de la partie).
	for (FConstPlayerControllerIterator It = InWorld.GetPlayerControllerIterator(); It; ++It)
	{
		EnsureRelay(It->Get());
	}
	if (GPendingSecondPlayer && InWorld.GetNetMode() == NM_ListenServer)
	{
		GPendingSecondPlayer = false;
		bPendingHidden = GPendingSecondPlayerHidden;
		PendingSecondPlayerAt = InWorld.GetTimeSeconds() + 3.0;  // le temps que l'écoute soit ouverte
	}
	UE_LOG(LogPanDevMenu, Display, TEXT("Menu de test prêt (F7). Proposition hors GDD, build de développement seulement."));
}

void UPanDevMenuSubsystem::Deinitialize()
{
	FGameModeEvents::GameModePostLoginEvent.Remove(PostLoginHandle);
	for (auto& Pair : Relays)
	{
		if (Pair.Value.IsValid())
		{
			Pair.Value->Destroy();
		}
	}
	Relays.Empty();
	Host.Reset();
	Super::Deinitialize();
}

TStatId UPanDevMenuSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPanDevMenuSubsystem, STATGROUP_Tickables);
}

void UPanDevMenuSubsystem::OnPostLogin(AGameModeBase* GameMode, APlayerController* NewPlayer)
{
	if (GameMode && GameMode->GetWorld() == GetWorld())
	{
		EnsureRelay(NewPlayer);
	}
}

void UPanDevMenuSubsystem::EnsureRelay(APlayerController* PC)
{
	UWorld* World = GetWorld();
	if (!PC || !World || World->GetNetMode() == NM_Client)
	{
		return;
	}
	if (const TWeakObjectPtr<APanDevMenuRelay>* Existing = Relays.Find(PC))
	{
		if (Existing->IsValid())
		{
			return;
		}
	}
	FActorSpawnParameters Params;
	Params.Owner = PC;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	if (APanDevMenuRelay* Relay = World->SpawnActor<APanDevMenuRelay>(APanDevMenuRelay::StaticClass(), FTransform::Identity, Params))
	{
		Relays.Add(PC, Relay);
	}
}

bool UPanDevMenuSubsystem::HasHost() const
{
	return Host.IsValid();
}

bool UPanDevMenuSubsystem::RefreshHost()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return false;
	}
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
	Pan::DevMenu::HostCores Cores;
	Cores.Economy = Era0 ? Era0->GetEconomy() : nullptr;
	Cores.Tools = Era0 ? Era0->GetToolHost() : nullptr;
	if (const APanCleaningNet* Net = APanCleaningNet::Get(World))
	{
		// L'acteur ne donne que la vue constante ; l'objet ne l'est pas (même remarque que pour
		// les dépôts dans tools/coop/INTEGRATION.md). À remplacer par un accesseur non constant
		// si le fil POC en ajoute un.
		if (const Pan::Contracts::ICleanAuthority* View = Net->GetCleanliness())
		{
			Cores.Mask = const_cast<Pan::Cleanliness::CleanlinessAuthority*>(static_cast<const Pan::Cleanliness::CleanlinessAuthority*>(View));
		}
	}
	if (!Cores.Economy && !Cores.Tools && !Cores.Mask)
	{
		return false;
	}
	if (!Host.IsValid())
	{
		std::vector<Pan::Contracts::HeritageObject> Objects;
		Pan::Heritage::HeritageCatalog::LoadBuiltIn().GetObjects(Objects);
		for (const Pan::Contracts::HeritageObject& O : Objects)
		{
			Cores.HeritageObjects.push_back(O.Object);
		}
		Host = MakeUnique<Pan::DevMenu::DevHost>(Cores);
		return true;
	}
	const Pan::DevMenu::HostCores& Old = Host->GetCores();
	if (Old.Economy != Cores.Economy || Old.Tools != Cores.Tools || Old.Mask != Cores.Mask)
	{
		Cores.HeritageObjects = Old.HeritageObjects;
		Host->SetCores(Cores);
	}
	return true;
}

Pan::DevMenu::Result UPanDevMenuSubsystem::ExecuteOnHost(const Pan::DevMenu::Command& Command, const FString& From)
{
	Pan::DevMenu::Result Out;
	Out.Kind = Command.Kind;
	UWorld* World = GetWorld();
	if (!RefreshHost() || !World)
	{
		Out.Status = Pan::DevMenu::ResultStatus::Unavailable;
		Out.Message = "La partie n'est pas encore prête sur l'hôte.";
		return Out;
	}
	const int64 Now = int64(World->GetTimeSeconds() * 1000.0);
	Out = Host->Execute(Command, Now);
	UE_LOG(LogPanDevMenu, Display, TEXT("Menu de test : %s (A=%lld) demandé par %s : %s"),
		UTF8_TO_TCHAR(Pan::DevMenu::CommandName(Command.Kind)), static_cast<long long>(Command.A), *From, UTF8_TO_TCHAR(Out.Message.c_str()));
	return Out;
}

void UPanDevMenuSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_Client)
	{
		return;
	}
	if (Host.IsValid())
	{
		// Les cœurs ne changent qu'au début de la partie : on les recâble une fois par seconde.
		CoresTimer -= DeltaTime;
		if (CoresTimer <= 0.0)
		{
			CoresTimer = 1.0;
			RefreshHost();
		}
		Host->Tick(int64(World->GetTimeSeconds() * 1000.0));
	}
	if (PendingSecondPlayerAt >= 0.0 && World->GetTimeSeconds() >= PendingSecondPlayerAt)
	{
		PendingSecondPlayerAt = -1.0;
		SpawnSecondPlayerProcess(bPendingHidden);
	}
}

void UPanDevMenuSubsystem::LaunchSecondPlayer(APlayerController* Requester, bool bHidden)
{
	UWorld* World = GetWorld();
	if (!World || !Requester)
	{
		return;
	}
	const ENetMode Mode = World->GetNetMode();
	if (Mode == NM_ListenServer)
	{
		SpawnSecondPlayerProcess(bHidden);
		return;
	}
	if (Mode == NM_Standalone)
	{
		// Solo : la partie doit écouter. On recharge la même carte en hôte, puis on lance l'instance.
		GPendingSecondPlayer = true;
		GPendingSecondPlayerHidden = bHidden;
		const FString Map = UWorld::RemovePIEPrefix(World->GetPackage()->GetName());
		UE_LOG(LogPanDevMenu, Display, TEXT("Menu de test : rechargement de %s en hôte pour un 2e joueur."), *Map);
		Requester->ConsoleCommand(FString::Printf(TEXT("open %s?listen"), *Map));
	}
}

void UPanDevMenuSubsystem::SpawnSecondPlayerProcess(bool bHidden) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}
	const int32 Port = World->URL.Port > 0 ? World->URL.Port : 7777;
	FString Args;
#if WITH_EDITOR
	// UnrealEditor.exe -game : le projet d'abord.
	Args += FString::Printf(TEXT("\"%s\" "), *FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()));
#endif
	Args += FString::Printf(TEXT("127.0.0.1:%d -game -nosplash -log=Pan_Joueur2.log"), Port);
	Args += bHidden ? TEXT(" -RenderOffscreen -nosound") : TEXT(" -windowed -ResX=960 -ResY=540 -WinX=60 -WinY=60");
	const FString Exe = FPlatformProcess::ExecutablePath();
	uint32 ProcessId = 0;
	FProcHandle Proc = FPlatformProcess::CreateProc(*Exe, *Args, true, false, false, &ProcessId, 0, nullptr, nullptr);
	UE_LOG(LogPanDevMenu, Display, TEXT("Menu de test : 2e joueur %s (%s %s), processus %u."),
		Proc.IsValid() ? TEXT("lancé") : TEXT("NON lancé"), *Exe, *Args, ProcessId);
	FPlatformProcess::CloseProc(Proc);
}
