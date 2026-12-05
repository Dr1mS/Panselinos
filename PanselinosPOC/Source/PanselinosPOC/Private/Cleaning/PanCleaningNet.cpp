// Pansélinos - PROVISOIRE (fil POC) : voir PanCleaningNet.h.
#include "Cleaning/PanCleaningNet.h"

#include "Cleaning/PanProvisionalCleaning.h"
#include "CesiumGeoreference.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialParameterCollection.h"
#include "PanMoon.h"
#include "RenderingThread.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanClean, Log, All);

namespace
{
	constexpr int32 kWindowTexels = 1600;      // 64 m à 4 cm
	constexpr double kWindowSizeM = 64.0;
	constexpr double kRecenterM = 16.0;

	Pan::Contracts::Vec3d ToVec(const FVector& V) { return { V.X, V.Y, V.Z }; }
	FVector FromVec(const Pan::Contracts::Vec3d& V) { return FVector(V.X, V.Y, V.Z); }
}

APanCleaningNet::APanCleaningNet()
{
	PrimaryActorTick.bCanEverTick = true;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(10.f);
	State = MakeShared<Pan::Provisional::FCleaning>();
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
	MaskTexture = LoadObject<UTexture2D>(nullptr, TEXT("/Game/Regolith/T_CleanMask.T_CleanMask"));
	MoonParameters = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Regolith/MPC_Lune.MPC_Lune"));
	if (!MaskTexture)
	{
		UE_LOG(LogPanClean, Warning, TEXT("Texture /Game/Regolith/T_CleanMask absente : le sol nettoyé ne s'affichera pas (lancer tools/regolith_integrate.py)."));
	}
	WindowTexels.SetNumZeroed(kWindowTexels * kWindowTexels);
}

bool APanCleaningNet::HostApply(FPanNetStroke Stroke, int64& OutCleanedCm2, int64& OutDustG, int32& OutRefusal)
{
	check(HasAuthority());
	Stroke.HostOrder = NextHostOrder;
	Apply(Stroke, OutCleanedCm2, OutDustG, OutRefusal);
	if (OutRefusal != 0)
	{
		return false;
	}
	++NextHostOrder;
	MulticastStroke(Stroke);
	return true;
}

void APanCleaningNet::MulticastStroke_Implementation(const FPanNetStroke& Stroke)
{
	if (HasAuthority())
	{
		return; // déjà appliqué par l'hôte
	}
	int64 Cleaned, Dust;
	int32 Refusal;
	Apply(Stroke, Cleaned, Dust, Refusal);
	if (Refusal != 0)
	{
		UE_LOG(LogPanClean, Warning, TEXT("Passage %lld refusé en rejouant (raison %d) : copie désynchronisée."), Stroke.HostOrder, Refusal);
	}
}

void APanCleaningNet::Apply(const FPanNetStroke& S, int64& OutCleanedCm2, int64& OutDustG, int32& OutRefusal)
{
	using namespace Pan::Contracts;
	CleanStroke Stroke;
	Stroke.Id.Player = PlayerId(S.Player);
	Stroke.Id.Seq = uint32_t(S.Seq);
	Stroke.Tool = ToolId(S.Tool);
	Stroke.From = ToVec(S.From);
	Stroke.To = ToVec(S.To);
	Stroke.Up = ToVec(S.Up);
	Stroke.WidthMm = S.WidthMm;
	Stroke.TimeMs = S.TimeMs;
	Stroke.DurationMs = uint32_t(FMath::Max(0, S.DurationMs));
	StrokeLimits Limits;
	Limits.MaxDustG = S.LimitDustG;
	Limits.MaxWidthMm = S.LimitWidthMm;
	Limits.MaxHeadSpeedMmPerS = S.LimitHeadSpeedMmPerS;
	const CleanResult R = State->ApplyStroke(Stroke, Limits);
	OutRefusal = int32(R.Refusal);
	OutCleanedCm2 = R.CleanedCm2;
	OutDustG = R.DustG;
	if (R.IsAccepted())
	{
		TotalCleanedCm2 += R.CleanedCm2;
		if (R.CleanedCm2 > 0)
		{
			++Revision;
		}
	}
}

uint64 APanCleaningNet::GetStateHash() const
{
	return State->StateHash();
}

