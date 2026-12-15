// Pansélinos - Carte et globe (lot E0-19) : colle Unreal, côté joueur local.
// NON COMPILÉ DANS LE CLOUD (voir tools/map/INTEGRATION.md).
#include "Map/PanMapComponent.h"

#include "Map/PanHqGlobeActor.h"
#include "Map/PanMapModel.h"
#include "Map/PanMapSubsystem.h"
#include "Map/PanMapView.h"
#include "SPanMap.h"

#include "Async/Async.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "TextureResource.h"
#include "Widgets/SWeakWidget.h"

namespace Ct = Pan::Contracts;
namespace Mp = Pan::Map;

namespace
{
	// Mêmes teintes que la maquette (tools/map/maquette.py).
	constexpr uint8 kCleanR = 246, kCleanG = 246, kCleanB = 242;
	constexpr uint8 kVoidR = 8, kVoidG = 9, kVoidB = 12;
	/** Au-delà, le nettoyage ne fait que quelques pixels : un halo le rend visible (Proposition). */
	constexpr double kGlowAboveM = 20000.0;
}

UPanMapComponent::UPanMapComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostUpdateWork;
}

UPanMapComponent::UPanMapComponent(FVTableHelper& Helper) : Super(Helper) {}
UPanMapComponent::~UPanMapComponent() = default;

UPanMapComponent* UPanMapComponent::EnsureOn(APlayerController* PC)
{
	if (!PC || !PC->IsLocalController()) return nullptr;
	if (UPanMapComponent* Existing = PC->FindComponentByClass<UPanMapComponent>()) return Existing;
	UPanMapComponent* Comp = NewObject<UPanMapComponent>(PC, TEXT("PanMap"));
	Comp->RegisterComponent();
	return Comp;
}

void UPanMapComponent::BeginPlay()
{
	Super::BeginPlay();
	Mp::PocketMapConfig Cfg;
	Cfg.ImagePx = static_cast<uint32_t>(FMath::Clamp(PocketImagePx, 256, 2048));
	Pocket = MakeUnique<Mp::PocketMap>(Cfg);
	Display = MakeShared<FPanMapDisplay>();
}

void UPanMapComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveWidget();
	Super::EndPlay(EndPlayReason);
}

bool UPanMapComponent::IsMapOpen() const
{
	return Pocket && Pocket->IsOpen();
}

void UPanMapComponent::ToggleMap()
{
	if (Globe.IsValid()) { CloseGlobe(); return; }
	if (Pocket) Pocket->Apply(Mp::MapAction::Toggle);
	UpdateTimerS = 1e9;
}

void UPanMapComponent::ZoomIn()
{
	if (GlobeModel && Globe.IsValid()) GlobeModel->Apply(Mp::MapAction::ZoomIn);
	else if (Pocket && Pocket->WantsWheel()) Pocket->Apply(Mp::MapAction::ZoomIn);
	UpdateTimerS = 1e9;
}

void UPanMapComponent::ZoomOut()
{
	if (GlobeModel && Globe.IsValid()) GlobeModel->Apply(Mp::MapAction::ZoomOut);
	else if (Pocket && Pocket->WantsWheel()) Pocket->Apply(Mp::MapAction::ZoomOut);
	UpdateTimerS = 1e9;
}

void UPanMapComponent::OpenGlobe(APanHqGlobeActor* InGlobe)
{
	if (!InGlobe) return;
	Ct::Vec3d Hq;
	UPanMapSubsystem* Sub = UPanMapSubsystem::Get(GetWorld());
	if (!Sub || !Sub->ToMoonFixed(InGlobe->GetActorLocation(), Hq)) return;
	if (Pocket && Pocket->IsOpen()) Pocket->Apply(Mp::MapAction::Close);
	Globe = InGlobe;
	GlobeModel = MakeUnique<Mp::HqGlobe>(Hq);
	UpdateTimerS = 1e9;
	// Consultation : curseur visible, regard figé (la marche reste possible, s'éloigner referme).
	if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
	{
		PC->bShowMouseCursor = true;
		PC->SetIgnoreLookInput(true);
	}
}

