// Pansélinos - Menu de test (lot E0-13, Proposition) : voir PanDevMenuSubsystem.h.
#include "DevMenu/PanDevMenuSubsystem.h"

#include "DevMenu/PanDevMenuCore.h"
#include "DevMenu/PanDevMenuModel.h"
#include "DevMenu/PanDevMenuRelay.h"
#include "DevMenu/PanDevMenuTuning.h"
#include "PanDevMenuTuningTargets.h"

#include "Cleaning/PanCleaningNet.h"
#include "Cleanliness/PanCleanliness.h"
#include "Economy/PanEconomyAuthority.h"
#include "Heritage/PanHeritageCatalog.h"
#include "Slice/PanEra0Subsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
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
UPanDevMenuSubsystem::UPanDevMenuSubsystem(FVTableHelper& Helper) : Super(Helper) {}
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
	Tunings = MakeUnique<Pan::DevMenu::TuningState>();
	TuningAvailable.Init(false, int32(Pan::DevMenu::TuningDefs().size()));
}

void UPanDevMenuSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	LoadTunings();
	TuningTimer = 0.5;  // première écriture une fois les acteurs du POC lancés (BeginPlay, options de lancement)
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
	SaveTuningsIfChanged();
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
	if (APanCleaningNet* Net = APanCleaningNet::Get(World))
	{
		Cores.Mask = Net->GetMutableCleanliness();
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
	if (!World)
	{
		return;
	}
	// Réglages, sur chaque machine : tout de suite après un changement, sinon deux fois par seconde
	// (cibles apparues entre-temps, valeurs remises par le jeu).
	TuningTimer -= DeltaTime;
	if (Tunings.IsValid() && (TuningTimer <= 0.0 || Tunings->Revision() != AppliedRevision))
	{
		const bool bTimer = TuningTimer <= 0.0;
		if (bTimer)
		{
			TuningTimer = 0.5;
		}
		ApplyTunings();
		if (bTimer)
		{
			SaveTuningsIfChanged();
		}
	}
	if (World->GetNetMode() == NM_Client)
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

// ----------------------------------------------------------------------------
// Réglages
// ----------------------------------------------------------------------------

namespace
{
	FString TuningFilePath()
	{
		return FPaths::Combine(FPaths::ProjectSavedDir(), UTF8_TO_TCHAR(Pan::DevMenu::kTuningFileName));
	}

	std::string TuningUtf8(const FString& S)
	{
		return std::string(TCHAR_TO_UTF8(*S));
	}

	/** Lignes de partie d'un fichier, gardées telles quelles (client). */
	FString GameLinesOf(const FString& Text)
	{
		Pan::DevMenu::TuningState Tmp;
		Tmp.Parse(TuningUtf8(Text), Pan::DevMenu::TuningScope::Game, false);
		return UTF8_TO_TCHAR(Tmp.Serialize(Pan::DevMenu::TuningScope::Game, false).c_str());
	}
}

bool UPanDevMenuSubsystem::IsClient() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() == NM_Client;
}

void UPanDevMenuSubsystem::LoadTunings()
{
	using namespace Pan::DevMenu;
	const TCHAR* Cmd = FCommandLine::Get();
	// Essais automatiques (toujours en -RenderOffscreen) : les réglages de l'utilisateur fausseraient
	// les mesures. -PanReglages les force, -PanNoReglages les coupe toujours.
	bPersistTunings = !FParse::Param(Cmd, TEXT("PanNoReglages"))
		&& (!FParse::Param(Cmd, TEXT("RenderOffscreen")) || FParse::Param(Cmd, TEXT("PanReglages")));
	if (!bPersistTunings)
	{
		UE_LOG(LogPanDevMenu, Display, TEXT("Réglages personnels ignorés (essai automatique ou -PanNoReglages)."));
		return;
	}
	FString Text;
	if (!FFileHelper::LoadFileToString(Text, *TuningFilePath()))
	{
		LastSavedTunings.Empty();
		return;
	}
	const TuningParseReport Local = Tunings->Parse(TuningUtf8(Text), TuningScope::Local, false);
	int32 Game = 0;
	if (IsClient())
	{
		// La partie appartient à l'hôte : on garde nos lignes pour la prochaine partie qu'on hébergera.
		ClientFileGameTunings = GameLinesOf(Text);
	}
	else
	{
		Game = Tunings->Parse(TuningUtf8(Text), TuningScope::Game, false).Applied;
	}
	LastSavedTunings = Text;
	const int32 Count = Local.Applied + Game;
	UE_LOG(LogPanDevMenu, Display, TEXT("Réglages personnels : %d valeur(s) lue(s) dans %s (%d inconnue(s), %d illisible(s))."),
		Count, *TuningFilePath(), Local.Unknown, Local.Malformed);
	if (Count > 0 && GEngine)
	{
		GEngine->AddOnScreenDebugMessage(-1, 10.f, FColor(255, 200, 90),
			FString::Printf(TEXT("Réglages personnels : %d valeur(s) changée(s) (F7 > Réglages pour les voir ou tout remettre)."), Count));
	}
}

