// Pansélinos - Menu de test (lot E0-13, Proposition) : voir PanDevMenuRelay.h.
#include "DevMenu/PanDevMenuRelay.h"

#include "DevMenu/PanDevMenuCore.h"
#include "DevMenu/PanDevMenuModel.h"
#include "DevMenu/PanDevMenuSubsystem.h"
#include "DevMenu/PanDevMenuTuning.h"
#include "SPanDevMenu.h"

#include "CleaningTools/PanCleaningToolComponent.h"
#include "CleaningTools/PanPlayerTools.h"
#include "Depot/PanDepotActor.h"
#include "Economy/PanEconomyAuthority.h"
#include "Heritage/PanHeritageCatalog.h"
#include "MoonCharacter.h"
#include "MoonFlyer.h"
#include "PanMoon.h"
#include "PanPlayerController.h"
#include "PanWorldSetup.h"
#include "Sky/PanSky.h"
#include "Slice/PanEra0Subsystem.h"
#include "UI/PanVisorHUD.h"

#include "CesiumGeoreference.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerState.h"
#include "HAL/IConsoleManager.h"
#include "Widgets/SWeakWidget.h"

#include <cstdlib>
#include <cstring>
#include <string>

namespace
{
	namespace Dm = Pan::DevMenu;
	namespace Ct = Pan::Contracts;

	std::string ToUtf8(const FString& S)
	{
		return std::string(TCHAR_TO_UTF8(*S));
	}

	const TCHAR* ToolLabel(int32 Tool)
	{
		switch (Tool)
		{
		case 1: return TEXT("Brosse à dents");
		case 2: return TEXT("Balayette");
		case 3: return TEXT("Balai-brosse industriel");
		case 4: return TEXT("Aspirateur dorsal");
		default: return TEXT("?");
		}
	}
}

APanDevMenuRelay::APanDevMenuRelay()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = true;
	bOnlyRelevantToOwner = true;
	bAlwaysRelevant = false;
	SetReplicatingMovement(false);
	SetNetUpdateFrequency(1.f);
	SetHidden(true);
	Model = MakeShared<Dm::MenuModel>();
	LocalOverrides = MakeUnique<std::vector<Dm::ToolOverride>>();
}

APanDevMenuRelay::APanDevMenuRelay(FVTableHelper& Helper) : Super(Helper) {}
APanDevMenuRelay::~APanDevMenuRelay() = default;

APlayerController* APanDevMenuRelay::GetOwningPC() const
{
	return Cast<APlayerController>(GetOwner());
}

bool APanDevMenuRelay::IsLocal() const
{
	const APlayerController* PC = GetOwningPC();
	return PC && PC->IsLocalController();
}

void APanDevMenuRelay::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (Model.IsValid() && Model->IsOpen() && IsLocal())
	{
		SetOpen(false);
	}
	RemoveWidget();
	Super::EndPlay(EndPlayReason);
}

void APanDevMenuRelay::BeginPlay()
{
	Super::BeginPlay();
	// Client : la partie (brosse, écarts au réel) suit les réglages de l'hôte.
	if (!HasAuthority() && IsLocal())
	{
		ServerRequestTuning();
	}
}

void APanDevMenuRelay::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
#if !UE_BUILD_SHIPPING
	if (IsLocal())
	{
		TickLocal(DeltaSeconds);
	}
#endif
}

// ---------------------------------------------------------------------------------------------
// Machine du joueur
// ---------------------------------------------------------------------------------------------

void APanDevMenuRelay::TickLocal(float DeltaSeconds)
{
	APlayerController* PC = GetOwningPC();
	if (!PC)
	{
		return;
	}
	if (!bTickOrdered)
	{
		// Lire la touche après que le contrôleur a traité les entrées de la trame.
		bTickOrdered = true;
		AddTickPrerequisiteActor(PC);
	}
	if (!Model->IsOpen() && PC->WasInputKeyJustPressed(MenuKey))
	{
		SetOpen(true);
	}
	if (Model->IsOpen())
	{
		if (Widget.IsValid() && FSlateApplication::IsInitialized() && !Widget->HasKeyboardFocus())
		{
			FSlateApplication::Get().SetKeyboardFocus(Widget, EFocusCause::SetDirectly);
		}
		std::vector<Dm::Activation> Acts;
		Model->TakeActivations(Acts);
		for (const Dm::Activation& A : Acts)
		{
			Run(A);
		}
		if (!Acts.empty() && Widget.IsValid())
		{
			Widget->Refresh();
		}
		// Réglages : défauts lus sur le jeu, cibles apparues, valeurs venues de l'hôte.
		TuningRefreshTimer -= DeltaSeconds;
		if (TuningRefreshTimer <= 0.0)
		{
			TuningRefreshTimer = 0.25;
			RefreshTunings(false);
		}
	}

	ApplySpeeds();
	ApplyLocalOverrides();
	TryPendingEquip();

	if (SunCompression > 0.0 && LunarHour >= 0.0)
	{
		LunarHour = Dm::AdvanceLunarHour(LunarHour, DeltaSeconds, SunCompression);
		SunApplyTimer += DeltaSeconds;
		if (SunApplyTimer >= 0.1)
		{
			SunApplyTimer = 0.0;
			ApplySun();
			if (Dm::Entry* E = Model->Find(Dm::Ids::SunHour))
			{
				E->Value = LunarHour;
			}
		}
	}
}