void UPanMapComponent::CloseGlobe()
{
	Globe.Reset();
	GlobeModel.Reset();
	bDragging = false;
	if (Display) Display->bVisible = false;
	if (APlayerController* PC = Cast<APlayerController>(GetOwner()))
	{
		PC->bShowMouseCursor = false;
		PC->ResetIgnoreLookInput();
	}
}

void UPanMapComponent::PollKeys()
{
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	if (!PC) return;
	bool bToggle = PC->WasInputKeyJustPressed(MapGamepadKey);
	for (const FKey& Key : MapKeys) bToggle |= PC->WasInputKeyJustPressed(Key);
	if (bToggle) ToggleMap();

	// Molette : seulement carte ouverte (sinon elle reste libre pour le jeu).
	const bool bOpen = (Pocket && Pocket->WantsWheel()) || Globe.IsValid();
	if (bOpen && PC->WasInputKeyJustPressed(ZoomInKey)) ZoomIn();
	if (bOpen && PC->WasInputKeyJustPressed(ZoomOutKey)) ZoomOut();

	if (Globe.IsValid() && GlobeModel)
	{
		if (PC->WasInputKeyJustPressed(GlobeRecenterKey)) GlobeModel->Apply(Mp::MapAction::Recenter);
		// Glisser au bouton gauche : le curseur est montré par APanHqGlobeActor pendant la consultation.
		float MX = 0.f, MY = 0.f;
		if (PC->GetMousePosition(MX, MY))
		{
			const FVector2D Mouse(MX, MY);
			if (PC->IsInputKeyDown(EKeys::LeftMouseButton))
			{
				if (bDragging) GlobeModel->Drag(Mouse.X - LastMouse.X, Mouse.Y - LastMouse.Y);
				bDragging = true;
			}
			else
			{
				bDragging = false;
			}
			LastMouse = Mouse;
		}
		// Trop loin du globe : on le referme (Proposition, 6 m).
		const APawn* Pawn = PC->GetPawn();
		if (!Pawn || !Globe->IsInReach(Pawn->GetActorLocation())) CloseGlobe();
	}
}

void UPanMapComponent::GatherInputs(Mp::MapInputs& In)
{
	UPanMapSubsystem* Sub = UPanMapSubsystem::Get(GetWorld());
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	In.NowMs = GameClockMs ? GameClockMs() : static_cast<int64>(GetWorld()->GetTimeSeconds() * 1000.0);
	if (!Sub) return;
	if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr)
	{
		Sub->ToMoonFixed(Pawn->GetActorLocation(), In.SelfPos);
		Sub->HeadingOf(Pawn, In.SelfHeadingRad);
	}
	In.TeamCleanedCm2 = Sub->GetTeamCleanedCm2();
	In.SelfCleanedCm2 = SelfCleanedCm2 ? SelfCleanedCm2() : 0;
	In.HeritageTreatedCm2 = HeritageTreatedCm2 ? HeritageTreatedCm2() : 0;
	In.CoverageRevision = Sub->GetCoverage().Revision();
	Sub->GatherMarkers(PC, In.Markers);
}

void UPanMapComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	if (!Pocket) return;
	if (bPollKeys) PollKeys();

	// Relief ombré en tâche de fond : assembler l'image dès qu'il est prêt.
	if (bReliefRunning && ReliefTask.IsReady())
	{
		bReliefRunning = false;
		CachedRelief = ReliefTask.Get();
		CachedReliefView = PendingView;
		Composite(CachedRelief, PendingClean, PendingView, bPendingRound);
		PendingClean.clear();
		if (bRebuildWanted) UpdateTimerS = 1e9;
	}

	// Le zoom et le fondu s'animent à chaque image ; les repères et les chiffres 10 fois par seconde.
	UpdateTimerS += DeltaTime;
	PendingDtS += DeltaTime;
	const bool bAnimating = (Pocket->IsOpen() || Pocket->Frame().Opacity > 0.f || Globe.IsValid());
	if (!bAnimating && UpdateTimerS < 0.5) return;
	if (UpdateTimerS < UpdateIntervalS && !bAnimating) return;

	Mp::MapInputs In;
	GatherInputs(In);
	const double Dt = PendingDtS;
	PendingDtS = 0.0;
	UpdateTimerS = 0.0;

	if (Globe.IsValid() && GlobeModel)
	{
		GlobeModel->Update(In, Dt);
		const Mp::MapFrame& F = GlobeModel->Frame();
		if (F.bImageDirty || (bRebuildWanted && !bReliefRunning)) RebuildImage(F, false);
		PushDisplay(F, true);
		Globe->SetView(GlobeModel->CenterLatDeg(), GlobeModel->CenterLonDeg(), GlobeModel->ShowAs3DGlobe());
	}
	else
	{
		Pocket->Update(In, Dt);
		const Mp::MapFrame& F = Pocket->Frame();
		if (F.bOpen && (F.bImageDirty || (bRebuildWanted && !bReliefRunning))) RebuildImage(F, true);
		PushDisplay(F, false);
	}
}

