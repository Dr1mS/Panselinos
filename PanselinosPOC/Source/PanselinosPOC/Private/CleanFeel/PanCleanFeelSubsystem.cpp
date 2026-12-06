// Pansélinos - Ressenti du nettoyage : colle Unreal. Voir Public/CleanFeel/PanCleanFeelSubsystem.h.
// Non compilé dans le cloud (pas d'Unreal) : le fil POC le compile et l'essaie.
#include "CleanFeel/PanCleanFeelSubsystem.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

#include "CleanFeel/PanCleanFeel.h"
#include "Cleanliness/PanCleanliness.h"
#include "CleaningTools/PanPlayerTools.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "CesiumGeoreference.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PanMoon.h"
#include "RenderingThread.h"

#include <cmath>

DEFINE_LOG_CATEGORY_STATIC(LogPanCleanFeel, Log, All);

using namespace Pan::Contracts;

namespace
{
	using namespace Pan::Contracts;

	Vec3d ToVec(const FVector& V) { return { V.X, V.Y, V.Z }; }
	FVector FromVec(const Vec3d& V) { return FVector(V.X, V.Y, V.Z); }

	constexpr double kWindowSizeM = 64.0;   // comme la fenêtre proche d'E0-2 (4 cm par texel)
	constexpr int32 kWindowTexels = 1600;
	constexpr double kRecenterM = 16.0;
	constexpr double kOriginStepCm = 204800.0; // 2 048 m : le bruit du bord (période 6,4 m / 2,56 m) n'y bouge pas
	constexpr double kDustDensityGPerCm2 = 0.01; // 100 g/m² (Data/Balance/ere0.json), pour estimer la poussière d'un passage prédit

	// Profondeur du creusé, purement visuelle (le débit, les m² et la poussière n'en dépendent pas).
	// Décision du 6 décembre : 1 cm ; essai demandé à 3 cm. Au lancement : -ProfondeurNettoyage=3,
	// en jeu : console « pan.Nettoyage.ProfondeurCm 3 ».
	TAutoConsoleVariable<float> CVarDepthCm(
		TEXT("pan.Nettoyage.ProfondeurCm"), 3.f,
		TEXT("Profondeur visible du sol nettoyé, en cm (0 à 10 ; 3 = choix d'Adrien du 6 décembre)."),
		ECVF_Default);

	// Outil en 3D sous le curseur (remplace le cercle de portée). Formes : Proposition.
	TAutoConsoleVariable<int32> CVarTool3D(
		TEXT("pan.Nettoyage.Outil3D"), 1,
		TEXT("1 = outil en 3D sous le curseur (brosse, balayette...), 0 = caché."),
		ECVF_Default);

	// Poussière soulevée plus visible (GDD §6, réglage du menu F7) : 0 = réel, 1 = le plus visible.
	TAutoConsoleVariable<float> CVarDustVisibility(
		TEXT("pan.Poussiere.Visibilite"), 0.f,
		TEXT("Poussière soulevée plus visible : 0 = réel, 1 = le plus visible."),
		ECVF_Default);
}

UPanCleanFeelSubsystem::UPanCleanFeelSubsystem() = default;
UPanCleanFeelSubsystem::UPanCleanFeelSubsystem(FVTableHelper& Helper) : Super(Helper) {}
UPanCleanFeelSubsystem::~UPanCleanFeelSubsystem() = default;

UPanCleanFeelSubsystem* UPanCleanFeelSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UPanCleanFeelSubsystem>() : nullptr;
}

bool UPanCleanFeelSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && World->IsGameWorld() && World->GetNetMode() != NM_DedicatedServer;
}

void UPanCleanFeelSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Pan::CleanFeel::TraceConfig TC;
	Traces = std::make_unique<Pan::CleanFeel::TraceLayer>(TC);
	Window = std::make_unique<Pan::CleanFeel::FeelWindow>();
	Pan::CleanFeel::DustConfig DC;
	DC.Seed = uint32(FPlatformTime::Cycles());
	Dust = std::make_unique<Pan::CleanFeel::DustSim>(DC);
	ContactCalc = std::make_unique<Pan::CleanFeel::ContactFeel>();
	ToolPose = std::make_unique<Pan::CleanFeel::ToolModel>();
	FeelTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/CleanFeel/T_CleanFeel.T_CleanFeel"));
	MoonParameters = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Regolith/MPC_Lune.MPC_Lune"));
	float DepthFromCommandLine = 0.f;
	if (FParse::Value(FCommandLine::Get(), TEXT("ProfondeurNettoyage="), DepthFromCommandLine))
	{
		CVarDepthCm->Set(DepthFromCommandLine, ECVF_SetByCommandline);
		UE_LOG(LogPanCleanFeel, Log, TEXT("Profondeur du creusé : %.1f cm (ligne de commande)."), DepthFromCommandLine);
	}
	if (!FeelTexture)
	{
		UE_LOG(LogPanCleanFeel, Warning, TEXT("/Game/CleanFeel/T_CleanFeel absente : pas de creusé (lancer tools/cleanfeel/cleanfeel_integrate.py)."));
	}
}

void UPanCleanFeelSubsystem::Deinitialize()
{
	if (GrainActor)
	{
		GrainActor->Destroy();
		GrainActor = nullptr;
	}
	if (ToolActor)
	{
		ToolActor->Destroy();
		ToolActor = nullptr;
	}
	ToolMeshes.Reset();
	ToolMaterials.Reset();
	LocalTools = nullptr;
	Super::Deinitialize();
}

TStatId UPanCleanFeelSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPanCleanFeelSubsystem, STATGROUP_Tickables);
}

void UPanCleanFeelSubsystem::SetMask(const Pan::Cleanliness::CleanlinessAuthority* InMask)
{
	Mask = InMask;
	// Autre masque : la fenêtre repart de zéro (ses relevés de tuiles ne valent plus).
	Window = std::make_unique<Pan::CleanFeel::FeelWindow>();
	bWindowReset = true;
}

void UPanCleanFeelSubsystem::SetLocalTools(const Pan::CleaningTools::PlayerTools* Tools)
{
	LocalTools = Tools;
	if (!Tools && Traces) Traces->SetDraft(nullptr);
}

void UPanCleanFeelSubsystem::SetQuartersPerPass(ToolId Tool, int32 Quarters)
{
	// La couche des sillons garde sa copie (TraceConfig) : on la recrée, elle est cosmétique.
	Pan::CleanFeel::TraceConfig TC;
	const int32 T = int32(Tool);
	if (T >= 1 && T <= 4) TC.QuartersPerPass[T] = uint8(FMath::Clamp(Quarters, 1, 4));
	for (int32 K = 1; K <= 4; ++K)
	{
		if (K != T && Traces) TC.QuartersPerPass[K] = uint8(Traces->QuartersPerPass(ToolId(K)));
	}
	Traces = std::make_unique<Pan::CleanFeel::TraceLayer>(TC);
	Window = std::make_unique<Pan::CleanFeel::FeelWindow>();
	bWindowReset = true;
}

void UPanCleanFeelSubsystem::SetDustVisibility(float Value)
{
	if (Dust) Dust->Config.Visibility = FMath::Max(0.0, double(Value));
}

void UPanCleanFeelSubsystem::OnLocalStroke(const CleanStroke& Stroke)
{
	if (!Traces) return;
	if (LatencyFirstStrokeS < 0.0) LatencyFirstStrokeS = FPlatformTime::Seconds();
	const Pan::CleanFeel::StampResult R = Traces->StampPredicted(Stroke, ClockMs, Mask);
	SweptTexels += R.Texels;
	DirtyTexels += R.DirtyTexels;
	// Grains tout de suite, d'après ce que cette machine sait du sol (la vraie
	// masse arrive avec la réponse de l'hôte, mais l'œil n'attend pas).
	if (Dust && R.Texels > 0)
	{
		const double LenCm = FVector::Dist(FromVec(Stroke.From), FromVec(Stroke.To)) * 100.0;
		const double AreaCm2 = LenCm * double(Stroke.WidthMm) * 0.1;
		const double Q = double(Traces->QuartersPerPass(Stroke.Tool)) / 4.0;
		const double Grams = AreaCm2 * kDustDensityGPerCm2 * Q * double(R.DirtyTexels) / double(R.Texels);
		Dust->EmitForStroke(Stroke.Tool, Stroke.From, Stroke.To, Stroke.Up, Stroke.WidthMm, Grams, ClockS);
	}
}