void APanDevMenuRelay::SetOpen(bool bOpen)
{
	APlayerController* PC = GetOwningPC();
	if (!PC)
	{
		return;
	}
	if (bOpen)
	{
		if (!bBuilt)
		{
			BuildMenu();
		}
		else
		{
			RefreshDynamicOptions();
		}
		EnsureWidget();
		if (!Widget.IsValid())
		{
			return;
		}
		Model->SetOpen(true);
		Widget->SetVisibility(EVisibility::Visible);
		Widget->Refresh();
		// Interface seule : le clavier pilote le menu, le jeu ne reçoit rien (pas de clic qui nettoie,
		// pas d'Échap qui quitte). Le monde continue de tourner.
		FInputModeUIOnly Mode;
		Mode.SetWidgetToFocus(Widget);
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		PC->FlushPressedKeys();
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
		return;
	}
	Model->SetOpen(false);
	if (Widget.IsValid())
	{
		Widget->SetVisibility(EVisibility::Collapsed);
	}
	// Retour au mode d'avant : celui de la visière si sa Matrice est ouverte (E0-7), sinon le jeu seul.
	bool bMatrixOpen = false;
	if (const APanVisorHUD* Visor = Cast<APanVisorHUD>(PC->GetHUD()))
	{
		bMatrixOpen = Visor->GetModel() && Visor->GetModel()->IsMatrixOpen();
	}
	if (bMatrixOpen)
	{
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		Mode.SetHideCursorDuringCapture(false);
		PC->SetInputMode(Mode);
		PC->SetShowMouseCursor(true);
	}
	else
	{
		PC->SetInputMode(FInputModeGameOnly());
		PC->SetShowMouseCursor(false);
	}
}

void APanDevMenuRelay::EnsureWidget()
{
	if (Widget.IsValid())
	{
		return;
	}
	APlayerController* PC = GetOwningPC();
	UGameViewportClient* Viewport = nullptr;
	if (ULocalPlayer* LP = PC ? PC->GetLocalPlayer() : nullptr)
	{
		Viewport = LP->ViewportClient;
	}
	if (!Viewport && GEngine)
	{
		Viewport = GEngine->GameViewport;
	}
	if (!Viewport)
	{
		return;
	}
	TWeakObjectPtr<APanDevMenuRelay> Self(this);
	SAssignNew(Widget, SPanDevMenu)
		.Model(Model)
		.OnClose(FSimpleDelegate::CreateLambda([Self]() { if (Self.IsValid()) Self->SetOpen(false); }));
	Container = SNew(SWeakWidget).PossiblyNullContent(Widget);
	Viewport->AddViewportWidgetContent(Container.ToSharedRef(), 50);  // au-dessus de la visière (10)
}

void APanDevMenuRelay::RemoveWidget()
{
	if (Container.IsValid())
	{
		UGameViewportClient* Viewport = nullptr;
		if (APlayerController* PC = GetOwningPC())
		{
			if (ULocalPlayer* LP = PC->GetLocalPlayer()) Viewport = LP->ViewportClient;
		}
		if (!Viewport && GEngine) Viewport = GEngine->GameViewport;
		if (Viewport) Viewport->RemoveViewportWidgetContent(Container.ToSharedRef());
	}
	Container.Reset();
	Widget.Reset();
}