void UPanDevMenuSubsystem::SaveTuningsIfChanged()
{
	using namespace Pan::DevMenu;
	if (!bPersistTunings || !Tunings.IsValid())
	{
		return;
	}
	FString Text = UTF8_TO_TCHAR(Tunings->Serialize(TuningScope::Local, true).c_str());
	Text += IsClient() ? ClientFileGameTunings : FString(UTF8_TO_TCHAR(Tunings->Serialize(TuningScope::Game, false).c_str()));
	if (Text == LastSavedTunings)
	{
		return;
	}
	if (FFileHelper::SaveStringToFile(Text, *TuningFilePath(), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		LastSavedTunings = Text;
	}
	else
	{
		UE_LOG(LogPanDevMenu, Warning, TEXT("Réglages : impossible d'écrire %s."), *TuningFilePath());
	}
}

void UPanDevMenuSubsystem::ApplyTunings()
{
	using namespace Pan::DevMenu;
	UWorld* World = GetWorld();
	if (!World || !Tunings.IsValid())
	{
		return;
	}
	const std::vector<TuningDef>& Defs = TuningDefs();
	for (int32 I = 0; I < int32(Defs.size()); ++I)
	{
		const TuningDef& D = Defs[size_t(I)];
		double Current = 0.0;
		TuningAvailable[I] = FPanTuningTargets::Read(World, D, Current);
		if (!TuningAvailable[I])
		{
			continue;
		}
		if (!Tunings->HasCapturedDefault(D.Id))
		{
			double Default = Current;
			FPanTuningTargets::ReadDefault(World, D, Default);
			Tunings->CaptureDefault(D.Id, Default);
		}
		const FString Key = UTF8_TO_TCHAR(D.Id);
		// On n'écrit que ce que l'utilisateur a changé (et on rétablit le défaut d'un réglage remis) :
		// le reste appartient au jeu.
		if (Tunings->IsOverridden(D.Id) || TuningsWritten.Contains(Key))
		{
			FPanTuningTargets::Write(World, D, Tunings->Value(D.Id));
			if (Tunings->IsOverridden(D.Id))
			{
				TuningsWritten.Add(Key);
			}
			else
			{
				TuningsWritten.Remove(Key);
			}
		}
	}
	AppliedRevision = Tunings->Revision();
}

void UPanDevMenuSubsystem::SetTuningFromMenu(APanDevMenuRelay* From, const FString& Id, double Value, uint8 Op)
{
	using namespace Pan::DevMenu;
	const TuningDef* Def = FindTuning(TuningUtf8(Id));
	if (!Def || !Tunings.IsValid())
	{
		return;
	}
	if (Def->Scope == TuningScope::Game)
	{
		if (!IsClient())
		{
			SetGameTuningAsHost(Id, Value, Op, TEXT("l'hôte"));
			return;
		}
		if (From)
		{
			From->ServerSetTuning(Id, Value, Op);
		}
	}
	// Local, ou partie chez un client en attendant la liste de l'hôte (qui fait foi).
	if (Op == 1)
	{
		Tunings->Reset(Def->Id);
	}
	else
	{
		Tunings->Set(Def->Id, Value);
	}
}

void UPanDevMenuSubsystem::ResetLocalTunings()
{
	if (Tunings.IsValid())
	{
		Tunings->ResetScope(Pan::DevMenu::TuningScope::Local);
	}
}

void UPanDevMenuSubsystem::SetGameTuningAsHost(const FString& Id, double Value, uint8 Op, const FString& From)
{
	using namespace Pan::DevMenu;
	if (!Tunings.IsValid() || IsClient())
	{
		return;
	}
	if (Op == 2)
	{
		Tunings->ResetScope(TuningScope::Game);
	}
	else
	{
		const TuningDef* Def = FindTuning(TuningUtf8(Id));
		if (!Def || Def->Scope != TuningScope::Game)
		{
			UE_LOG(LogPanDevMenu, Warning, TEXT("Réglage de partie inconnu « %s » demandé par %s : ignoré."), *Id, *From);
			return;
		}
		if (Op == 1)
		{
			Tunings->Reset(Def->Id);
		}
		else
		{
			Tunings->Set(Def->Id, Value);
		}
	}
	UE_LOG(LogPanDevMenu, Display, TEXT("Réglage de partie %s (op %d, %g) par %s."), Id.IsEmpty() ? TEXT("(tous)") : *Id, int32(Op), Value, *From);
	BroadcastGameTunings();
}

FString UPanDevMenuSubsystem::GameTuningSnapshot() const
{
	return Tunings.IsValid() ? FString(UTF8_TO_TCHAR(Tunings->Serialize(Pan::DevMenu::TuningScope::Game, false).c_str())) : FString();
}

void UPanDevMenuSubsystem::BroadcastGameTunings()
{
	const FString Snapshot = GameTuningSnapshot();
	for (auto& Pair : Relays)
	{
		if (APanDevMenuRelay* Relay = Pair.Value.Get())
		{
			Relay->ClientTuning(Snapshot);
		}
	}
}

void UPanDevMenuSubsystem::ApplyGameTuningSnapshot(const FString& Snapshot)
{
	if (Tunings.IsValid() && IsClient())
	{
		Tunings->Parse(TuningUtf8(Snapshot), Pan::DevMenu::TuningScope::Game, true);
	}
}

void UPanDevMenuSubsystem::FillTuningViews(Pan::DevMenu::MenuContext& Ctx) const
{
	using namespace Pan::DevMenu;
	Ctx.Tunings.clear();
	Ctx.TuningsChanged = 0;
	if (!Tunings.IsValid())
	{
		return;
	}
	const std::vector<TuningDef>& Defs = TuningDefs();
	for (int32 I = 0; I < int32(Defs.size()); ++I)
	{
		MenuContext::TuningView V;
		V.Id = Defs[size_t(I)].Id;
		V.Value = Tunings->Value(V.Id);
		V.Default = Tunings->Default(V.Id);
		V.bOverridden = Tunings->IsOverridden(V.Id);
		V.bAvailable = TuningAvailable.IsValidIndex(I) && TuningAvailable[I];
		Ctx.Tunings.push_back(V);
	}
	Ctx.TuningsChanged = Tunings->CountOverridden(TuningScope::Local) + Tunings->CountOverridden(TuningScope::Game);
}

