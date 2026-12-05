// Pansélinos - Visière (lot E0-7). NON COMPILÉ DANS LE CLOUD : voir tools/ui/INTEGRATION.md.
#include "UI/PanVisorHUD.h"

#include "SPanVisor.h"
#include "UI/PanVisorNarrative.h"
#include "UI/PanVisorText.h"

#include "CesiumGeoreference.h"
#include "Cleaning/PanCleaningNet.h"
#include "Cleaning/PanProvisionalCleaning.h"
#include "CleaningTools/PanCleaningToolComponent.h"
#include "Depot/PanDepotActor.h"
#include "Heritage/PanHeritageCatalog.h"
#include "Narrative/PanNarrativeComponent.h"
#include "PanPlayerController.h"

#include "Dom/JsonObject.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Internationalization/StringTable.h"
#include "Internationalization/StringTableCore.h"
#include "Internationalization/StringTableRegistry.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Widgets/SWeakWidget.h"

#include <cmath>
#include <map>
#include <string>

// Le build packagé (UAT) voit la macro Windows DrawText (DrawTextW) : elle masquerait AHUD::DrawText
// (même garde que PanGameMode.cpp).
#ifdef DrawText
#undef DrawText
#endif

namespace Ct = Pan::Contracts;
namespace Vz = Pan::Visor;

namespace Pan::Visor
{
	/** Textes des autres lots : table de P.É.N.É.L.O.P.E. (E0-6, déjà enregistrée par
	 *  son composant) et textes du patrimoine (E0-8, JSON lu une fois). */
	class FUnrealTextResolver final : public ITextResolver
	{
	public:
		std::map<std::string, std::string> Heritage;

		void LoadHeritage(const FString& File)
		{
			FString Json;
			if (!FFileHelper::LoadFileToString(Json, *File))
			{
				UE_LOG(LogTemp, Warning, TEXT("Visière : textes du patrimoine introuvables (%s)"), *File);
				return;
			}
			TSharedPtr<FJsonObject> Root;
			const TSharedPtr<FJsonObject>* Texts = nullptr;
			if (!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Root) || !Root.IsValid() ||
				!Root->TryGetObjectField(TEXT("textes"), Texts) || !Texts)
			{
				UE_LOG(LogTemp, Warning, TEXT("Visière : textes du patrimoine illisibles (%s)"), *File);
				return;
			}
			for (const TPair<FString, TSharedPtr<FJsonValue>>& Pair : (*Texts)->Values)
			{
				FString Value;
				if (Pair.Value.IsValid() && Pair.Value->TryGetString(Value))
				{
					Heritage[std::string(TCHAR_TO_UTF8(*Pair.Key))] = std::string(TCHAR_TO_UTF8(*Value));
				}
			}
		}

		virtual bool Resolve(TextTable Table, const std::string& Key, std::string& Out) const override
		{
			if (Table == TextTable::Heritage)
			{
				const auto It = Heritage.find(Key);
				if (It == Heritage.end()) return false;
				Out = It->second;
				return true;
			}
			if (Table == TextTable::Narrative)
			{
				FStringTableConstPtr StringTable = FStringTableRegistry::Get().FindStringTable(UPanNarrativeComponent::StringTableId);
				FString Source;
				if (!StringTable.IsValid() || !StringTable->GetSourceString(FTextKey(UTF8_TO_TCHAR(Key.c_str())), Source)) return false;
				Out = std::string(TCHAR_TO_UTF8(*Source));
				return true;
			}
			return false;
		}
	};
}

namespace
{
	FText ToFText(const Vz::VisorText& Text, const Vz::VisorModel& Model, const Vz::ITextResolver* Resolver)
	{
		if (Text.IsEmpty()) return FText::GetEmpty();
		const std::string S = Vz::Render(Text, Model.Strings(), Resolver);
		return FText::FromString(FString(UTF8_TO_TCHAR(S.c_str())));
	}