void APanDevMenuRelay::BuildMenu()
{
	bBuilt = true;
	UWorld* World = GetWorld();
	Dm::MenuContext Ctx;
	Ctx.bIsHost = HasAuthority();
	Ctx.bCoop = World && World->GetNetMode() != NM_Standalone;

	for (int32 T = 1; T <= Ct::kNumEra0Tools; ++T)
	{
		Ctx.Tools.push_back({ std::to_string(T), ToUtf8(ToolLabel(T)) });
	}
	if (const UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World))
	{
		if (const Pan::Economy::EconomyAuthority* Economy = Era0->GetEconomy())
		{
			for (const auto& Node : Economy->GetCatalog().Nodes)
			{
				Ctx.MatrixNodes.push_back({ std::to_string(Node.Id), Node.Key });
				for (const Ct::MatrixEffect& E : Node.Effects)
				{
					if (E.Kind == Ct::MatrixEffectKind::UnlockMachine && E.Machine == Ct::MachineId::RideOnScrubber) ScrubberNode = Node.Id;
				}
			}
		}
	}

	// Heure lunaire de départ : celle du Soleil du POC (-PanSunElevation, -PanSunAzimuth).
	for (TActorIterator<APanWorldSetup> It(World); It; ++It)
	{
		const double Morning = Dm::MorningHourForElevation(It->SunElevationDeg, FPanMoon::Apollo11Lat);
		Ctx.LunarHour = It->SunAzimuthDeg > 180.f ? 24.0 - Morning : Morning;
		break;
	}

	// Réglages (en tête du menu).
	if (const UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(World))
	{
		Sub->FillTuningViews(Ctx);
	}

	// Variables de la console déclarées par les lots (« pan.* ») : une bascule chacune, sauf celles
	// que la section Réglages tient déjà.
	IConsoleManager::Get().ForEachConsoleObjectThatStartsWith(FConsoleObjectVisitor::CreateLambda(
		[&Ctx](const TCHAR* Name, IConsoleObject* Obj)
		{
			for (const Dm::TuningDef& D : Dm::TuningDefs())
			{
				if (D.Target == Dm::TuningTarget::ConsoleVar && FCString::Stricmp(Name, UTF8_TO_TCHAR(D.TargetName)) == 0)
				{
					return;
				}
			}
			if (IConsoleVariable* V = Obj ? Obj->AsVariable() : nullptr)
			{
				if (V->IsVariableBool() || V->IsVariableInt())
				{
					Ctx.ExtraToggles.push_back({ ToUtf8(Name), ToUtf8(Name) });
				}
			}
		}), TEXT("pan."));

	Model->SetSections(Dm::BuildDefaultSections(Ctx));
	for (const Dm::ChoiceItem& V : Ctx.ExtraToggles)
	{
		if (Dm::Entry* E = Model->Find(std::string(Dm::Ids::CVarPrefix) + V.Id))
		{
			const IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(UTF8_TO_TCHAR(V.Id.c_str()));
			E->bOn = Var && Var->GetInt() != 0;
		}
	}
	if (const APlayerController* PC = GetOwningPC())
	{
		if (const APanVisorHUD* Visor = Cast<APanVisorHUD>(PC->GetHUD()))
		{
			if (Dm::Entry* E = Model->Find(Dm::Ids::Measures)) E->bOn = Visor->bShowMeasures;
		}
	}
	RefreshDynamicOptions();
}