void UPanMapComponent::EnsureTexture(int32 Size)
{
	if (ImageTexture && ImageTexture->GetSizeX() == Size) return;
	ImageTexture = UTexture2D::CreateTransient(Size, Size, PF_B8G8R8A8, TEXT("T_PanMapImage"));
	if (!ImageTexture) return;
	ImageTexture->SRGB = true;
	ImageTexture->Filter = TF_Bilinear;
	ImageTexture->UpdateResource();
}

namespace
{
	bool SameView(const Mp::MapViewParams& A, const Mp::MapViewParams& B)
	{
		return A.WidthPx == B.WidthPx && A.HeightPx == B.HeightPx && A.WidthM == B.WidthM && A.RotationRad == B.RotationRad
			&& A.Center.X == B.Center.X && A.Center.Y == B.Center.Y && A.Center.Z == B.Center.Z;
	}
}

void UPanMapComponent::RebuildImage(const Mp::MapFrame& Frame, bool bRound)
{
	UPanMapSubsystem* Sub = UPanMapSubsystem::Get(GetWorld());
	if (!Sub) return;
	if (bReliefRunning)
	{
		// Une image est en cours : on refera la suivante dès qu'elle sera prête, avec la vue d'alors.
		bRebuildWanted = true;
		return;
	}
	bRebuildWanted = false;

	const Mp::MapProjector View(Frame.View);
	std::vector<uint8_t> Clean;
	Mp::RasterCoverage(Sub->GetCoverage(), View, Clean);

	if (SameView(CachedReliefView, Frame.View) && !CachedRelief.empty())
	{
		// Seule la propreté a changé : le relief en cache sert tel quel.
		Composite(CachedRelief, Clean, Frame.View, bRound);
		return;
	}

	PendingView = Frame.View;
	PendingClean = MoveTemp(Clean);
	bPendingRound = bRound;
	bReliefRunning = true;
	TSharedPtr<const Mp::IReliefSampler> Relief = Sub->GetRelief();  // tenu par la tâche
	const Mp::MapViewParams Params = Frame.View;
	ReliefTask = Async(EAsyncExecution::ThreadPool, [Relief, Params]()
	{
		std::vector<uint8_t> Out;
		Mp::RasterRelief(Mp::MapProjector(Params), Relief.Get(), Ct::Vec3d{}, Out);
		return Out;
	});
}