	FLinearColor ToneColor(Vz::Tone T)
	{
		switch (T)
		{
		case Vz::Tone::Dim: return PanVisorPalette::Dim;
		case Vz::Tone::Good: return PanVisorPalette::Good;
		case Vz::Tone::Warning: return PanVisorPalette::Warning;
		case Vz::Tone::Heritage: return PanVisorPalette::Heritage;
		case Vz::Tone::Accent: return PanVisorPalette::Accent;
		default: return PanVisorPalette::Text;
		}
	}
}

APanVisorHUD::APanVisorHUD()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bTickEvenWhenPaused = true;
}

APanVisorHUD::~APanVisorHUD() = default;

void APanVisorHUD::BeginPlay()
{
	Super::BeginPlay();

	Model = MakeUnique<Vz::VisorModel>(Ct::kNoPlayer);
	TUniquePtr<Vz::FUnrealTextResolver> Texts = MakeUnique<Vz::FUnrealTextResolver>();
	Texts->LoadHeritage(FPaths::Combine(FPaths::ProjectDir(), HeritageTextsFile));
	Resolver = MoveTemp(Texts);

	// Patrimoine (E0-8) : catalogue intégré, mêmes données que la Vérité.
	const Pan::Heritage::HeritageCatalog Catalog = Pan::Heritage::HeritageCatalog::LoadBuiltIn();
	std::vector<Ct::ForbiddenZone> Zones;
	std::vector<Ct::HeritageSite> Sites;
	std::vector<Ct::HeritageObject> Objects;
	Catalog.GetForbiddenZones(Zones);
	Catalog.GetSites(Sites);
	Catalog.GetObjects(Objects);
	Model->SetHeritage(Zones, Sites, Objects);

	Display = MakeShared<FPanVisorDisplay>();
	EnsureWidget();
}

void APanVisorHUD::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveWidget();
	Super::EndPlay(EndPlayReason);
}

void APanVisorHUD::EnsureWidget()
{
	if (Widget.IsValid() || !GEngine || !GEngine->GameViewport || !PlayerOwner || !PlayerOwner->IsLocalController()) return;
	SAssignNew(Widget, SPanVisor)
		.Display(Display)
		.OnSelectNode(FOnPanVisorSelectNode::CreateUObject(this, &APanVisorHUD::OnSelectNode))
		.OnBuy(FOnPanVisorBuy::CreateUObject(this, &APanVisorHUD::OnBuy))
		.OnEquip(FOnPanVisorEquip::CreateUObject(this, &APanVisorHUD::OnEquip));
	WidgetContainer = SNew(SWeakWidget).PossiblyNullContent(Widget);
	GEngine->GameViewport->AddViewportWidgetContent(WidgetContainer.ToSharedRef(), 10);
}

void APanVisorHUD::RemoveWidget()
{
	if (WidgetContainer.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(WidgetContainer.ToSharedRef());
	}
	WidgetContainer.Reset();
	Widget.Reset();
}

Ct::IGameEventSink* APanVisorHUD::GetEventSink() const
{
	return Model.Get();
}

void APanVisorHUD::SetLocalPlayerId(uint32 Player)
{
	LocalPlayerId = Player;
	if (Model) Model->SetLocalPlayer(Player);
}

int64 APanVisorHUD::NowMs() const
{
	if (GameClockMs) return GameClockMs();
	const UWorld* World = GetWorld();
	if (!World) return 0;
	if (const AGameStateBase* GS = World->GetGameState()) return static_cast<int64>(GS->GetServerWorldTimeSeconds() * 1000.0);
	return static_cast<int64>(World->GetTimeSeconds() * 1000.0);
}

ACesiumGeoreference* APanVisorHUD::FindGeoreference()
{
	if (!Georeference.IsValid()) Georeference = ACesiumGeoreference::GetDefaultGeoreferenceForActor(this);
	return Georeference.Get();
}

bool APanVisorHUD::ToMoonFixed(const FVector& Unreal, Ct::Vec3d& Out)
{
	ACesiumGeoreference* Geo = FindGeoreference();
	if (!Geo) return false;
	const FVector P = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(Unreal);
	Out = Ct::Vec3d{ P.X, P.Y, P.Z };
	return true;
}