void APanDevMenuRelay::RefreshDynamicOptions()
{
	UWorld* World = GetWorld();
	const ACesiumGeoreference* Geo = FPanMoon::Find(World);
	Places.Reset();
	std::vector<std::string> Labels, Keys;
	auto Add = [&](const std::string& Key, const std::string& Label, double Lat, double Lon)
	{
		Places.Add(UTF8_TO_TCHAR(Key.c_str()), FVector2D(Lat, Lon));
		Keys.push_back(Key);
		Labels.push_back(Label);
	};
	const Dm::GeoPoint Lm{ FPanMoon::Apollo11Lat, FPanMoon::Apollo11Lon };
	const Dm::GeoPoint Start{ FPanMoon::StartLat, FPanMoon::StartLon };
	for (const Dm::NamedPoint& P : Dm::FixedTeleportPoints(Lm, Start))
	{
		Add(P.Key, P.Label, P.Where.LatDeg, P.Where.LonDeg);
	}
	if (Geo)
	{
		int32 N = 0;
		for (TActorIterator<APanDepotActor> It(World); It; ++It)
		{
			// UnrealToLlh : X = longitude, Y = latitude. 6 m à l'est du pylône : à portée (4 m) en deux pas.
			const FVector Llh = FPanMoon::UnrealToLlh(Geo, It->GetActorLocation());
			const Dm::GeoPoint Near = Dm::OffsetEastNorth(Dm::GeoPoint{ Llh.Y, Llh.X }, 3.0, 0.0);
			Add("depot_" + std::to_string(++N), N == 1 ? "Dépôt" : "Dépôt " + std::to_string(N), Near.LatDeg, Near.LonDeg);
		}
	}
	const Pan::Heritage::HeritageCatalog Heritage = Pan::Heritage::HeritageCatalog::LoadBuiltIn();
	for (const auto& O : Heritage.Objects())
	{
		const Dm::GeoPoint Near = Dm::OffsetEastNorth(Dm::GeoPoint{ O.LatDeg, O.LonDeg }, O.FootprintRadiusM + 3.0, 0.0);
		Add("patrimoine_" + O.Base.Key, "Patrimoine : " + O.Base.Key + (O.Base.bEstimatedPosition ? " (position estimée)" : ""), Near.LatDeg, Near.LonDeg);
	}
	Model->SetOptions(Dm::Ids::GoTo, Labels, Keys);

	if (const UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World))
	{
		if (const Pan::Economy::EconomyAuthority* Economy = Era0->GetEconomy())
		{
			std::vector<std::string> NodeLabels, NodeIds;
			for (const auto& Node : Economy->GetCatalog().Nodes)
			{
				const bool bOwned = Economy->IsNodePurchased(Node.Id);
				NodeLabels.push_back(Node.Key + (bOwned ? " (acheté)" : ""));
				NodeIds.push_back(std::to_string(Node.Id));
			}
			Model->SetOptions(Dm::Ids::BuyNode, NodeLabels, NodeIds);
		}
	}
}

void APanDevMenuRelay::Status(const FString& Text, bool bError)
{
	const UWorld* World = GetWorld();
	Model->PushStatus(ToUtf8(Text), bError, World ? int64(World->GetTimeSeconds() * 1000.0) : 0);
	if (Widget.IsValid())
	{
		Widget->Refresh();
	}
}

void APanDevMenuRelay::ShowResult(const Dm::Result& R)
{
	const bool bError = R.Status == Dm::ResultStatus::Refused || R.Status == Dm::ResultStatus::Malformed || R.Status == Dm::ResultStatus::Unavailable;
	Status(UTF8_TO_TCHAR(R.Message.c_str()), bError);
	if (R.Kind == Dm::CommandKind::BuyNode || R.Kind == Dm::CommandKind::BuyAll || R.Kind == Dm::CommandKind::UnlockTool)
	{
		RefreshDynamicOptions();
	}
}

void APanDevMenuRelay::SendCommand(const Dm::Command& Command)
{
	if (HasAuthority())
	{
		// Hôte ou solo : directement.
		if (UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld()))
		{
			ShowResult(Sub->ExecuteOnHost(Command, TEXT("le joueur de l'hôte")));
		}
		return;
	}
	const std::vector<uint8_t> Bytes = Dm::EncodeCommand(Command);
	ServerRun(TArray<uint8>(Bytes.data(), int32(Bytes.size())));
	Status(TEXT("Envoyé à l'hôte…"));
}

void APanDevMenuRelay::ServerRun_Implementation(const TArray<uint8>& Packet)
{
	Dm::Result R;
	Dm::Command Command;
	if (!Dm::DecodeCommand(Packet.GetData(), size_t(Packet.Num()), Command))
	{
		R.Status = Dm::ResultStatus::Malformed;
		R.Message = "Commande illisible (versions différentes du menu ?).";
	}
	else if (UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld()))
	{
		const APlayerController* PC = GetOwningPC();
		const FString From = (PC && PC->PlayerState) ? PC->PlayerState->GetPlayerName() : FString(TEXT("un client"));
		R = Sub->ExecuteOnHost(Command, From);
	}
	else
	{
		R.Kind = Command.Kind;
		R.Status = Dm::ResultStatus::Unavailable;
		R.Message = "Menu de test coupé sur l'hôte (-PanNoDevMenu ou build Shipping).";
	}
	const std::vector<uint8_t> Bytes = Dm::EncodeResult(R);
	ClientResult(TArray<uint8>(Bytes.data(), int32(Bytes.size())));
}

void APanDevMenuRelay::ClientResult_Implementation(const TArray<uint8>& Packet)
{
	Dm::Result R;
	if (Dm::DecodeResult(Packet.GetData(), size_t(Packet.Num()), R))
	{
		ShowResult(R);
	}
}

