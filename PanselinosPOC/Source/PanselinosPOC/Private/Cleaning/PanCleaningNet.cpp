// Pansélinos - PROVISOIRE (fil POC) : voir PanCleaningNet.h.
#include "Cleaning/PanCleaningNet.h"

#include "Cleanliness/PanCleanliness.h"
#include "CleaningTools/PanPlayerTools.h"
#include "Slice/PanEra0Subsystem.h"
#include "Heritage/PanHeritageCatalog.h"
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

	Pan::Contracts::CleanStroke ToContract(const FPanNetStroke& S)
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
		return Stroke;
	}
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
	State = MakeShared<Pan::Cleanliness::CleanlinessAuthority>(Cfg);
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

bool APanCleaningNet::HostApply(FPanNetStroke Stroke, int64& OutCleanedCm2, int64& OutDustG, int32& OutRefusal, int32* OutFlags)
{
	using namespace Pan::Contracts;
	check(HasAuthority());
	OutCleanedCm2 = OutDustG = 0;
	if (OutFlags) { *OutFlags = 0; }
	if (!State)
	{
		OutRefusal = int32(CleanRefusal::NotLoaded);
		return false;
	}
	// Hôte des outils (E0-3) : outil débloqué, limites du joueur, réserve qui fait foi. Il appelle
	// l'autorité de propreté ; APanCleaningNet reste le seul écrivain de l'état (puis diffusion).
	Pan::CleaningTools::ToolHost* Host = nullptr;
	if (const UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(GetWorld()))
	{
		Host = Era0->GetToolHost();
	}
	if (Host)
	{
		const CleanStroke In = ToContract(Stroke);
		ReplicatedStroke Rep;
		const CleanResult R = Host->ProcessStroke(In, *State, &Rep);
		OutRefusal = int32(R.Refusal);
		OutCleanedCm2 = R.CleanedCm2;
		OutDustG = R.DustG;
		if (OutFlags) { *OutFlags = int32(R.Flags); }
		if (!R.IsAccepted())
		{
			return false;
		}
		Stroke.LimitDustG = Rep.Limits.MaxDustG;
		Stroke.LimitWidthMm = Rep.Limits.MaxWidthMm;
		Stroke.LimitHeadSpeedMmPerS = Rep.Limits.MaxHeadSpeedMmPerS;
		TotalCleanedCm2 += R.CleanedCm2;
		if (R.CleanedCm2 > 0) { ++Revision; }
	}
	else
	{
		// Sans hôte des outils (banc, carte sans partie) : limites portées par le passage.
		Apply(Stroke, OutCleanedCm2, OutDustG, OutRefusal);
		if (OutRefusal != 0)
		{
			return false;
		}
	}
	Stroke.HostOrder = NextHostOrder++;
	MulticastStroke(Stroke);
	return true;
}

void APanCleaningNet::MulticastStroke_Implementation(const FPanNetStroke& Stroke)
{
	if (HasAuthority())
	{
		return; // déjà appliqué par l'hôte
	}
	if (!bSnapshotReady || !State)
	{
		Queued.Add(Stroke);
		return;
	}
	if (Stroke.HostOrder <= SnapshotOrder)
	{
		return; // déjà dans l'instantané
	}
	int64 Cleaned, Dust;
	int32 Refusal;
	Apply(Stroke, Cleaned, Dust, Refusal);
	if (Refusal == int32(Pan::Contracts::CleanRefusal::NotLoaded))
	{
		// Normal loin du joueur local : la tuile lui arrivera par un instantané (E0-10).
		UE_LOG(LogPanClean, Verbose, TEXT("Passage %lld hors des tuiles locales."), Stroke.HostOrder);
	}
	else if (Refusal != 0)
	{
		UE_LOG(LogPanClean, Warning, TEXT("Passage %lld refusé en rejouant (raison %d) : copie désynchronisée."), Stroke.HostOrder, Refusal);
	}
}