bool APanVisorHUD::ToUnreal(const Ct::Vec3d& MoonFixed, FVector& Out)
{
	ACesiumGeoreference* Geo = FindGeoreference();
	if (!Geo) return false;
	Out = Geo->TransformEarthCenteredEarthFixedPositionToUnreal(FVector(MoonFixed.X, MoonFixed.Y, MoonFixed.Z));
	return true;
}

UPanNarrativeComponent* APanVisorHUD::FindNarrative() const
{
	return PlayerOwner ? PlayerOwner->FindComponentByClass<UPanNarrativeComponent>() : nullptr;
}

UPanCleaningToolComponent* APanVisorHUD::FindToolComponent() const
{
	const APawn* Pawn = PlayerOwner ? PlayerOwner->GetPawn() : nullptr;
	return Pawn ? Pawn->FindComponentByClass<UPanCleaningToolComponent>() : nullptr;
}

APanDepotActor* APanVisorHUD::FindNearestDepot(const FVector& From) const
{
	APanDepotActor* Best = nullptr;
	double BestD2 = TNumericLimits<double>::Max();
	for (TActorIterator<APanDepotActor> It(GetWorld()); It; ++It)
	{
		const double D2 = FVector::DistSquared(From, It->GetActorLocation());
		if (D2 < BestD2)
		{
			BestD2 = D2;
			Best = *It;
		}
	}
	return Best;
}

// ----------------------------------------------------------------------------
// Entrées : seulement des lectures
// ----------------------------------------------------------------------------