void APanDevMenuRelay::ServerSetTuning_Implementation(const FString& Id, double Value, uint8 Op)
{
	if (UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld()))
	{
		const APlayerController* PC = GetOwningPC();
		const FString From = (PC && PC->PlayerState) ? PC->PlayerState->GetPlayerName() : FString(TEXT("un client"));
		Sub->SetGameTuningAsHost(Id, Value, Op, From);
	}
}

void APanDevMenuRelay::ServerRequestTuning_Implementation()
{
	if (const UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld()))
	{
		ClientTuning(Sub->GameTuningSnapshot());
	}
}

void APanDevMenuRelay::ClientTuning_Implementation(const FString& Snapshot)
{
	if (HasAuthority())
	{
		return;  // l'hôte a déjà ses valeurs
	}
	if (UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld()))
	{
		Sub->ApplyGameTuningSnapshot(Snapshot);
	}
	TuningRefreshTimer = 0.0;
}

void APanDevMenuRelay::RefreshTunings(bool bForce)
{
	const UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld());
	if (!Sub || !bBuilt)
	{
		return;
	}
	Dm::MenuContext Ctx;
	Sub->FillTuningViews(Ctx);
	// Signature des valeurs : on ne reconstruit le widget que si quelque chose a changé.
	uint64 Sig = 1469598103934665603ull;
	for (const Dm::MenuContext::TuningView& V : Ctx.Tunings)
	{
		Sig = (Sig ^ uint64(GetTypeHash(V.Value)) ^ (uint64(GetTypeHash(V.Default)) << 1) ^ (V.bOverridden ? 4u : 0u) ^ (V.bAvailable ? 8u : 0u)) * 1099511628211ull;
	}
	if (!bForce && Sig == TuningSignature)
	{
		return;
	}
	TuningSignature = Sig;
	Dm::RefreshTuningEntries(*Model, Ctx);
	if (Widget.IsValid())
	{
		Widget->Refresh();
	}
}

// ---------------------------------------------------------------------------------------------
// Actions
// ---------------------------------------------------------------------------------------------

void APanDevMenuRelay::ConsoleToggle(const TCHAR* On, const TCHAR* Off, bool bOn)
{
	if (APlayerController* PC = GetOwningPC())
	{
		PC->ConsoleCommand(bOn ? On : Off);
	}
}

bool APanDevMenuRelay::PawnFeetMoonFixed(double& X, double& Y, double& Z) const
{
	const APlayerController* PC = GetOwningPC();
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	const ACesiumGeoreference* Geo = FPanMoon::Find(GetWorld());
	if (!Pawn || !Geo)
	{
		return false;
	}
	// Repère lune-fixe des contrats = « ECEF » de la georeference lunaire, en mètres.
	const FVector P = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(Pawn->GetActorLocation());
	X = P.X;
	Y = P.Y;
	Z = P.Z;
	return true;
}

