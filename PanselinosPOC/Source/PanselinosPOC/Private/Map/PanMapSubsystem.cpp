// Pansélinos - Carte et globe (lot E0-19) : colle Unreal, côté monde.
// NON COMPILÉ DANS LE CLOUD (voir tools/map/INTEGRATION.md).
#include "Map/PanMapSubsystem.h"

#include "Map/PanMapComponent.h"
#include "Map/PanMapCoverage.h"
#include "Map/PanMapView.h"
#include "Cleaning/PanCleaningNet.h"
#include "Cleanliness/PanCleanliness.h"
#include "Depot/PanDepotActor.h"
#include "Heritage/PanHeritageSiteActor.h"
#include "Heritage/PanHeritageCatalog.h"
#include "PanDem.h"

#include "CesiumGeoreference.h"
#include "Engine/Texture2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "TextureResource.h"

namespace Ct = Pan::Contracts;
namespace Mp = Pan::Map;

namespace
{
	/** Nom d'un site du patrimoine dans Data/Heritage/textes_fr.json (E0-8), lu une fois ; la clé sinon. */
	std::string HeritageName(const std::string& NameKey, const std::string& Fallback)
	{
		static TMap<FString, FString> Names;
		static bool bLoaded = false;
		if (!bLoaded)
		{
			bLoaded = true;
			FString Json;
			if (FFileHelper::LoadFileToString(Json, *FPaths::Combine(FPaths::ProjectDir(), TEXT("Data/Heritage/textes_fr.json"))))
			{
				TSharedPtr<FJsonObject> Root;
				const TSharedRef<TJsonReader<>> Reader = TJsonReaderFactory<>::Create(Json);
				const TSharedPtr<FJsonObject>* Texts = nullptr;
				if (FJsonSerializer::Deserialize(Reader, Root) && Root.IsValid() && Root->TryGetObjectField(TEXT("textes"), Texts))
				{
					for (const auto& Pair : (*Texts)->Values)
					{
						FString V;
						if (Pair.Value.IsValid() && Pair.Value->TryGetString(V)) Names.Add(FString(Pair.Key), MoveTemp(V));
					}
				}
			}
		}
		if (const FString* V = Names.Find(UTF8_TO_TCHAR(NameKey.c_str())))
		{
			const FTCHARToUTF8 Utf8(**V);
			return std::string(Utf8.Get(), Utf8.Length());
		}
		return Fallback;
	}

	/** Relief de la carte : le MNT NAC d'Apollo 11 là où il couvre, sinon le relief
	 *  global (LOLA, à produire sur le PC), sinon rien (la carte reste grise).
	 *  Covers() avant HeightAt() : pas de test de NaN, faux sous /fp:fast. */
	class FPanMapRelief final : public Mp::IReliefSampler
	{
	public:
		FPanMapRelief(TSharedPtr<const FPanDem> InLocal, TSharedPtr<const FPanDem> InGlobal)
			: Local(MoveTemp(InLocal)), Global(MoveTemp(InGlobal)) {}

		virtual bool HeightM(double LatDeg, double LonDeg, double& OutM) const override
		{
			if (Local.IsValid() && Local->Covers(LatDeg, LonDeg, 1.0))
			{
				OutM = Local->HeightAt(LatDeg, LonDeg);
				return true;
			}
			if (Global.IsValid() && Global->Covers(LatDeg, LonDeg, 1.0))
			{
				OutM = Global->HeightAt(LatDeg, LonDeg);
				return true;
			}
			return false;
		}

	private:
		TSharedPtr<const FPanDem> Local;
		TSharedPtr<const FPanDem> Global;
	};

	constexpr uint32 kGlobeW = 2048;  // 1 px ≈ 5,3 km à l'équateur : le nettoyage reste un point (agrandi par l'affichage)
	constexpr uint32 kGlobeH = 1024;
}