void APanCleaningNet::Apply(const FPanNetStroke& S, int64& OutCleanedCm2, int64& OutDustG, int32& OutRefusal)
{
	using namespace Pan::Contracts;
	const CleanStroke Stroke = ToContract(S);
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

namespace
{
	// Instantané d'une tuile : identifiant (8 octets) puis paires (valeur, longueur sur 2 octets).
	void EncodeRle(const std::vector<uint8_t>& Raw, TArray<uint8>& Out)
	{
		Out.Reset();
		Out.Append(Raw.data(), 8);
		size_t I = 8;
		while (I < Raw.size())
		{
			const uint8 V = Raw[I];
			uint32 Run = 1;
			while (I + Run < Raw.size() && Raw[I + Run] == V && Run < 65535) { ++Run; }
			Out.Add(V);
			Out.Add(uint8(Run & 0xFF));
			Out.Add(uint8(Run >> 8));
			I += Run;
		}
	}

	bool DecodeRle(const TArray<uint8>& Rle, std::vector<uint8_t>& Raw)
	{
		if (Rle.Num() < 8)
		{
			return false;
		}
		Raw.assign(Rle.GetData(), Rle.GetData() + 8);
		for (int32 I = 8; I + 2 < Rle.Num(); I += 3)
		{
			Raw.insert(Raw.end(), size_t(Rle[I + 1]) | (size_t(Rle[I + 2]) << 8), Rle[I]);
		}
		return true;
	}
}

void APanCleaningNet::HostSendSnapshot(APanPlayerController* To)
{
	check(HasAuthority());
	if (!State)
	{
		return;
	}
	// Toutes les tuiles chargées chez l'hôte (rayon plus grand que la Lune).
	std::vector<Pan::Contracts::MaskTileId> Tiles;
	State->TilesNear(Pan::Contracts::Vec3d{ Pan::Contracts::kMoonRadiusM, 0, 0 }, 1e7, Tiles);
	std::vector<uint8_t> Raw;
	TArray<uint8> Rle;
	int64 Bytes = 0;
	for (Pan::Contracts::MaskTileId Tile : Tiles)
	{
		if (State->ExportTile(Tile, Raw))
		{
			EncodeRle(Raw, Rle);
			Bytes += Rle.Num();
			To->ClientCleanTile(Rle);
		}
	}
	To->ClientCleanSnapshotDone(NextHostOrder - 1, TotalCleanedCm2);
	UE_LOG(LogPanClean, Display, TEXT("Instantané envoyé : %d tuiles, %lld octets"), int32(Tiles.size()), Bytes);
}

void APanCleaningNet::ClientReceiveTile(const TArray<uint8>& Rle)
{
	std::vector<uint8_t> Raw;
	if (State && DecodeRle(Rle, Raw))
	{
		State->ImportTile(Raw);
		++Revision;
	}
}

void APanCleaningNet::ClientSnapshotDone(int64 InSnapshotOrder, int64 InTotalCleanedCm2)
{
	if (!State)
	{
		return;
	}
	SnapshotOrder = InSnapshotOrder;
	TotalCleanedCm2 = InTotalCleanedCm2;
	bSnapshotReady = true;
	Queued.Sort([](const FPanNetStroke& A, const FPanNetStroke& B) { return A.HostOrder < B.HostOrder; });
	for (const FPanNetStroke& S : Queued)
	{
		MulticastStroke_Implementation(S);
	}
	Queued.Reset();
	UE_LOG(LogPanClean, Display, TEXT("Instantané reçu (ordre %lld)"), SnapshotOrder);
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
	TArray<uint8> Texels;
	Texels.SetNumUninitialized(int32(Pan::Cleanliness::kTileBytes));
	uint64 Hash = 1469598103934665603ull;
	for (const Pan::Contracts::MaskTileId Tile : Tiles)
	{
		State->CopyTexels(Tile, 0, 0, Pan::Cleanliness::kTexelsPerSide, Pan::Cleanliness::kTexelsPerSide, Texels.GetData());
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

void APanCleaningNet::RefreshTileCache(const std::vector<uint64_t>& Tiles)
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
	for (auto It = TileCache.CreateIterator(); It; ++It)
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
	RefreshTileCache(Tiles);

	FMemory::Memzero(W.Data.GetData(), W.Data.Num());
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
	UpdateWindow(Near, FeetEcef, Dt);
	UpdateWindow(Far, FeetEcef, Dt);
}

const Pan::Contracts::ICleanAuthority* APanCleaningNet::GetCleanliness() const
{
	return State.Get();
}