void APanDevMenuRelay::Run(const Dm::Activation& A)
{
	namespace I = Dm::Ids;
	APlayerController* PC = GetOwningPC();
	APanPlayerController* PanPC = Cast<APanPlayerController>(PC);
	const std::string& Id = A.Id;
	auto Host = [this](Dm::CommandKind Kind, int64 Va = 0, int64 Vb = 0, int64 Vc = 0)
	{
		Dm::Command C;
		C.Kind = Kind;
		C.A = Va;
		C.B = Vb;
		C.C = Vc;
		SendCommand(C);
	};

	// --- Réglages ---
	if (Id.rfind(I::TuningPrefix, 0) == 0)
	{
		if (UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld()))
		{
			const std::string TuningId = Id.substr(std::strlen(I::TuningPrefix));
			const double Value = A.Type == Dm::EntryType::Toggle ? (A.bOn ? 1.0 : 0.0) : A.Value;
			Sub->SetTuningFromMenu(this, UTF8_TO_TCHAR(TuningId.c_str()), Value, A.bReset ? 1 : 0);
		}
		RefreshTunings(true);
		return;
	}
	if (Id == I::TuningResetLocal)
	{
		if (UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld())) Sub->ResetLocalTunings();
		Status(TEXT("Réglages de ta machine remis par défaut."));
		RefreshTunings(true);
		return;
	}
	if (Id == I::TuningResetGame)
	{
		if (HasAuthority())
		{
			if (UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld())) Sub->SetGameTuningAsHost(FString(), 0.0, 2, TEXT("l'hôte"));
			Status(TEXT("Réglages de la partie remis par défaut, pour tous."));
		}
		else
		{
			ServerSetTuning(FString(), 0.0, 2);
			Status(TEXT("Envoyé à l'hôte…"));
		}
		RefreshTunings(true);
		return;
	}

	// --- Économie (hôte) ---
	if (Id == I::Credits10k) { Host(Dm::CommandKind::GrantCredits, 10000); return; }
	if (Id == I::Credits100k) { Host(Dm::CommandKind::GrantCredits, 100000); return; }
	if (Id == I::Points100) { Host(Dm::CommandKind::GrantCertification, 100); return; }
	if (Id == I::Dossier1) { Host(Dm::CommandKind::GrantHeritage, 1); return; }
	if (Id == I::KeepFunds) { Host(Dm::CommandKind::SetKeepFunds, A.bOn ? 1 : 0); return; }
	if (Id == I::BuyNode) { Host(Dm::CommandKind::BuyNode, int64(std::strtoull(A.OptionId.c_str(), nullptr, 10))); return; }
	if (Id == I::BuyAll) { Host(Dm::CommandKind::BuyAll, 0); return; }
	if (Id == I::BuyScrubber)
	{
		if (ScrubberNode) Host(Dm::CommandKind::BuyNode, int64(ScrubberNode));
		else Status(TEXT("Aucun nœud de la Matrice ne débloque l'autolaveuse."), true);
		return;
	}

	// --- Outils ---
	AMoonCharacter* Walker = PC ? Cast<AMoonCharacter>(PC->GetPawn()) : nullptr;
	UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr;
	if (Id == I::Equip)
	{
		const uint8 Tool = uint8(std::atoi(A.OptionId.c_str()));
		if (!Tools)
		{
			Status(TEXT("Il faut être à pied pour tenir un outil."), true);
			return;
		}
		if (Tools->EquipTool(Tool))
		{
			Status(FString::Printf(TEXT("%s en main."), ToolLabel(Tool)));
			return;
		}
		PendingEquipTool = Tool;
		PendingEquipUntil = GetWorld()->GetTimeSeconds() + 5.0;
		Host(Dm::CommandKind::UnlockTool, Tool);
		return;
	}
	if (Id == I::Preview)
	{
		const int64 Carrier = int64(Ct::ToolId::BackpackVacuum);
		LocalOverrides->clear();
		for (const Dm::ToolPreset& P : Dm::kToolPresets)
		{
			if (A.OptionId == P.Key)
			{
				LocalOverrides->push_back(Dm::ToolOverride{ P.Carrier, P.WidthMm, P.HeadSpeedMmPerS });
				Host(Dm::CommandKind::SetToolOverride, int64(P.Carrier), P.WidthMm, P.HeadSpeedMmPerS);
				if (Tools && !Tools->EquipTool(uint8(P.Carrier)))
				{
					// L'aspirateur n'est pas encore débloqué : par l'hôte, puis équipé.
					PendingEquipTool = uint8(P.Carrier);
					PendingEquipUntil = GetWorld()->GetTimeSeconds() + 5.0;
					Host(Dm::CommandKind::UnlockTool, int64(P.Carrier));
				}
				return;
			}
		}
		Host(Dm::CommandKind::SetToolOverride, Carrier, 0, 0);
		if (Tools) Tools->RefreshEconomy();  // le catalogue local reprend les valeurs de la Matrice
		return;
	}
	if (Id == I::Fill) { Host(Dm::CommandKind::FillReserves); if (Tools) Tools->ReceiveReserveFromHost(Tools->GetReserveCapacityG()); return; }
	if (Id == I::Empty) { Host(Dm::CommandKind::EmptyReserves); if (Tools) Tools->ReceiveReserveFromHost(0); return; }
	if (Id == I::Endless) { Host(Dm::CommandKind::SetEndlessReserve, A.bOn ? 1 : 0); return; }

	// --- Déplacement (local : la position est décidée par le client) ---
	if (Id == I::GoTo)
	{
		const FVector2D* P = Places.Find(UTF8_TO_TCHAR(A.OptionId.c_str()));
		if (P && PanPC)
		{
			PanPC->TeleportOnFoot(P->X, P->Y);
			Status(FString::Printf(TEXT("En route (%.5f, %.5f) ; le sol fin se charge avant de poser le pied."), P->X, P->Y));
		}
		return;
	}
	if (Id == I::WalkSpeed)
	{
		WalkFactor = Dm::kWalkSpeedFactors[FMath::Clamp(A.Index, 0, int32(UE_ARRAY_COUNT(Dm::kWalkSpeedFactors)) - 1)];
		bSpeedTouched = true;
		return;
	}
	if (Id == I::FlySpeed)
	{
		FlyFactor = Dm::kFlySpeedFactors[FMath::Clamp(A.Index, 0, int32(UE_ARRAY_COUNT(Dm::kFlySpeedFactors)) - 1)];
		bSpeedTouched = true;
		return;
	}
	if (Id == I::ModeFoot) { if (PanPC) PanPC->SwitchTo(EPanMode::Foot); return; }
	if (Id == I::ModeFly) { if (PanPC) PanPC->SwitchTo(EPanMode::Flyer); return; }

	// --- Soleil (local : la mise en scène n'est pas répliquée) ---
	if (Id == I::SunHour)
	{
		LunarHour = A.Value;
		ApplySun();
		return;
	}
	if (Id == I::SunPreset)
	{
		const int32 Index = FMath::Clamp(A.Index, 0, Dm::kNumSunPresets - 1);
		LunarHour = Dm::LunarHourForPreset(Dm::kSunPresets[Index], FPanMoon::Apollo11Lat);
		if (Dm::Entry* E = Model->Find(I::SunHour)) E->Value = LunarHour;
		ApplySun();
		return;
	}
	if (Id == I::SunRun)
	{
		SunCompression = FCString::Atod(UTF8_TO_TCHAR(A.OptionId.c_str()));
		if (LunarHour < 0.0)
		{
			if (const Dm::Entry* E = Model->Find(I::SunHour)) LunarHour = E->Value;
		}
		return;
	}

	// --- Rendu ---
	if (Id == I::Collision) { ConsoleToggle(TEXT("show Collision"), TEXT("show Collision"), A.bOn); return; }
	if (Id == I::Fps) { ConsoleToggle(TEXT("stat fps"), TEXT("stat fps"), A.bOn); return; }
	if (Id == I::Unit) { ConsoleToggle(TEXT("stat unit"), TEXT("stat unit"), A.bOn); return; }
	if (Id == I::Wireframe) { ConsoleToggle(TEXT("viewmode wireframe"), TEXT("viewmode lit"), A.bOn); return; }
	if (Id == I::Measures)
	{
		if (APanVisorHUD* Visor = PC ? Cast<APanVisorHUD>(PC->GetHUD()) : nullptr) Visor->bShowMeasures = A.bOn;
		return;
	}
	if (Id.rfind(I::CVarPrefix, 0) == 0)
	{
		const FString Name = UTF8_TO_TCHAR(Id.substr(std::string(I::CVarPrefix).size()).c_str());
		if (IConsoleVariable* Var = IConsoleManager::Get().FindConsoleVariable(*Name))
		{
			Var->Set(A.bOn ? 1 : 0, ECVF_SetByConsole);
		}
		return;
	}

	// --- Sol (hôte) ---
	if (Id == I::Reset10 || Id == I::Reset30)
	{
		Dm::Command C;
		C.Kind = Dm::CommandKind::ResetMaskNear;
		C.A = Id == I::Reset10 ? 10 : 30;
		if (!PawnFeetMoonFixed(C.Where.X, C.Where.Y, C.Where.Z))
		{
			Status(TEXT("Position inconnue."), true);
			return;
		}
		SendCommand(C);
		return;
	}

	// --- Coop ---
	if (Id == I::Player2 || Id == I::Player2Hidden)
	{
		if (UPanDevMenuSubsystem* Sub = UPanDevMenuSubsystem::Get(GetWorld()))
		{
			const bool bSolo = GetWorld()->GetNetMode() == NM_Standalone;
			Status(bSolo ? TEXT("Rechargement de la carte en hôte, puis 2e joueur dans 3 s.") : TEXT("2e joueur lancé (journal : Pan_Joueur2.log)."));
			Sub->LaunchSecondPlayer(PC, Id == I::Player2Hidden);
		}
		return;
	}
}