UPanMapSubsystem::UPanMapSubsystem() = default;
UPanMapSubsystem::UPanMapSubsystem(FVTableHelper& Helper) : Super(Helper) {}
UPanMapSubsystem::~UPanMapSubsystem() = default;

UPanMapSubsystem* UPanMapSubsystem::Get(const UWorld* World)
{
	return World ? World->GetSubsystem<UPanMapSubsystem>() : nullptr;
}

bool UPanMapSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* World = Cast<UWorld>(Outer);
	return World && (World->WorldType == EWorldType::Game || World->WorldType == EWorldType::PIE);
}

void UPanMapSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	Coverage = MakeUnique<Mp::MapCoverage>();

	const FString Project = FPaths::ProjectDir();
	LocalDem = FPanDem::Load(FPaths::Combine(Project, LocalReliefBase));
	GlobalDem = FPanDem::Load(FPaths::Combine(Project, GlobalReliefBase));
	if (LocalDem.IsValid() || GlobalDem.IsValid()) Relief = MakeShared<const FPanMapRelief>(LocalDem, GlobalDem);
	UE_LOG(LogTemp, Log, TEXT("Carte (E0-19) : relief local %s, relief global %s"),
		LocalDem.IsValid() ? TEXT("chargé") : TEXT("absent"), GlobalDem.IsValid() ? TEXT("chargé") : TEXT("absent"));
}

void UPanMapSubsystem::Deinitialize()
{
	MarkerProviders.Reset();
	CoverageSender = nullptr;
	Relief.Reset();
	Coverage.Reset();
	Super::Deinitialize();
}

TStatId UPanMapSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UPanMapSubsystem, STATGROUP_Tickables);
}

TSharedPtr<const Mp::IReliefSampler> UPanMapSubsystem::GetRelief() const
{
	return Relief;  // nul sans aucun MNT : la carte montre un disque gris
}

bool UPanMapSubsystem::IsAuthority() const
{
	const UWorld* World = GetWorld();
	return World && World->GetNetMode() != NM_Client;
}

ACesiumGeoreference* UPanMapSubsystem::FindGeoreference() const
{
	if (!Georeference.IsValid())
	{
		UWorld* World = GetWorld();
		for (TActorIterator<ACesiumGeoreference> It(World); It; ++It)
		{
			Georeference = *It;
			break;
		}
	}
	return Georeference.Get();
}

bool UPanMapSubsystem::ToMoonFixed(const FVector& Unreal, Ct::Vec3d& Out) const
{
	ACesiumGeoreference* Geo = FindGeoreference();
	if (!Geo) return false;
	const FVector P = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(Unreal);
	Out = Ct::Vec3d{ P.X, P.Y, P.Z };
	return true;
}

bool UPanMapSubsystem::HeadingOf(const AActor* Actor, double& OutRad) const
{
	if (!Actor) return false;
	Ct::Vec3d P, Q;
	const FVector Loc = Actor->GetActorLocation();
	if (!ToMoonFixed(Loc, P) || !ToMoonFixed(Loc + Actor->GetActorForwardVector() * 100.0, Q)) return false;
	const FVector Up = FVector(P.X, P.Y, P.Z).GetSafeNormal();
	FVector East = FVector::CrossProduct(FVector::ZAxisVector, Up);
	if (!East.Normalize()) return false;  // pôle : cap indéfini
	const FVector North = FVector::CrossProduct(Up, East);
	const FVector D(Q.X - P.X, Q.Y - P.Y, Q.Z - P.Z);
	OutRad = FMath::Atan2(FVector::DotProduct(D, East), FVector::DotProduct(D, North));
	return true;
}

int64 UPanMapSubsystem::GetTeamCleanedCm2() const
{
	const APanCleaningNet* Net = APanCleaningNet::Get(GetWorld());
	return Net ? Net->GetTotalCleanedCm2() : 0;
}