void APanVisorHUD::GatherInputs(Vz::VisorInputs& In)
{
	In.NowMs = NowMs();
	const APawn* Pawn = PlayerOwner ? PlayerOwner->GetPawn() : nullptr;
	const APanPlayerController* PanPC = Cast<APanPlayerController>(PlayerOwner);
	UPanCleaningToolComponent* ToolComp = FindToolComponent();

	if (LocalPlayerId == 0 && ToolComp) SetLocalPlayerId(static_cast<uint32>(ToolComp->PanPlayerId));
	if (LocalPlayerId == 0) SetLocalPlayerId(1);

	if (Pawn) In.bHasPosition = ToMoonFixed(Pawn->GetActorLocation(), In.Position);

	// Récit (E0-6).
	if (const UPanNarrativeComponent* Narrative = FindNarrative())
	{
		if (const Pan::Narrative::NarrativeDirector* Director = Narrative->GetDirector())
		{
			Vz::ObjectiveFromNarrative(*Director, In.Objective);
			In.bHasLine = Director->GetActiveLine(In.Line);
		}
	}

	// Outils (E0-3), sinon le premier geste provisoire du POC.
	if (ToolComp && ToolComp->GetCore())
	{
		In.bHasTool = true;
		In.Tool = ToolComp->GetCore()->View();
		const auto& Catalog = ToolComp->GetCore()->Catalog();
		In.NumTools = Ct::kNumEra0Tools;
		for (int I = 0; I < Ct::kNumEra0Tools; ++I)
		{
			In.Tools[I].Tool = Ct::kEra0Tools[I];
			In.Tools[I].bUnlocked = Catalog.IsUnlocked(Ct::kEra0Tools[I]);
			In.Tools[I].Effective = Catalog.Effective(Ct::kEra0Tools[I]);
		}
	}
	else if (PanPC)
	{
		const int32 Index = FMath::Clamp(PanPC->GetToolIndex(), 0, Ct::kNumEra0Tools - 1);
		In.bHasTool = true;
		In.Tool.Equipped = Ct::kGddEra0Tools[Index].Tool;
		In.Tool.ReserveG = PanPC->GetDustG();
		In.Tool.ReserveCapacityG = Pan::Provisional::kProvisionalReserveG;
		In.Tool.PlayerCleanedCm2 = PanPC->GetMyCleanedCm2();
	}

	// Équipe (E0-1 / E0-10), sinon le total provisoire du POC.
	if (TeamCleanedCm2)
	{
		In.bHasTeam = true;
		In.TeamCleanedCm2 = TeamCleanedCm2();
	}
	else if (const APanCleaningNet* Net = APanCleaningNet::Get(GetWorld()))
	{
		In.bHasTeam = true;
		In.TeamCleanedCm2 = Net->GetTotalCleanedCm2();
	}
	if (NumPlayers) In.NumPlayers = NumPlayers();
	else if (const AGameStateBase* GS = GetWorld() ? GetWorld()->GetGameState() : nullptr) In.NumPlayers = FMath::Max(1, GS->PlayerArray.Num());

	// Cellule et voisines (E0-1), en m².
	if (Cleanliness && In.bHasPosition)
	{
		const Ct::CellId Cell = Ct::CellIdAt(In.Position);
		if (Cleanliness->GetCellView(Cell, In.Cell))
		{
			In.bHasCell = true;
			const double SizeM = std::sqrt(static_cast<double>(In.Cell.TotalCm2) / 10000.0);
			Ct::CellId Ids[8];
			int Dirs[8];
			const int Count = Vz::NeighborCellIds(Vz::CellCenter(Cell), Cell, SizeM, Ids, Dirs);
			for (int I = 0; I < Count; ++I)
			{
				if (Cleanliness->GetCellView(Ids[I], In.Neighbors[In.NumNeighbors].View))
				{
					In.Neighbors[In.NumNeighbors].Direction = Dirs[I];
					++In.NumNeighbors;
				}
			}
		}
	}

	// Économie (E0-4) : lecture seule.
	if (Economy)
	{
		In.bHasEconomy = true;
		In.Wallet = Economy->GetWallet();
		In.Matrix.clear();
		Economy->GetMatrix(In.Matrix);
	}

	// Dépôt (E0-3).
	if (Pawn)
	{
		if (const APanDepotActor* Depot = FindNearestDepot(Pawn->GetActorLocation()))
		{
			In.bHasDepot = ToMoonFixed(Depot->GetActorLocation(), In.Depot);
			In.bDepotInReach = Depot->IsInReach(Pawn->GetActorLocation());
		}
	}

	// Refus de zone patrimoniale vu par le POC (tant que le bus n'est pas branché).
	if (PanPC)
	{
		const int32 Refusal = PanPC->GetLastRefusal();
		if (Refusal != SeenRefusal)
		{
			SeenRefusal = Refusal;
			SeenRefusalMs = In.NowMs;
		}
		In.LastRefusal = static_cast<uint8_t>(FMath::Clamp(Refusal, 0, 255));
		In.LastRefusalMs = Refusal != 0 ? SeenRefusalMs : -1;
	}
}

// ----------------------------------------------------------------------------
// Trame → FText (10 fois par seconde, pas à chaque image)
// ----------------------------------------------------------------------------