// ---------------------------------------------------------------------------------------------
// Effets locaux tenus à chaque trame
// ---------------------------------------------------------------------------------------------

void APanDevMenuRelay::ApplySpeeds()
{
	if (!bSpeedTouched)
	{
		return;
	}
	const APlayerController* PC = GetOwningPC();
	APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (AMoonCharacter* C = Cast<AMoonCharacter>(Pawn))
	{
		const AMoonCharacter* D = GetDefault<AMoonCharacter>();
		C->WalkSpeed = float(D->WalkSpeed * WalkFactor);
		C->SprintSpeed = float(D->SprintSpeed * WalkFactor);
	}
	else if (AMoonFlyer* F = Cast<AMoonFlyer>(Pawn))
	{
		const AMoonFlyer* D = GetDefault<AMoonFlyer>();
		F->MinSpeedMs = float(D->MinSpeedMs * FlyFactor);
		F->MaxSpeedMs = float(D->MaxSpeedMs * FlyFactor);
		F->SpeedPerAltitude = float(D->SpeedPerAltitude * FlyFactor);
	}
}

void APanDevMenuRelay::ApplyLocalOverrides()
{
	if (LocalOverrides->empty())
	{
		return;
	}
	const APlayerController* PC = GetOwningPC();
	const AMoonCharacter* Walker = PC ? Cast<AMoonCharacter>(PC->GetPawn()) : nullptr;
	UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr;
	if (Pan::CleaningTools::PlayerTools* Core = Tools ? Tools->GetCore() : nullptr)
	{
		// Après chaque achat, le composant relit l'économie et remet les multiplicateurs : on repasse.
		Dm::ApplyOverrides(Core->MutableCatalog(), *LocalOverrides);
	}
}