void APanCleaningNet::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	DisplayTimer += DeltaSeconds;
	if (DisplayTimer >= 0.1)
	{
		DisplayTimer = 0.0;
		UpdateDisplay(false);
	}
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
	if (!Georeference || !Pawn || !MaskTexture || !MoonParameters)
	{
		return;
	}

	// Recentre la fenêtre quand le joueur s'en éloigne (centre posé sur la sphère de référence).
	const FVector PawnEcef = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(Pawn->GetActorLocation());
	const FVector Dir = PawnEcef.GetSafeNormal();
	const FVector Center = Dir * Pan::Contracts::kMoonRadiusM;
	bool bRecentered = false;
	if (!bWindowValid || FVector::Dist(Center, WindowCenter) > kRecenterM)
	{
		WindowCenter = Center;
		bWindowValid = true;
		bRecentered = true;
	}
	if (!bForce && !bRecentered && DisplayedRevision == Revision)
	{
		return;
	}
	DisplayedRevision = Revision;

	using namespace Pan::Contracts;
	Vec3d E, N, U;
	LocalFrameAt(ToVec(WindowCenter), E, N, U);
	const FVector East = FromVec(E), North = FromVec(N);
	const FVector Origin = WindowCenter - (East + North) * (kWindowSizeM * 0.5);

	// Remplissage : seuls les texels propres des tuiles proches sont reportés dans la fenêtre.
	FMemory::Memzero(WindowTexels.GetData(), WindowTexels.Num());
	std::vector<MaskTileId> Tiles;
	State->TilesNear(ToVec(WindowCenter), kWindowSizeM, Tiles);
	TArray<uint8> Buffer;
	Buffer.SetNumUninitialized(Pan::Provisional::kTexelsPerSide * Pan::Provisional::kTexelsPerSide);
	for (MaskTileId Tile : Tiles)
	{
		MaskTileFrame F;
		State->GetTileFrame(Tile, F);
		const uint32 S = F.TexelsPerSide;
		State->CopyTexels(Tile, 0, 0, S, S, Buffer.GetData());
		const FVector TOrigin = FromVec(F.Origin), TEast = FromVec(F.East), TNorth = FromVec(F.North);
		// Repère de la tuile exprimé dans celui de la fenêtre (affine, les deux plans sont presque confondus).
		const double Ox = FVector::DotProduct(TOrigin - Origin, East) / F.TexelSizeM;
		const double Oy = FVector::DotProduct(TOrigin - Origin, North) / F.TexelSizeM;
		const double Exx = FVector::DotProduct(TEast, East), Exy = FVector::DotProduct(TEast, North);
		const double Nyx = FVector::DotProduct(TNorth, East), Nyy = FVector::DotProduct(TNorth, North);
		for (uint32 Y = 0; Y < S; ++Y)
		{
			const uint8* Row = Buffer.GetData() + size_t(Y) * S;
			for (uint32 X = 0; X < S; ++X)
			{
				// Saut rapide des mots de 8 texels sales (l'essentiel d'une tuile).
				if ((X & 7u) == 0 && X + 8 <= S)
				{
					uint64 Word;
					FMemory::Memcpy(&Word, Row + X, 8);
					if (Word == 0)
					{
						X += 7;
						continue;
					}
				}
				if (Row[X] == 0)
				{
					continue;
				}
				const double Px = Ox + (X + 0.5) * Exx + (Y + 0.5) * Nyx;
				const double Py = Oy + (X + 0.5) * Exy + (Y + 0.5) * Nyy;
				const int32 Wx = FMath::FloorToInt32(Px), Wy = FMath::FloorToInt32(Py);
				if (Wx >= 0 && Wy >= 0 && Wx < kWindowTexels && Wy < kWindowTexels)
				{
					WindowTexels[Wy * kWindowTexels + Wx] = Row[X];
				}
			}
		}
	}

	// Envoi au GPU (texture G8 non compressée, sans mips).
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, kWindowTexels, kWindowTexels);
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(WindowTexels.Num()));
	FMemory::Memcpy(Copy, WindowTexels.GetData(), WindowTexels.Num());
	MaskTexture->UpdateTextureRegions(0, 1, Region, kWindowTexels, 1, Copy,
		[](uint8* Data, const FUpdateTextureRegion2D* Regions) { FMemory::Free(Data); delete Regions; });

	// Repère de la fenêtre pour le matériau, en coordonnées Unreal (cm). L'origine est coupée en une
	// partie grossière (multiple de 4 096 cm, exacte en flottant) et un reste, pour garder la précision
	// loin de l'origine du monde.
	const FVector OriginU = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(Origin);
	const FVector EastU = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(East).GetSafeNormal();
	const FVector NorthU = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(North).GetSafeNormal();
	const FVector Hi(FMath::RoundToDouble(OriginU.X / 4096.0) * 4096.0, FMath::RoundToDouble(OriginU.Y / 4096.0) * 4096.0,
		FMath::RoundToDouble(OriginU.Z / 4096.0) * 4096.0);
	const FVector Lo = OriginU - Hi;
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanMaskHi"), FLinearColor(Hi.X, Hi.Y, Hi.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanMaskLo"), FLinearColor(Lo.X, Lo.Y, Lo.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanMaskEast"), FLinearColor(EastU.X, EastU.Y, EastU.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("CleanMaskNorth"), FLinearColor(NorthU.X, NorthU.Y, NorthU.Z, 0.f));
	UKismetMaterialLibrary::SetScalarParameterValue(this, MoonParameters, TEXT("CleanMaskSizeCm"), float(kWindowSizeM * 100.0));
}