void UPanCleanFeelSubsystem::OnStrokeConfirmed(const CleanStroke& Stroke, const CleanResult& Result)
{
	if (!Traces || !Result.IsAccepted()) return;
	Traces->StampConfirmed(Stroke);
	if (Dust && Stroke.Id.Player != LocalPlayer && Result.DustG > 0)
	{
		Dust->EmitForStroke(Stroke.Tool, Stroke.From, Stroke.To, Stroke.Up, Stroke.WidthMm, double(Result.DustG), ClockS);
	}
}

void UPanCleanFeelSubsystem::OnStrokeRejected(CommandId Stroke)
{
	if (!Traces) return;
	Traces->Reject(Stroke);
}

void UPanCleanFeelSubsystem::SetPlayerState(ToolId Tool, bool bActive, MassG ReserveG, MassG CapacityG, AreaCm2 CleanedCm2)
{
	PlayerTool = Tool;
	bPlayerActive = bActive;
	PlayerReserveG = ReserveG;
	PlayerCapacityG = CapacityG;
	PlayerCleanedCm2 = CleanedCm2;
}

bool UPanCleanFeelSubsystem::EnsureView()
{
	if (!Georeference) Georeference = FPanMoon::Find(GetWorld());
	return Georeference != nullptr;
}

void UPanCleanFeelSubsystem::Tick(float DeltaTime)
{
	ClockS += DeltaTime;
	ClockMs = int64(ClockS * 1000.0);
	if (!Traces) return;
	Traces->Expire(ClockMs);

	// Passage en cours de la tête (pas encore envoyé) : creusé dès cette trame.
	// Les sous-systèmes « tickables » passent après les acteurs : la tête a déjà
	// avancé pour cette trame quand on la lit.
	{
		CleanStroke Draft;
		if (LocalTools && LocalTools->PendingStroke(Draft)) Traces->SetDraft(&Draft);
		else Traces->SetDraft(nullptr);
	}

	// Son : ce que la tête a trouvé depuis la trame précédente.
	Pan::CleanFeel::ContactInput In;
	In.Tool = PlayerTool;
	In.bActive = bPlayerActive;
	In.SweptTexels = SweptTexels;
	In.DirtyTexels = DirtyTexels;
	In.ReserveG = PlayerReserveG;
	In.ReserveCapacityG = PlayerCapacityG;
	In.PlayerCleanedCm2 = PlayerCleanedCm2;
	In.DtS = DeltaTime;
	const Pan::CleanFeel::ContactOutput O = ContactCalc->Update(In);
	SweptTexels = DirtyTexels = 0;
	if (Dust) Dust->Config.Visibility = FMath::Max(0.0, double(CVarDustVisibility.GetValueOnGameThread()));
	const float DepthCm = FMath::Clamp(CVarDepthCm.GetValueOnGameThread(), 0.f, 10.f);
	if (MoonParameters && DepthCm != SentDepthCm)
	{
		SentDepthCm = DepthCm;
		UKismetMaterialLibrary::SetScalarParameterValue(this, MoonParameters, TEXT("CleanFeelDepthCm"), DepthCm);
	}
	Contact.Dirt = O.Dirt; Contact.Grit = O.Grit; Contact.Smooth = O.Smooth; Contact.Pitch = O.Pitch;
	Contact.ReserveTicks = O.ReserveTicks; Contact.TickPitch = O.TickPitch; Contact.bSquareMeter = O.bSquareMeter;
	Contact.Rumble = O.Rumble; Contact.ToolDirt = O.ToolDirt;

	UWorld* World = GetWorld();
	const APlayerController* PC = World ? World->GetFirstPlayerController() : nullptr;
	const APawn* Pawn = PC ? PC->GetPawn() : nullptr;
	if (!Pawn || !EnsureView()) return;
	const FVector Up = FPanMoon::UpAt(Georeference, Pawn->GetActorLocation());
	const FVector Feet = Pawn->GetActorLocation() - Up * Pawn->GetSimpleCollisionHalfHeight();
	const FVector FeetEcef = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Feet);
	UpdateWindow(FeetEcef, false);
	UpdateGrains(ClockS);
	UpdateTool(FeetEcef, DeltaTime);
}