void APanVisorHUD::FillDisplay()
{
	const Vz::VisorFrame& F = Model->Frame();
	const Vz::VisorModel& M = *Model;
	const Vz::ITextResolver* R = Resolver.Get();
	FPanVisorDisplay& D = *Display;
	auto T = [&M, R](const Vz::VisorText& Text) { return ToFText(Text, M, R); };

	D.bObjective = F.Objective.bVisible;
	D.ObjectiveLabel = T(F.Objective.Label);
	D.ObjectiveTitle = T(F.Objective.Title);
	D.ObjectiveProgress = T(F.Objective.Progress);
	D.ObjectiveMarker = T(F.Objective.Marker);
	D.bObjectiveBar = F.Objective.bProgressBar;
	D.ObjectivePercent = static_cast<float>(F.Objective.ProgressPermil) / 1000.f;
	D.ObjectiveMarkerColor = ToneColor(F.Objective.MarkerTone);

	D.bTeam = F.Team.bVisible;
	D.TeamLabel = T(F.Team.Label);
	D.TeamRate = T(F.Team.TeamRate);
	D.OwnRate = T(F.Team.OwnRate);
	D.TeamTotal = T(F.Team.TeamTotal);
	D.Cell = T(F.Team.Cell);
	D.Neighbor = T(F.Team.Neighbor);

	D.bTool = F.ToolPanel.bVisible;
	D.ToolName = T(F.ToolPanel.ToolName);
	D.ReserveLabel = T(F.ToolPanel.Label);
	D.Reserve = T(F.ToolPanel.Reserve);
	D.ToolHint = T(F.ToolPanel.Hint);
	D.ReservePercent = static_cast<float>(F.ToolPanel.ReservePermil) / 1000.f;
	D.ReserveColor = ToneColor(F.ToolPanel.ReserveTone);

	D.bWallet = F.Wallet.bVisible;
	D.Credits = T(F.Wallet.Credits);
	D.Others = T(F.Wallet.Others);
	D.NextPurchase = T(F.Wallet.NextPurchase);
	D.NextColor = ToneColor(F.Wallet.NextTone);

	D.bHeritage = F.HeritageBanner.bVisible;
	D.HeritageText = T(F.HeritageBanner.Text);
	D.bEnd = F.EndBanner.bVisible;
	D.EndText = T(F.EndBanner.Text);

	D.bLine = F.Line.bVisible;
	D.Speaker = T(F.Line.Speaker);
	D.LineText = T(F.Line.Text);

	D.NumToasts = FMath::Min<int32>(static_cast<int32>(F.Toasts.size()), FPanVisorDisplay::MaxToasts);
	for (int32 I = 0; I < D.NumToasts; ++I)
	{
		D.Toasts[I] = T(F.Toasts[static_cast<size_t>(I)].Text);
		D.ToastColors[I] = ToneColor(F.Toasts[static_cast<size_t>(I)].ToastTone);
	}

	D.bCodex = F.Codex.bVisible;
	D.CodexLabel = T(F.Codex.Label);
	D.CodexTitle = T(F.Codex.Title);
	D.CodexBody = T(F.Codex.Body);

	D.KeyHint = T(F.KeyHint);

	const Vz::MatrixScreen& S = F.Matrix;
	D.bMatrix = S.bOpen;
	if (S.bOpen)
	{
		D.MatrixTitle = T(S.Title);
		D.MatrixBalance = T(S.Balance);
		D.MatrixLegend = T(S.Legend);
		D.ToolsLabel = T(S.ToolsLabel);
		D.BuyLabel = T(S.BuyLabel);
		D.SelectedStatus = T(S.SelectedStatus);
		D.CloseHint = T(S.CloseHint);
		D.bCanBuy = S.bCanBuySelected;
		D.Signature = S.Signature;

		D.Tools.SetNum(static_cast<int32>(S.Tools.size()));
		for (int32 I = 0; I < D.Tools.Num(); ++I)
		{
			const Vz::ToolRow& Src = S.Tools[static_cast<size_t>(I)];
			FPanVisorToolDisplay& Dst = D.Tools[I];
			Dst.Tool = static_cast<uint8>(Src.Tool);
			Dst.Name = T(Src.Name);
			Dst.Detail = T(Src.Rate.IsEmpty() ? Src.Action : Vz::Ui("fmt.point", { Src.Rate, Src.Action }));
			Dst.bUnlocked = Src.bUnlocked;
			Dst.bEquipped = Src.bEquipped;
		}
		D.Rows.SetNum(static_cast<int32>(S.Rows.size()));
		for (int32 I = 0; I < D.Rows.Num(); ++I)
		{
			const Vz::MatrixRow& Src = S.Rows[static_cast<size_t>(I)];
			FPanVisorRowDisplay& Dst = D.Rows[I];
			Dst.Node = Src.Node;
			Dst.Name = T(Src.Name);
			Dst.Effect = T(Src.Effect);
			Dst.Cost = T(Src.Cost);
			Dst.Status = T(Src.Status);
			Dst.StatusColor = ToneColor(Src.StatusTone);
			Dst.bHighlighted = Src.bHighlighted;
			Dst.bSelected = Src.bSelected;
			Dst.bPurchased = Src.State == Ct::MatrixNodeState::Purchased;
			Dst.bLocked = Src.State == Ct::MatrixNodeState::Locked;
			Dst.bAffordable = Src.bAffordable;
		}
	}
	if (Widget.IsValid()) Widget->Refresh();
}