void APanDevMenuRelay::TryPendingEquip()
{
	if (!PendingEquipTool)
	{
		return;
	}
	const UWorld* World = GetWorld();
	if (!World || World->GetTimeSeconds() > PendingEquipUntil)
	{
		PendingEquipTool = 0;
		return;
	}
	const APlayerController* PC = GetOwningPC();
	const AMoonCharacter* Walker = PC ? Cast<AMoonCharacter>(PC->GetPawn()) : nullptr;
	if (UPanCleaningToolComponent* Tools = Walker ? Walker->GetTools() : nullptr)
	{
		if (Tools->GetEquippedTool() == PendingEquipTool || Tools->EquipTool(PendingEquipTool))
		{
			Status(FString::Printf(TEXT("%s en main."), ToolLabel(PendingEquipTool)));
			PendingEquipTool = 0;
		}
	}
}

void APanDevMenuRelay::ApplySun()
{
	UWorld* World = GetWorld();
	const ACesiumGeoreference* Geo = FPanMoon::Find(World);
	if (!World || !Geo || LunarHour < 0.0)
	{
		return;
	}
	const Dm::SunAngles S = Dm::SunForLunarHour(LunarHour, FPanMoon::Apollo11Lat);
	// APanWorldSetup lit la hauteur à chaque trame (nuit, clair de Terre, exposition).
	for (TActorIterator<APanWorldSetup> It(World); It; ++It)
	{
		It->SunElevationDeg = float(S.ElevationDeg);
		It->SunAzimuthDeg = float(S.AzimuthDeg);
		break;
	}
	// Même calcul que APanWorldSetup::SetupLighting : direction vers le Soleil vue d'Apollo 11.
	const FVector Site = FPanMoon::LlhToUnreal(Geo, FPanMoon::Apollo11Lat, FPanMoon::Apollo11Lon, 0.0);
	const FVector UpE = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(Site).GetSafeNormal();
	const FVector EastE = FVector::CrossProduct(FVector::UnitZ(), UpE).GetSafeNormal();
	const FVector NorthE = FVector::CrossProduct(UpE, EastE).GetSafeNormal();
	const double Az = FMath::DegreesToRadians(S.AzimuthDeg), El = FMath::DegreesToRadians(S.ElevationDeg);
	const FVector E = (NorthE * FMath::Cos(Az) + EastE * FMath::Sin(Az)) * FMath::Cos(El) + UpE * FMath::Sin(El);
	const FVector ToSun = Geo->TransformEarthCenteredEarthFixedDirectionToUnreal(E).GetSafeNormal();
	for (TActorIterator<ADirectionalLight> It(World); It; ++It)
	{
		const UDirectionalLightComponent* L = Cast<UDirectionalLightComponent>(It->GetLightComponent());
		if (L && L->CastShadows)
		{
			It->SetActorRotation((-ToSun).Rotation());
			break;
		}
	}
	for (TActorIterator<APanSky> It(World); It; ++It)
	{
		It->SetSunDirection(ToSun);
		break;
	}
}