void UPanCleanFeelSubsystem::UpdateWindow(const FVector& FeetEcef, bool bForce)
{
	if (!FeelTexture || !MoonParameters) return;
	bool bRecentered = false;
	if (!bWinValid || FVector::Dist(FeetEcef, WinCenter) > kRecenterM)
	{
		WinCenter = FeetEcef;
		Vec3d E, N, U;
		LocalFrameAt(ToVec(WinCenter), E, N, U);
		WinEast = FromVec(E);
		WinNorth = FromVec(N);
		WinOrigin = WinCenter - (WinEast + WinNorth) * (kWindowSizeM * 0.5);
		bWinValid = true;
		bRecentered = true;
	}
	// À chaque trame : Fill ne refait que les texels des tuiles changées depuis
	// l'appel précédent (journal des tuiles), quelques centièmes de ms d'habitude.
	const bool bAll = bForce || bRecentered || bWindowReset;
	bWindowReset = false;

	Pan::CleanFeel::WindowFrame W;
	W.Origin = ToVec(WinOrigin);
	W.East = ToVec(WinEast);
	W.North = ToVec(WinNorth);
	W.SizeM = kWindowSizeM;
	W.Texels = kWindowTexels;
	const double FillT0 = FPlatformTime::Seconds();
	Window->Fill(Mask, Traces.get(), W, WinData);
	if (FParse::Param(FCommandLine::Get(), TEXT("PanLatency")))
	{
		static double Sum = 0, Max = 0, Since = FillT0;
		static int32 N = 0;
		const double Ms = (FPlatformTime::Seconds() - FillT0) * 1000.0;
		Sum += Ms; Max = FMath::Max(Max, Ms); ++N;
		if (FillT0 - Since >= 5.0)
		{
			UE_LOG(LogPanCleanFeel, Display, TEXT("Latence (creusé) : remplissage de la fenêtre %.2f ms en moyenne, %.1f ms au plus (%d)"), N ? Sum / N : 0.0, Max, N);
			Sum = Max = 0; N = 0; Since = FillT0;
		}
	}
	if (FParse::Param(FCommandLine::Get(), TEXT("PanFeelDump")))
	{
		// Diagnostic : texels non nuls de la fenêtre et histogramme de la profondeur (G).
		int32 NonZero = 0, Hist[5] = { 0, 0, 0, 0, 0 };
		for (size_t K = 0; K + 3 < WinData.size(); K += 4)
		{
			if (WinData[K] | WinData[K + 1] | WinData[K + 2] | WinData[K + 3])
			{
				++NonZero;
				++Hist[FMath::Clamp((int32(WinData[K + 1]) + 32) / 64, 0, 4)];
			}
		}
		UE_LOG(LogPanCleanFeel, Display, TEXT("Fenêtre du creusé : %d texels non nuls, profondeur G ~0:%d 1/4:%d 2/4:%d 3/4:%d 4/4:%d, boîte %d..%d x %d..%d"),
			NonZero, Hist[0], Hist[1], Hist[2], Hist[3], Hist[4], Window->BoxI0, Window->BoxI1, Window->BoxJ0, Window->BoxJ1);
	}

	// Envoi : seulement le rectangle réécrit (tout, si la fenêtre a bougé).
	const int32 I0 = bAll ? 0 : Window->DirtyI0;
	const int32 J0 = bAll ? 0 : Window->DirtyJ0;
	const int32 I1 = bAll ? kWindowTexels : Window->DirtyI1;
	const int32 J1 = bAll ? kWindowTexels : Window->DirtyJ1;
	if (I1 > I0 && J1 > J0)
	{
		const int32 W4 = (I1 - I0) * 4;
		uint8* Copy = static_cast<uint8*>(FMemory::Malloc(size_t(W4) * size_t(J1 - J0)));
		for (int32 J = J0; J < J1; ++J)
		{
			FMemory::Memcpy(Copy + size_t(J - J0) * W4, WinData.data() + (size_t(J) * kWindowTexels + size_t(I0)) * 4, W4);
		}
		// T_CleanFeel est importée en BGRA8 (format des textures 8 bits d'Unreal) : l'octet 0 en mémoire
		// est le bleu. La fenêtre est en RGBA ; sans cet échange, le shader lirait l'outil à la place du bord.
		if (FeelTexture->GetPixelFormat() == PF_B8G8R8A8)
		{
			const size_t Bytes = size_t(W4) * size_t(J1 - J0);
			for (size_t K = 0; K + 3 < Bytes; K += 4) { Swap(Copy[K], Copy[K + 2]); }
		}
		if (LatencyFirstStrokeS > 0.0 && FParse::Param(FCommandLine::Get(), TEXT("PanLatency")))
		{
			// Mesure (-PanLatency) : du passage reçu (prédit) à l'envoi de la fenêtre au GPU.
			static double Sum = 0, Max = 0, Since = FPlatformTime::Seconds();
			static int32 N = 0, Uploads = 0;
			const double Wait = (FPlatformTime::Seconds() - LatencyFirstStrokeS) * 1000.0;
			Sum += Wait; Max = FMath::Max(Max, Wait); ++N;
			++Uploads;
			const double Now = FPlatformTime::Seconds();
			if (Now - Since >= 5.0)
			{
				UE_LOG(LogPanCleanFeel, Display, TEXT("Latence (creusé) : passage -> fenêtre envoyée %.1f ms en moyenne, %.0f ms au plus ; %.1f envois/s ; boîte %d x %d texels"),
					N ? Sum / N : 0.0, Max, Uploads / (Now - Since), I1 - I0, J1 - J0);
				Sum = Max = 0; N = Uploads = 0; Since = Now;
			}
		}
		LatencyFirstStrokeS = -1.0;
		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(I0, J0, 0, 0, I1 - I0, J1 - J0);
		FeelTexture->UpdateTextureRegions(0, 1, Region, uint32(W4), 4, Copy,
			[](uint8* Data, const FUpdateTextureRegion2D* Regions) { FMemory::Free(Data); delete Regions; });
	}

	if (!bAll) return;  // le repère du matériau ne change qu'au recentrage

	// Repère pour le matériau (cm, Unreal), origine coupée Hi / Lo comme E0-2.
	const FVector OriginU = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(WinOrigin);
	const FVector EastU = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(WinEast).GetSafeNormal();
	const FVector NorthU = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(WinNorth).GetSafeNormal();
	const FVector Hi(FMath::RoundToDouble(OriginU.X / 4096.0) * 4096.0, FMath::RoundToDouble(OriginU.Y / 4096.0) * 4096.0, FMath::RoundToDouble(OriginU.Z / 4096.0) * 4096.0);
	const FVector Lo = OriginU - Hi;
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanFeelHi"), FLinearColor(Hi.X, Hi.Y, Hi.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanFeelLo"), FLinearColor(Lo.X, Lo.Y, Lo.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanFeelEast"), FLinearColor(EastU.X, EastU.Y, EastU.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanFeelNorth"), FLinearColor(NorthU.X, NorthU.Y, NorthU.Z, 0.f));
	UKismetMaterialLibrary::SetScalarParameterValue(this, MoonParameters, TEXT("CleanFeelSizeCm"), float(kWindowSizeM * 100.0));
	if (FParse::Param(FCommandLine::Get(), TEXT("PanFeelNoRelief")))
	{
		// Comparaison : le creusé sans relief (seulement le bord irrégulier et l'assombrissement).
		UKismetMaterialLibrary::SetScalarParameterValue(this, MoonParameters, TEXT("CleanFeelRelief"), 0.f);
	}
	// Origine du bruit et des sillons : réseau de 2 048 m (multiple exact en flottant).
	const FVector Snap(FMath::RoundToDouble(OriginU.X / kOriginStepCm) * kOriginStepCm, FMath::RoundToDouble(OriginU.Y / kOriginStepCm) * kOriginStepCm, FMath::RoundToDouble(OriginU.Z / kOriginStepCm) * kOriginStepCm);
	if (!Snap.Equals(OriginUnreal))
	{
		OriginUnreal = Snap;
		UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanFeelOrigin"), FLinearColor(Snap.X, Snap.Y, Snap.Z, 0.f));
	}
}