void UPanMapComponent::Composite(const std::vector<uint8_t>& Relief, const std::vector<uint8_t>& Clean, const Mp::MapViewParams& ViewParams, bool bRound)
{
	const int32 Size = static_cast<int32>(ViewParams.WidthPx);
	if (Relief.size() != Clean.size() || Clean.size() != static_cast<size_t>(Size) * Size) return;
	EnsureTexture(Size);
	if (!ImageTexture) return;

	// Halo des vues larges : dilatation de 4 px à décroissance linéaire (même rendu que la maquette).
	std::vector<uint8_t> Glow;
	if (ViewParams.WidthM >= kGlowAboveM)
	{
		Glow.assign(Clean.size(), 0);
		const int32 R = 4;
		for (int32 Y = 0; Y < Size; ++Y)
			for (int32 X = 0; X < Size; ++X)
			{
				if (!Clean[static_cast<size_t>(Y) * Size + X]) continue;
				for (int32 DY = -R; DY <= R; ++DY)
					for (int32 DX = -R; DX <= R; ++DX)
					{
						const int32 PX = X + DX, PY = Y + DY;
						if (PX < 0 || PY < 0 || PX >= Size || PY >= Size) continue;
						const int32 D = FMath::Max(FMath::Abs(DX), FMath::Abs(DY));
						const uint8 V = static_cast<uint8>(150 - D * 30);
						uint8& G = Glow[static_cast<size_t>(PY) * Size + PX];
						G = FMath::Max(G, V);
					}
			}
	}

	ImageBGRA.SetNumUninitialized(Size * Size * 4);
	const float C = 0.5f * Size;
	for (int32 Y = 0; Y < Size; ++Y)
	{
		for (int32 X = 0; X < Size; ++X)
		{
			const size_t I = static_cast<size_t>(Y) * Size + X;
			uint8* P = &ImageBGRA[static_cast<int32>(I) * 4];
			const uint8 Rv = Relief[I];
			int32 R = Rv ? Rv : kVoidR, G = Rv ? Rv : kVoidG, B = Rv ? FMath::Min(255, Rv + 6) : kVoidB;
			const int32 A = FMath::Max<int32>(FMath::RoundToInt(Clean[I] * 0.95f), Glow.empty() ? 0 : Glow[I]);
			R += (kCleanR - R) * A / 255;
			G += (kCleanG - G) * A / 255;
			B += (kCleanB - B) * A / 255;
			uint8 Alpha = 255;
			if (bRound)
			{
				// Carte de poche ronde (Proposition) : bord adouci sur 1,5 px.
				const float D = FMath::Sqrt(FMath::Square(X + 0.5f - C) + FMath::Square(Y + 0.5f - C));
				Alpha = static_cast<uint8>(FMath::Clamp((C - D) / 1.5f, 0.f, 1.f) * 255.f);
			}
			P[0] = static_cast<uint8>(B);
			P[1] = static_cast<uint8>(G);
			P[2] = static_cast<uint8>(R);
			P[3] = Alpha;
		}
	}

	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(ImageBGRA.Num()));
	FMemory::Memcpy(Copy, ImageBGRA.GetData(), ImageBGRA.Num());
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, Size, Size);
	ImageTexture->UpdateTextureRegions(0, 1, Region, Size * 4, 4, Copy,
		[](uint8* Data, const FUpdateTextureRegion2D* Regions)
		{
			FMemory::Free(Data);
			delete Regions;
		});
}

void UPanMapComponent::PushDisplay(const Mp::MapFrame& Frame, bool bGlobe)
{
	const bool bVisible = bGlobe || Frame.Opacity > 0.f;
	if (bVisible) EnsureWidget();
	if (!Display) return;
	Display->bVisible = bVisible;
	Display->bGlobe = bGlobe;
	Display->bRound = !bGlobe;
	Display->Frame = Frame;  // copie : le widget lit sur le même thread (Slate tique sur le thread du jeu)
	Display->Texture = ImageTexture;
	Display->Graticule.clear();
	if (Frame.bGraticule && Frame.GraticuleStepDeg > 0.0)
	{
		Mp::BuildGraticule(Mp::MapProjector(Frame.View), Frame.GraticuleStepDeg, Display->Graticule);
	}
	if (Widget.IsValid()) Widget->Invalidate(EInvalidateWidgetReason::Paint);
}

void UPanMapComponent::EnsureWidget()
{
	if (Widget.IsValid() || !GEngine || !GEngine->GameViewport) return;
	SAssignNew(Widget, SPanMap).Display(Display);
	WidgetContainer = SNew(SWeakWidget).PossiblyNullContent(Widget.ToSharedRef());
	// Au-dessus de la visière (E0-7, ordre 10) : la carte la recouvre quand elle est ouverte.
	GEngine->GameViewport->AddViewportWidgetContent(WidgetContainer.ToSharedRef(), 20);
}

void UPanMapComponent::RemoveWidget()
{
	if (WidgetContainer.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(WidgetContainer.ToSharedRef());
	}
	WidgetContainer.Reset();
	Widget.Reset();
}