void UPanMapSubsystem::Tick(float DeltaSeconds)
{
	if (!Coverage) return;
	// La carte de poche du joueur local (M ou « , »), où qu'il soit : posée ici pour ne toucher à aucune classe du POC.
	if (APlayerController* PC = GetWorld()->GetFirstPlayerController()) UPanMapComponent::EnsureOn(PC);
	UpdateTimerS += DeltaSeconds;
	SendTimerS += DeltaSeconds;
	GlobeTimerS += DeltaSeconds;

	// Hôte et solo autour de tous les joueurs (la carte de l'équipe) ; un joueur autour de lui seul,
	// en simple aperçu par-dessus ce que l'hôte lui envoie : son propre travail s'affiche sans attendre
	// le delta, mais seul l'hôte décide de ce qui reste sur la carte.
	if (UpdateTimerS >= CoverageUpdateS)
	{
		UpdateTimerS = 0.0;
		UpdateCoverage();
	}

	if (IsAuthority() && SendTimerS >= CoverageSendS)
	{
		SendTimerS = 0.0;
		std::vector<uint8_t> Delta;
		Coverage->TakeDelta(Delta, Mp::kPlayersOutlet, size_t(FMath::Max(CoverageMaxDeltaBytes, 0)));
		if (!Delta.empty() && CoverageSender)
		{
			CoverageSender(TArray<uint8>(Delta.data(), static_cast<int32>(Delta.size())));
		}
	}

	if (GlobeTimerS >= GlobeTextureS && Coverage->Revision() != GlobeRevision)
	{
		GlobeTimerS = 0.0;
		UpdateGlobeTexture();
	}
}

void UPanMapSubsystem::UpdateCoverage()
{
	APanCleaningNet* Net = APanCleaningNet::Get(GetWorld());
	Pan::Cleanliness::CleanlinessAuthority* Mask = Net ? Net->GetMutableCleanliness() : nullptr;
	if (!Mask) return;

	// Autour de chaque joueur (hôte : tous ; joueur : lui seul, les autres tuiles ne sont pas chez lui).
	std::vector<Ct::Vec3d> Focus;
	if (const AGameStateBase* GS = GetWorld()->GetGameState())
	{
		for (const APlayerState* PS : GS->PlayerArray)
		{
			const APawn* Pawn = PS ? PS->GetPawn() : nullptr;
			if (!Pawn) continue;
			if (!IsAuthority() && !Pawn->IsLocallyControlled()) continue;
			Ct::Vec3d P;
			if (ToMoonFixed(Pawn->GetActorLocation(), P)) Focus.push_back(P);
		}
	}
	// 160 m : la zone chargée par E0-1 (UpdateResidency). Le budget de relectures complètes
	// (MaxFullReadsPerUpdate) étale le coût à l'arrivée dans une zone neuve. Même sans joueur
	// (téléportation, réapparition) : l'hôte relit une dernière fois les tuiles quittées et le
	// joueur oublie son aperçu.
	Coverage->UpdateFromMask(*Mask, Focus, 160.0, Mask, IsAuthority() ? Mp::MaskRead::Team : Mp::MaskRead::Preview);
}

void UPanMapSubsystem::ReceiveCoverage(const TArray<uint8>& Payload)
{
	if (!Coverage) return;
	const std::vector<uint8_t> Data(Payload.GetData(), Payload.GetData() + Payload.Num());
	if (Coverage->Import(Data))
	{
		bReceivedFromHost = true;
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("Carte (E0-19) : paquet de couverture refusé (%d octets)"), Payload.Num());
	}
}

void UPanMapSubsystem::ExportCoverage(TArray<uint8>& Out) const
{
	std::vector<uint8_t> Data;
	if (Coverage) Coverage->ExportAll(Data);
	Out = TArray<uint8>(Data.data(), static_cast<int32>(Data.size()));
}