void UPanCleanFeelSubsystem::UpdateGrains(double NowS)
{
	if (!Dust) return;
	Dust->Advance(NowS);
	UWorld* World = GetWorld();
	if (!Grains && World)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		GrainActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!GrainActor) return;
		Grains = NewObject<UInstancedStaticMeshComponent>(GrainActor, TEXT("PanGrains"));
		Grains->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
		UMaterialInterface* GrainMat = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/CleanFeel/M_Grain.M_Grain"));
		if (GrainMat) Grains->SetMaterial(0, GrainMat);
		Grains->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Grains->SetCastShadow(true);  // l'ombre du grain sur le sol se lit mieux que le grain
		Grains->NumCustomDataFloats = 1;  // teinte (0..1)
		GrainActor->SetRootComponent(Grains);
		Grains->RegisterComponent();
	}
	if (!Grains || !Georeference) return;
	std::vector<Pan::CleanFeel::GrainInstance> Now;
	Dust->Evaluate(NowS, Now);
	const int32 Count = int32(Now.size());
	TArray<FTransform> Xf;
	Xf.SetNum(Count);
	for (int32 K = 0; K < Count; ++K)
	{
		const FVector P = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FromVec(Now[K].Position));
		const double ScaleS = double(Now[K].Size) * 100.0 / 100.0;  // sphère de 100 cm -> taille du grain
		Xf[K] = FTransform(FQuat::Identity, P, FVector(ScaleS));
	}
	// Ajuste le nombre d'instances puis met tout à jour d'un coup.
	while (Grains->GetInstanceCount() < Count) Grains->AddInstance(FTransform::Identity, true);
	while (Grains->GetInstanceCount() > Count) Grains->RemoveInstance(Grains->GetInstanceCount() - 1);
	if (Count > 0)
	{
		Grains->BatchUpdateInstancesTransforms(0, Xf, true, true, true);
		for (int32 K = 0; K < Count; ++K) Grains->SetCustomDataValue(K, 0, float(Now[K].Shade) / 255.f, false);
		Grains->MarkRenderStateDirty();
	}
}