void APanVisorHUD::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Model || !PlayerOwner || !PlayerOwner->IsLocalController()) return;
	EnsureWidget();

	if (bPollKeys)
	{
		if (PlayerOwner->WasInputKeyJustPressed(VisorKey) || PlayerOwner->WasInputKeyJustPressed(VisorGamepadKey)) ToggleMatrix();
		if (PlayerOwner->WasInputKeyJustPressed(MeasuresKey)) ToggleMeasures();
	}

	UpdateTimer -= DeltaSeconds;
	if (UpdateTimer > 0.0) return;
	UpdateTimer = UpdateIntervalS;

	Vz::VisorInputs In;
	GatherInputs(In);
	Model->Update(In);
	FillDisplay();

	// La Matrice a pu se fermer seule : rendre la souris au jeu.
	if (bWasMatrixOpen != Model->IsMatrixOpen()) SetMatrixInputMode(Model->IsMatrixOpen());
	if (Widget.IsValid()) Widget->SetVisibility(bShowMeasures ? EVisibility::Collapsed : EVisibility::SelfHitTestInvisible);
}

// ----------------------------------------------------------------------------
// Commandes
// ----------------------------------------------------------------------------

void APanVisorHUD::ToggleMatrix()
{
	if (!Model) return;
	Model->ToggleMatrix();
	SetMatrixInputMode(Model->IsMatrixOpen());
	UpdateTimer = 0.0;  // trame tout de suite : la Matrice s'ouvre sans attendre
}

void APanVisorHUD::SetMatrixInputMode(bool bOpen)
{
	bWasMatrixOpen = bOpen;
	if (!PlayerOwner) return;
	if (bOpen)
	{
		// Jeu et interface : on garde le déplacement, la souris clique dans la Matrice.
		FInputModeGameAndUI Mode;
		Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
		Mode.SetHideCursorDuringCapture(false);
		PlayerOwner->SetInputMode(Mode);
		PlayerOwner->SetShowMouseCursor(true);
	}
	else
	{
		PlayerOwner->SetInputMode(FInputModeGameOnly());
		PlayerOwner->SetShowMouseCursor(false);
	}
}

void APanVisorHUD::OnSelectNode(uint32 Node)
{
	if (Model && Model->SelectNode(Node)) UpdateTimer = 0.0;
}

void APanVisorHUD::OnBuy()
{
	if (!Model || !Display.IsValid() || !Display->bCanBuy) return;
	UPanCleaningToolComponent* ToolComp = FindToolComponent();
	uint32 Seq = 0;
	if (NextTxSeq) Seq = NextTxSeq();
	else if (ToolComp && ToolComp->NextTxSeq) Seq = ToolComp->NextTxSeq();
	else Seq = FallbackTxSeq++;

	Ct::TxRequest Request;
	if (!Model->ConfirmPurchase(Seq, Request)) return;
	if (PurchaseRouter)
	{
		PurchaseRouter(Request);  // coop : l'hôte tranche, la réponse revient par le bus
	}
	else if (EconomyAuthority)
	{
		EconomyAuthority->Submit(Request);  // solo / hôte : l'événement « achat » part sur le bus
		if (ToolComp) ToolComp->RefreshEconomy();
	}
	UpdateTimer = 0.0;
}

void APanVisorHUD::OnEquip(uint8 Tool)
{
	if (!Model || !Model->CanEquip(static_cast<Ct::ToolId>(Tool))) return;
	if (UPanCleaningToolComponent* ToolComp = FindToolComponent()) ToolComp->EquipTool(Tool);
	UpdateTimer = 0.0;
}