void UPanMapSubsystem::UpdateGlobeTexture()
{
	GlobeRevision = Coverage->Revision();
	std::vector<uint8_t> Pixels;
	Mp::RasterCoverageEquirect(*Coverage, kGlobeW, kGlobeH, Pixels);

	if (!GlobeTexture)
	{
		GlobeTexture = UTexture2D::CreateTransient(kGlobeW, kGlobeH, PF_G8, TEXT("T_PanGlobeCoverage"));
		if (!GlobeTexture) return;
		GlobeTexture->SRGB = false;
		GlobeTexture->Filter = TF_Bilinear;
		GlobeTexture->AddressX = TA_Wrap;
		GlobeTexture->AddressY = TA_Clamp;
		GlobeTexture->UpdateResource();
	}
	// Copie possédée par la commande de rendu (libérée par le rappel).
	uint8* Copy = static_cast<uint8*>(FMemory::Malloc(Pixels.size()));
	FMemory::Memcpy(Copy, Pixels.data(), Pixels.size());
	FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(0, 0, 0, 0, kGlobeW, kGlobeH);
	GlobeTexture->UpdateTextureRegions(0, 1, Region, kGlobeW, 1, Copy,
		[](uint8* Data, const FUpdateTextureRegion2D* Regions)
		{
			FMemory::Free(Data);
			delete Regions;
		});
}

void UPanMapSubsystem::GatherMarkers(const APlayerController* LocalPC, std::vector<Mp::MapMarker>& Out) const
{
	Out.clear();
	const UWorld* World = GetWorld();
	if (!World) return;

	// Coéquipiers (le joueur local est ajouté par la carte elle-même).
	if (const AGameStateBase* GS = World->GetGameState())
	{
		uint8 Color = 0;
		for (const APlayerState* PS : GS->PlayerArray)
		{
			const APawn* Pawn = PS ? PS->GetPawn() : nullptr;
			const uint8 MyColor = Color++;
			if (!Pawn || (LocalPC && Pawn == LocalPC->GetPawn())) continue;
			Mp::MapMarker M;
			M.Kind = Mp::MarkerKind::Teammate;
			if (!ToMoonFixed(Pawn->GetActorLocation(), M.Where)) continue;
			M.Id = static_cast<uint32>(PS->GetPlayerId());
			M.ColorIndex = MyColor;
			HeadingOf(Pawn, M.HeadingRad);
			M.Label = TCHAR_TO_UTF8(*PS->GetPlayerName());
			Out.push_back(MoveTemp(M));
		}
	}

	// Dépôts (trémie d'E0-3 ; dépôts avancés et QG viennent d'E0-18 par AddMarkerProvider).
	for (TActorIterator<APanDepotActor> It(const_cast<UWorld*>(World)); It; ++It)
	{
		Mp::MapMarker M;
		M.Kind = Mp::MarkerKind::Depot;
		if (!ToMoonFixed(It->GetActorLocation(), M.Where)) continue;
		M.Id = static_cast<uint32>(It->GetUniqueID());
		M.Label = "D\xC3\xA9p\xC3\xB4t";
		Out.push_back(MoveTemp(M));
	}

	// Patrimoine (E0-8) : un repère par site, au centre du site.
	for (TActorIterator<APanHeritageSiteActor> It(const_cast<UWorld*>(World)); It; ++It)
	{
		if (!It->HasCatalog()) continue;
		for (const Pan::Heritage::SiteInfo& Site : It->GetCatalog().Sites())
		{
			Mp::MapMarker M;
			M.Kind = Mp::MarkerKind::Heritage;
			M.Where = Site.Base.Center;
			M.Id = Site.Base.Site;
			M.Label = HeritageName(Site.NameKey, Site.Base.Key == "apollo11" ? std::string("Apollo 11") : Site.Base.Key);
			Out.push_back(MoveTemp(M));
		}
	}

	for (const auto& Provider : MarkerProviders)
	{
		if (Provider) Provider(Out);
	}
}