void UPanCleanFeelSubsystem::UpdateTool(const FVector& FeetEcef, float DeltaTime)
{
	using namespace Pan::CleanFeel;
	UWorld* World = GetWorld();
	const ToolId Tool = LocalTools ? LocalTools->Equipped() : ToolId::None;
	const bool bShow = World && Georeference && ToolPose && Tool != ToolId::None && CVarTool3D.GetValueOnGameThread() != 0;
	if (!bShow)
	{
		if (ToolActor) ToolActor->SetActorHiddenInGame(true);
		return;
	}
	if (Tool != ShownTool)
	{
		ToolPose = std::make_unique<ToolModel>();  // autre outil : pose repartie de zéro
		ShownTool = Tool;
	}
	const Pan::CleaningTools::ToolHead& Head = LocalTools->Head();
	const ToolSpec Spec = LocalTools->Catalog().Effective(Tool);
	ToolModelInput In;
	In.Tool = Tool;
	In.WidthMm = Spec.WidthMm;
	In.HeadPos = Head.HeadPosition();
	if (In.HeadPos.X == 0.0 && In.HeadPos.Y == 0.0 && In.HeadPos.Z == 0.0) In.HeadPos = ToVec(FeetEcef);  // pas encore de curseur
	Vec3d E, N, U;
	LocalFrameAt(In.HeadPos, E, N, U);
	In.Up = U;
	In.Feet = ToVec(FeetEcef);
	In.bWorking = Head.IsWorking();
	In.MaxSpeedMps = double(Spec.HeadSpeedMmPerS) * double(FMath::Max<uint32>(1, LocalTools->Catalog().Balance().PassesPerRow(Tool))) / 1000.0;
	ToolPose->Update(In, double(DeltaTime));
	const std::vector<ToolPart>& Parts = ToolPose->Parts();

	if (!ToolActor)
	{
		FActorSpawnParameters Params;
		Params.ObjectFlags |= RF_Transient;
		ToolActor = World->SpawnActor<AActor>(AActor::StaticClass(), FTransform::Identity, Params);
		if (!ToolActor) return;
		USceneComponent* Root = NewObject<USceneComponent>(ToolActor, TEXT("PanToolRoot"));
		ToolActor->SetRootComponent(Root);
		Root->RegisterComponent();
	}
	if (!ToolCube) ToolCube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	if (!ToolCylinder) ToolCylinder = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (!ToolShapeMaterial) ToolShapeMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	UMaterialInterface* const ShapeMat = ToolShapeMaterial;
	while (ToolMeshes.Num() < int32(Parts.size()))
	{
		UStaticMeshComponent* C = NewObject<UStaticMeshComponent>(ToolActor);
		C->SetMobility(EComponentMobility::Movable);
		C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		C->SetCastShadow(true);
		C->SetupAttachment(ToolActor->GetRootComponent());
		C->RegisterComponent();
		UMaterialInstanceDynamic* M = ShapeMat ? UMaterialInstanceDynamic::Create(ShapeMat, C) : nullptr;
		if (M) C->SetMaterial(0, M);
		ToolMeshes.Add(C);
		ToolMaterials.Add(M);
	}
	ToolActor->SetActorHiddenInGame(false);
	for (int32 K = 0; K < ToolMeshes.Num(); ++K)
	{
		UStaticMeshComponent* C = ToolMeshes[K];
		if (K >= int32(Parts.size()))
		{
			C->SetVisibility(false);
			continue;
		}
		const ToolPart& P = Parts[size_t(K)];
		UStaticMesh* Mesh = P.Kind == ToolPart::Shape::Box ? ToolCube.Get() : ToolCylinder.Get();
		if (C->GetStaticMesh() != Mesh) C->SetStaticMesh(Mesh);
		// Cube et cylindre de base : 100 cm, centrés (cylindre : rayon 50 cm, axe Z).
		const FVector Pos = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FromVec(P.Center));
		const FVector AX = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(FromVec(P.AxisX)).GetSafeNormal();
		const FVector AZ = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(FromVec(P.AxisZ)).GetSafeNormal();
		const FQuat Rot = FRotationMatrix::MakeFromZX(AZ, AX).ToQuat();
		const FVector Scale(2.0 * P.HalfM.X, 2.0 * P.HalfM.Y, 2.0 * P.HalfM.Z);
		C->SetWorldTransform(FTransform(Rot, Pos, Scale));
		C->SetVisibility(true);
		if (UMaterialInstanceDynamic* M = ToolMaterials[K])
		{
			M->SetVectorParameterValue(TEXT("Color"), FLinearColor::FromSRGBColor(FColor(P.R, P.G, P.B)));
		}
	}
}