// ----------------------------------------------------------------------------
// Dessin : HUD de mesure (débogage) et repère de l'objectif dans le monde
// ----------------------------------------------------------------------------

void APanVisorHUD::DrawHUD()
{
	if (bShowMeasures)
	{
		APanHUD::DrawHUD();  // HUD de mesure du POC, inchangé
		return;
	}
	AHUD::DrawHUD();
	DrawWorldMarker();
}

void APanVisorHUD::DrawWorldMarker()
{
	if (!Model || !Canvas) return;
	const Vz::ObjectiveBlock& O = Model->Frame().Objective;
	if (!O.bVisible || !O.bWorldMarker || Model->IsMatrixOpen()) return;

	FVector World;
	if (!ToUnreal(O.MarkerWhere, World)) return;

	const FLinearColor Color = PanVisorPalette::Accent;
	const FText Distance = ToFText(O.MarkerDistance, *Model, Resolver.Get());
	UFont* Font = GEngine ? GEngine->GetMediumFont() : nullptr;

	FVector CamLoc;
	FRotator CamRot;
	PlayerOwner->GetPlayerViewPoint(CamLoc, CamRot);
	const bool bInFront = FVector::DotProduct(CamRot.Vector(), World - CamLoc) > 0.0;
	const FVector Projected = Canvas->Project(World);
	const float W = Canvas->ClipX;
	const float H = Canvas->ClipY;
	const float Margin = 48.f;
	const bool bOnScreen = bInFront && Projected.X >= Margin && Projected.X <= W - Margin && Projected.Y >= Margin && Projected.Y <= H - Margin;

	if (bOnScreen)
	{
		// Losange discret et distance en dessous.
		const FVector2D C(Projected.X, Projected.Y);
		const float R = 10.f;
		DrawLine(C.X, C.Y - R, C.X + R, C.Y, Color, 2.f);
		DrawLine(C.X + R, C.Y, C.X, C.Y + R, Color, 2.f);
		DrawLine(C.X, C.Y + R, C.X - R, C.Y, Color, 2.f);
		DrawLine(C.X - R, C.Y, C.X, C.Y - R, Color, 2.f);
		if (Font)
		{
			float TW = 0.f, TH = 0.f;
			GetTextSize(Distance.ToString(), TW, TH, Font);
			DrawText(Distance.ToString(), Color, C.X - TW * 0.5f, C.Y + R + 4.f, Font);
		}
		return;
	}

	// Hors champ : flèche au bord de l'écran, dans la direction du repère.
	const FVector Local = CamRot.UnrotateVector(World - CamLoc);
	FVector2D Dir(static_cast<float>(Local.Y), static_cast<float>(-Local.Z));
	if (Dir.IsNearlyZero()) Dir = FVector2D(0.f, -1.f);
	Dir.Normalize();
	const FVector2D Center(W * 0.5f, H * 0.5f);
	const float Scale = FMath::Min((W * 0.5f - Margin) / FMath::Max(FMath::Abs(Dir.X), 1e-3f), (H * 0.5f - Margin) / FMath::Max(FMath::Abs(Dir.Y), 1e-3f));
	const FVector2D Tip = Center + Dir * Scale;
	const FVector2D Side(-Dir.Y, Dir.X);
	const FVector2D Back = Tip - Dir * 18.f;
	DrawLine(Tip.X, Tip.Y, Back.X + Side.X * 10.f, Back.Y + Side.Y * 10.f, Color, 3.f);
	DrawLine(Tip.X, Tip.Y, Back.X - Side.X * 10.f, Back.Y - Side.Y * 10.f, Color, 3.f);
	if (Font)
	{
		float TW = 0.f, TH = 0.f;
		GetTextSize(Distance.ToString(), TW, TH, Font);
		const FVector2D TextAt = Back - Dir * 16.f;
		DrawText(Distance.ToString(), Color, TextAt.X - TW * 0.5f, TextAt.Y - TH * 0.5f, Font);
	}
}
