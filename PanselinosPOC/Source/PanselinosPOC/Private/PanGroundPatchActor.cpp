#include "PanGroundPatchActor.h"

#include "Async/ParallelFor.h"
#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Kismet/KismetMaterialLibrary.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialParameterCollection.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "PanDem.h"
#include "Heritage/PanHeritageCatalog.h"
#include "Heritage/PanHeritageGround.h"
#include "PanMoon.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanPatch, Log, All);

namespace
{
	constexpr double MoonRadiusM = 1737400.0;

	/** Grille de hauteurs brutes autour du centre, interpolée en bicubique (Catmull-Rom). */
	struct FRawGrid
	{
		double Lat0 = 0.0, Lon0 = 0.0; // centre, degrés
		double StepM = 8.0;
		int32 N = 0;                    // côtés
		TArray<double> H;               // N*N, ligne = nord, colonne = est

		double At(int32 I, int32 J) const
		{
			I = FMath::Clamp(I, 0, N - 1);
			J = FMath::Clamp(J, 0, N - 1);
			return H[J * N + I];
		}

		static double Cubic(double P0, double P1, double P2, double P3, double T)
		{
			return P1 + 0.5 * T * (P2 - P0 + T * (2.0 * P0 - 5.0 * P1 + 4.0 * P2 - P3 + T * (3.0 * (P1 - P2) + P3 - P0)));
		}

		double Sample(double LatDeg, double LonDeg) const
		{
			const double DegToM = PI / 180.0 * MoonRadiusM;
			const double E = (LonDeg - Lon0) * DegToM * FMath::Cos(FMath::DegreesToRadians(Lat0));
			const double No = (LatDeg - Lat0) * DegToM;
			const double X = E / StepM + (N - 1) * 0.5;
			const double Y = No / StepM + (N - 1) * 0.5;
			const int32 I = FMath::FloorToInt32(X), J = FMath::FloorToInt32(Y);
			const double Tx = X - I, Ty = Y - J;
			double Rows[4];
			for (int32 K = 0; K < 4; ++K)
			{
				Rows[K] = Cubic(At(I - 1, J - 1 + K), At(I, J - 1 + K), At(I + 1, J - 1 + K), At(I + 2, J - 1 + K), Tx);
			}
			return Cubic(Rows[0], Rows[1], Rows[2], Rows[3], Ty);
		}
	};
}

APanGroundPatchActor::APanGroundPatchActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	RootComponent = Root;

	for (int32 K = 0; K < 2; ++K)
	{
		UProceduralMeshComponent* Mesh = CreateDefaultSubobject<UProceduralMeshComponent>(*FString::Printf(TEXT("Patch%d"), K));
		Mesh->SetupAttachment(Root);
		Mesh->SetUsingAbsoluteLocation(true);
		Mesh->SetUsingAbsoluteRotation(true);
		// Cuisson asynchrone (118 ms en synchrone) : l'ancien patch reste en place, collision comprise,
		// jusqu'à ce que celle du nouveau soit prête (voir FinishSwap).
		Mesh->bUseAsyncCooking = true;
		Mesh->SetCollisionObjectType(ECC_WorldStatic);
		Mesh->SetCollisionResponseToAllChannels(ECR_Block);
		Mesh->SetCastShadow(true);
		Meshes.Add(Mesh);
	}

	Rocks = CreateDefaultSubobject<UHierarchicalInstancedStaticMeshComponent>(TEXT("Rocks"));
	Rocks->SetupAttachment(Root);
	Rocks->SetUsingAbsoluteLocation(true);
	Rocks->SetUsingAbsoluteRotation(true);
	Rocks->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);
	static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	Rocks->SetStaticMesh(Sphere.Object);
}

void APanGroundPatchActor::EndPlay(const EEndPlayReason::Type Reason)
{
	if (bBuilding)
	{
		Task.Wait();
	}
	SetCesiumSuppressed(false);
	Super::EndPlay(Reason);
}

FVector APanGroundPatchActor::EcefToUnreal(const double P[3]) const
{
	return Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector(P[0], P[1], P[2]));
}

void APanGroundPatchActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	UWorld* World = GetWorld();
	if (!Georeference)
	{
		Georeference = FPanMoon::Find(World);
		for (TActorIterator<ACesium3DTileset> It(World); It; ++It) { Tileset = *It; break; }
		Material = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Regolith/M_Regolith.M_Regolith"));
		MoonParameters = LoadObject<UMaterialParameterCollection>(nullptr, TEXT("/Game/Regolith/MPC_Lune.MPC_Lune"));
		if (!Georeference || !Tileset)
		{
			return;
		}
		// Les rochers n'ont ni imagerie Cesium ni couleur de sommet : ni teinte Cesium, ni enfoncement.
		if (Material)
		{
			UMaterialInstanceDynamic* RockMaterial = UMaterialInstanceDynamic::Create(Material, this);
			RockMaterial->SetScalarParameterValue(TEXT("CesiumMask"), 0.f);
			RockMaterial->SetScalarParameterValue(TEXT("PatchSink"), 0.f);
			Rocks->SetMaterial(0, RockMaterial);
		}
		// Diagnostic : -PanHideCesium cache le terrain Cesium pour voir le patch seul.
		if (FParse::Param(FCommandLine::Get(), TEXT("PanHideCesium")))
		{
			Tileset->SetActorHiddenInGame(true);
		}
	}

	// Résultat prêt ?
	if (bBuilding && Task.IsCompleted())
	{
		bBuilding = false;
		TSharedPtr<FPending> Pending = Task.GetResult();
		if (Pending && Pending->Result.valid)
		{
			ApplyResult(*Pending);
		}
		else if (Pending)
		{
			UE_LOG(LogPanPatch, Warning, TEXT("Patch invalide : %hs"), Pending->Result.error.c_str());
		}
	}

	// Échange de patch : dès que la collision du nouveau est cuite (2 s au plus).
	if (PendingMesh >= 0)
	{
		PendingTime += DeltaSeconds;
		const FBodyInstance* Body = Meshes[PendingMesh]->GetBodyInstance();
		if ((PendingTime > 0.1 && Body && Body->IsValidBodyInstance()) || PendingTime > 2.0)
		{
			FinishSwap();
		}
	}

	// On suit la caméra (et non le pion) : c'est elle qui décide quelles tuiles Cesium sont fines.
	APlayerController* PC = World->GetFirstPlayerController();
	if (!PC || !PC->PlayerCameraManager)
	{
		return;
	}
	const FVector Location = PC->PlayerCameraManager->GetCameraLocation();
	const double Altitude = FPanMoon::UnrealToLlh(Georeference, Location).Z;
	if (bHasPatch)
	{
		LastGroundM = FPanMoon::UnrealToLlh(Georeference, PatchCenter).Z;
		bKnowGround = true;
	}
	const double PatchGround = bKnowGround ? LastGroundM : Altitude;
	const bool bWanted = Altitude - PatchGround < MaxAltitudeM;

	if (!bWanted)
	{
		if (bHasPatch)
		{
			for (UProceduralMeshComponent* Mesh : Meshes) { Mesh->ClearAllMeshSections(); }
			Rocks->ClearInstances();
			bHasPatch = false;
			SetCesiumSuppressed(false);
		}
	}
	else if (!bBuilding)
	{
		const FVector Up = FPanMoon::UpAt(Georeference, Location);
		const FVector Offset = Location - PatchCenter;
		const double HorizontalM = (Offset - Up * FVector::DotProduct(Offset, Up)).Length() / 100.0;
		// Les tuiles grossières mentent de plusieurs centaines de mètres sur la hauteur : on attend que
		// le terrain autour du joueur soit chargé (stable 1 s la première fois).
		LoadStableTime = Tileset->GetLoadProgress() >= 99.99f ? LoadStableTime + DeltaSeconds : 0.0;
		const bool bTerrainReady = bHasPatch ? Tileset->GetLoadProgress() >= 95.f : LoadStableTime > 1.0;
		if ((!bHasPatch || HorizontalM > RebuildDistanceM) && bTerrainReady && PendingMesh < 0)
		{
			StartBuild(Location);
		}
	}

	// Les nouvelles tuiles Cesium arrivent sans cesse : on réapplique le masquage régulièrement.
	SuppressRefreshTimer += DeltaSeconds;
	if (bCesiumSuppressed && SuppressRefreshTimer > 0.5)
	{
		SuppressRefreshTimer = 0.0;
		SetCesiumSuppressed(true);
	}
	UpdateMaterialParameters();
}

namespace
{
	/** Réglages du sol, avec les disques d'exclusion des objets patrimoniaux (lot E0-8,
	 *  façon B) : aucun cratère ni bloc procédural sous un objet. Même liste sur chaque PC. */
	const PanGround::PanGroundParams& GroundParams()
	{
		static const PanGround::PanGroundParams Params = []
		{
			PanGround::PanGroundParams P;
			for (const Pan::Heritage::ExclusionDisc& D : Pan::Heritage::MakeExclusionDiscs(Pan::Heritage::HeritageCatalog::LoadBuiltIn()))
			{
				PanGround::PanExclusionDisc E;
				E.dir[0] = D.Dir[0];
				E.dir[1] = D.Dir[1];
				E.dir[2] = D.Dir[2];
				E.radiusM = D.RadiusM;
				P.exclusions.push_back(E);
			}
			return P;
		}();
		return Params;
	}
}

void APanGroundPatchActor::StartBuild(const FVector& PawnLocation)
{
	const double T0 = FPlatformTime::Seconds();
	const FVector Llh = FPanMoon::UnrealToLlh(Georeference, PawnLocation);

	// Hauteur brute : grille de 8 m sur 640 m, lue sur les tuiles Cesium (requête par type d'objet :
	// fonctionne même quand leurs réponses de collision sont coupées) en ignorant nos propres maillages.
	TSharedPtr<FRawGrid> Grid = MakeShared<FRawGrid>();
	Grid->Lat0 = Llh.Y;
	Grid->Lon0 = Llh.X;
	Grid->StepM = 8.0;
	Grid->N = 81;
	Grid->H.SetNumZeroed(Grid->N * Grid->N);
	const double DegToM = PI / 180.0 * MoonRadiusM;
	FCollisionObjectQueryParams Objects(ECC_WorldStatic);
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PanPatchRaw), false, this);
	for (const TObjectPtr<UProceduralMeshComponent>& Mesh : Meshes) { Query.AddIgnoredComponent(Mesh.Get()); }
	Query.AddIgnoredComponent(Rocks.Get());
	int32 Missing = 0;
	for (int32 J = 0; J < Grid->N; ++J)
	{
		for (int32 I = 0; I < Grid->N; ++I)
		{
			const double E = (I - (Grid->N - 1) * 0.5) * Grid->StepM;
			const double No = (J - (Grid->N - 1) * 0.5) * Grid->StepM;
			const double Lat = Grid->Lat0 + No / DegToM;
			const double Lon = Grid->Lon0 + E / (DegToM * FMath::Cos(FMath::DegreesToRadians(Grid->Lat0)));
			FHitResult Hit;
			const FVector A = FPanMoon::LlhToUnreal(Georeference, Lat, Lon, Llh.Z + 3000.0);
			const FVector B = FPanMoon::LlhToUnreal(Georeference, Lat, Lon, Llh.Z - 6000.0);
			double H = Llh.Z;
			if (GetWorld()->LineTraceSingleByObjectType(Hit, A, B, Objects, Query))
			{
				H = FPanMoon::UnrealToLlh(Georeference, Hit.ImpactPoint).Z;
				if (I == Grid->N / 2 && J == Grid->N / 2)
				{
					UE_LOG(LogPanPatch, Display, TEXT("Diag trace centre : touché %s / %s à %.2f m (pion à %.2f m)"),
						*GetNameSafe(Hit.GetActor()), *GetNameSafe(Hit.GetComponent()), H, Llh.Z);
				}
			}
			else
			{
				++Missing;
			}
			Grid->H[J * Grid->N + I] = H;
		}
	}
	if (Missing > Grid->N * Grid->N / 4)
	{
		// Terrain pas encore chargé : on réessaiera à la prochaine frame.
		return;
	}
	const double SampleMs = (FPlatformTime::Seconds() - T0) * 1000.0;

	// MNT NAC : même relief brut pour tous les joueurs. Il est décalé d'une constante pour rester au
	// niveau du terrain Cesium (Cesium Moon est ~2,5 km plus haut que LOLA/NAC, cf. critère T1).
	if (!bDemTried)
	{
		bDemTried = true;
		Dem = FPanDem::Load(FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("../data/dem/apollo11/nac_apollo11")));
	}
	double DemOffset = 0.0;
	bool bUseDem = false;
	if (Dem && Dem->Covers(Llh.Y, Llh.X, 300.0))
	{
		TArray<double> Diffs;
		for (int32 J = 0; J < Grid->N; J += 4)
		{
			for (int32 I = 0; I < Grid->N; I += 4)
			{
				const double E = (I - (Grid->N - 1) * 0.5) * Grid->StepM;
				const double No = (J - (Grid->N - 1) * 0.5) * Grid->StepM;
				const double D = Dem->HeightAt(Grid->Lat0 + No / DegToM, Grid->Lon0 + E / (DegToM * FMath::Cos(FMath::DegreesToRadians(Grid->Lat0))));
				if (!FMath::IsNaN(D))
				{
					Diffs.Add(Grid->H[J * Grid->N + I] - D);
				}
			}
		}
		if (Diffs.Num() > 50)
		{
			Diffs.Sort();
			DemOffset = FMath::RoundToDouble(Diffs[Diffs.Num() / 2] * 2.0) / 2.0;
			bUseDem = true;
		}
	}
	TSharedPtr<const FPanDem> DemForTask = bUseDem ? Dem : nullptr;

	PanGround::PanPatchRequest Request;
	Request.latDeg = Llh.Y;
	Request.lonDeg = Llh.X;
	Request.seed = static_cast<uint64_t>(Seed);
	const FVector Center = PawnLocation;

	bBuilding = true;
	Task = UE::Tasks::Launch(UE_SOURCE_LOCATION, [Grid, Request, Center, SampleMs, DemForTask, DemOffset]() -> TSharedPtr<FPending>
	{
		TSharedPtr<FPending> Pending = MakeShared<FPending>();
		Pending->StartTime = FPlatformTime::Seconds();
		Pending->CenterUnreal = Center;
		Pending->SampleMs = SampleMs;
		Pending->RawAtCenterM = Grid->Sample(Request.latDeg, Request.lonDeg);
		Pending->DemOffsetM = DemOffset;
		Pending->bUsedDem = DemForTask.IsValid();
		PanGround::PanHeightSampler Sampler = [Grid, DemForTask, DemOffset](double LatDeg, double LonDeg)
		{
			if (DemForTask)
			{
				const double H = DemForTask->HeightAt(LatDeg, LonDeg);
				if (!FMath::IsNaN(H))
				{
					return H + DemOffset;
				}
			}
			return Grid->Sample(LatDeg, LonDeg);
		};
		PanGround::PanParallelFor UEParallelFor = [](int Num, const std::function<void(int)>& Body)
		{
			ParallelFor(Num, [&Body](int32 Index) { Body(Index); });
		};
		Pending->Result = PanGround::BuildGroundPatch(Request, Sampler, GroundParams(), UEParallelFor);
		return Pending;
	});
}

void APanGroundPatchActor::ApplyResult(FPending& Pending)
{
	const double T0 = FPlatformTime::Seconds();
	const PanGround::PanPatchResult& R = Pending.Result;
	const PanGround::PanPatchFrame& F = R.frame;

	// Repère du patch en Unreal : origine, et vecteurs est/nord/haut d'un mètre exprimés en cm Unreal.
	const FVector O = EcefToUnreal(F.origin);
	auto Axis = [&](const double D[3])
	{
		const double P[3] = { F.origin[0] + D[0], F.origin[1] + D[1], F.origin[2] + D[2] };
		return EcefToUnreal(P) - O;
	};
	const FVector E = Axis(F.east), N = Axis(F.north), U = Axis(F.up);

	auto BuildSection = [&](double StepM, TArray<FVector>& V, TArray<int32>& T, TArray<FVector>* Normals)
	{
		const int32 Stride = FMath::Max(1, FMath::RoundToInt32(StepM / F.stepM));
		const int32 M = (R.n - 1) / Stride + 1;
		V.SetNumUninitialized(M * M);
		if (Normals) { Normals->SetNumUninitialized(M * M); }
		const double Half = R.n / 2;
		for (int32 J = 0; J < M; ++J)
		{
			for (int32 I = 0; I < M; ++I)
			{
				const int32 Si = I * Stride, Sj = J * Stride;
				const int32 K = Sj * R.n + Si;
				const double X = (Si - Half) * F.stepM, Y = (Sj - Half) * F.stepM, Z = R.heightsM[K];
				V[J * M + I] = E * X + N * Y + U * Z; // relatif à O
				if (Normals)
				{
					const float* Nn = &R.normals[K * 3];
					(*Normals)[J * M + I] = (E * Nn[0] + N * Nn[1] + U * Nn[2]).GetSafeNormal();
				}
			}
		}
		T.Reset((M - 1) * (M - 1) * 6);
		for (int32 J = 0; J < M - 1; ++J)
		{
			for (int32 I = 0; I < M - 1; ++I)
			{
				const int32 A = J * M + I, B = A + 1, C = A + M, D = C + 1;
				// Est = X, nord = Y : ordre direct vu d'en haut (Unreal est gaucher, Cesium gère le passage).
				T.Add(A); T.Add(C); T.Add(B);
				T.Add(B); T.Add(C); T.Add(D);
			}
		}
	};

	UProceduralMeshComponent* Mesh = Meshes[1 - ActiveMesh];
	Mesh->ClearAllMeshSections();
	Mesh->SetWorldLocationAndRotation(O, FRotator::ZeroRotator);

	TArray<FVector> V, Nrm;
	TArray<int32> T;
	BuildSection(RenderStepM, V, T, &Nrm);
	// Vérifie l'orientation des triangles : la normale géométrique doit pointer vers le haut.
	if (T.Num() >= 3)
	{
		const FVector G = FVector::CrossProduct(V[T[1]] - V[T[0]], V[T[2]] - V[T[0]]);
		if (FVector::DotProduct(G, U) > 0.0) // face avant Unreal = sens horaire vu de dessus
		{
			for (int32 K = 0; K < T.Num(); K += 3) { Swap(T[K + 1], T[K + 2]); }
		}
	}
	// Couleur de sommet alpha = 0 : le matériau n'enfonce pas le patch (il enfonce Cesium, alpha = 1).
	TArray<FLinearColor> Colors;
	Colors.Init(FLinearColor(0.f, 0.f, 0.f, 0.f), V.Num());
	Mesh->CreateMeshSection_LinearColor(0, V, T, Nrm, TArray<FVector2D>(), Colors, TArray<FProcMeshTangent>(), false);
	Mesh->SetMaterial(0, Material);

	TArray<FVector> Vc;
	TArray<int32> Tc;
	BuildSection(CollisionStepM, Vc, Tc, nullptr);
	if (Tc.Num() >= 3)
	{
		const FVector G = FVector::CrossProduct(Vc[Tc[1]] - Vc[Tc[0]], Vc[Tc[2]] - Vc[Tc[0]]);
		if (FVector::DotProduct(G, U) > 0.0) // face avant Unreal = sens horaire vu de dessus
		{
			for (int32 K = 0; K < Tc.Num(); K += 3) { Swap(Tc[K + 1], Tc[K + 2]); }
		}
	}
	Mesh->CreateMeshSection_LinearColor(1, Vc, Tc, TArray<FVector>(), TArray<FVector2D>(), TArray<FLinearColor>(), TArray<FProcMeshTangent>(), true);
	Mesh->SetMeshSectionVisible(1, false);
	// Nouveau patch caché tant que sa collision cuit : l'échange se fait dans FinishSwap.
	Mesh->SetMeshSectionVisible(0, false);
	PendingMesh = 1 - ActiveMesh;
	PendingTime = 0.0;

	// Blocs : sphères aplaties posées sur le sol du patch.
	Rocks->ClearInstances();
	Rocks->SetWorldLocationAndRotation(O, FRotator::ZeroRotator);
	TArray<FTransform> Instances;
	Instances.Reserve(R.rocks.size());
	for (const PanGround::Rock& Rk : R.rocks)
	{
		const double Rm = Rk.radiusM;
		const FVector P = E * Rk.pos.x + N * Rk.pos.y + U * (Rk.pos.z + Rm * 0.25);
		const double Yaw = static_cast<double>(Rk.seed % 360);
		const double Squash = 0.45 + 0.3 * static_cast<double>((Rk.seed >> 9) % 100) / 100.0;
		const FQuat Q = FRotationMatrix::MakeFromXZ(E.RotateAngleAxis(Yaw, U.GetSafeNormal()), U.GetSafeNormal()).ToQuat();
		Instances.Add(FTransform(Q, P, FVector(Rm * 2.0, Rm * 1.6, Rm * 2.0 * Squash) * 1.0)); // sphère de base : 100 cm de diamètre
	}
	Rocks->AddInstances(Instances, false);

	PendingCenter = O + V[V.Num() / 2];

	const double MeshMs = (FPlatformTime::Seconds() - T0) * 1000.0;
	{
		const FVector Mid = O + V[V.Num() / 2];
		UE_LOG(LogPanPatch, Display, TEXT("Diag patch : ref ancre %.2f m, brut au centre %.2f m, hauteur Cesium du sommet central %.2f m ; origine %s, sommet central %s, centre demandé %s, écart %.1f m, |E| %.2f |N| %.2f |U| %.2f, n=%d, %d sommets, %d triangles, matériau %s"),
			F.anchorRefHeightM, Pending.RawAtCenterM, FPanMoon::UnrealToLlh(Georeference, Mid).Z,
			*O.ToString(), *Mid.ToString(), *Pending.CenterUnreal.ToString(), (Mid - Pending.CenterUnreal).Length() / 100.0,
			E.Length(), N.Length(), U.Length(), R.n, V.Num(), T.Num() / 3, Material ? *Material->GetName() : TEXT("aucun"));
	}
	LastBuildMs = R.stats.totalMs;
	UE_LOG(LogPanPatch, Display, TEXT("Patch (%s) : lecture Cesium %.1f ms, génération %.1f ms (fond), maillage %.1f ms, %d cratères, %d blocs, hash %016llx"),
		Pending.bUsedDem ? *FString::Printf(TEXT("MNT NAC, décalage %.1f m"), Pending.DemOffsetM) : TEXT("tuiles Cesium"),
		Pending.SampleMs, R.stats.totalMs, MeshMs, (int32)R.craters.size(), (int32)R.rocks.size(), (unsigned long long)R.hash);
}

void APanGroundPatchActor::FinishSwap()
{
	UProceduralMeshComponent* NewMesh = Meshes[PendingMesh];
	NewMesh->SetMeshSectionVisible(0, true);
	Meshes[1 - PendingMesh]->ClearAllMeshSections();
	ActiveMesh = PendingMesh;
	PendingMesh = -1;

	// Centre au sol du patch (et non la caméra) : sert à l'enfoncement de Cesium dans le matériau.
	PatchCenter = PendingCenter;
	bHasPatch = true;
	SetCesiumSuppressed(true);

	// Les pions pilotés ici qui se retrouvent sous la surface du nouveau patch (ils tenaient sur Cesium,
	// jusqu'à quelques mètres plus bas) sont remontés dessus : Cesium ne les porte plus.
	for (TActorIterator<APawn> It(GetWorld()); It; ++It)
	{
		APawn* Pawn = *It;
		if (!Pawn->IsLocallyControlled() || (Pawn->GetActorLocation() - PatchCenter).Length() > 30000.0)
		{
			continue;
		}
		const FVector Up = FPanMoon::UpAt(Georeference, Pawn->GetActorLocation());
		const double HalfHeight = Pawn->GetSimpleCollisionHalfHeight();
		const FVector Feet = Pawn->GetActorLocation() - Up * HalfHeight;
		FHitResult Hit;
		FCollisionQueryParams Query(SCENE_QUERY_STAT(PanPatchLift), true);
		if (NewMesh->LineTraceComponent(Hit, Feet + Up * 5000.0, Feet - Up * 5000.0, Query))
		{
			const double Below = FVector::DotProduct(Hit.ImpactPoint - Feet, Up);
			if (Below > 2.0)
			{
				if (ACharacter* Character = Cast<ACharacter>(Pawn))
				{
					// Mouvement en attente envoyé d'abord, sinon sa fusion annule le déplacement.
					Character->GetCharacterMovement()->FlushServerMoves();
				}
				Pawn->SetActorLocation(Hit.ImpactPoint + Up * (HalfHeight + 2.0), false, nullptr, ETeleportType::TeleportPhysics);
				UE_LOG(LogPanPatch, Display, TEXT("%s remonté de %.2f m sur le patch"), *Pawn->GetName(), Below / 100.0);
			}
		}
	}

}

void APanGroundPatchActor::SetCesiumSuppressed(bool bSuppressed)
{
	bCesiumSuppressed = bSuppressed;
	if (!Tileset)
	{
		return;
	}
	// Sous le patch, seules ses collisions comptent : les tuiles Cesium n'arrêtent plus les pions,
	// les véhicules ni les traces de visibilité (elles restent trouvables par type d'objet).
	const ECollisionResponse Response = bSuppressed ? ECR_Ignore : ECR_Block;
	// Cesium recopie à chaque image les réponses de collision du tileset (BodyInstance) sur toutes ses
	// tuiles affichées : c'est donc là qu'il faut les changer, sinon le réglage par tuile est écrasé et
	// les pions marchent sur Cesium, sous le patch (1,4 m mesuré à Apollo 11).
	for (const ECollisionChannel Channel : { ECC_Pawn, ECC_Visibility, ECC_Camera, ECC_PhysicsBody, ECC_Vehicle })
	{
		Tileset->BodyInstance.SetResponseToChannel(Channel, Response);
	}
	TArray<UPrimitiveComponent*> Components;
	Tileset->GetComponents<UPrimitiveComponent>(Components);
	for (UPrimitiveComponent* C : Components)
	{
		if (C->GetCollisionResponseToChannel(ECC_Pawn) != Response)
		{
			C->SetCollisionResponseToChannel(ECC_Pawn, Response);
			C->SetCollisionResponseToChannel(ECC_Visibility, Response);
			C->SetCollisionResponseToChannel(ECC_Camera, Response);
			C->SetCollisionResponseToChannel(ECC_PhysicsBody, Response);
			C->SetCollisionResponseToChannel(ECC_Vehicle, Response);
		}
	}
}

void APanGroundPatchActor::UpdateMaterialParameters()
{
	if (!MoonParameters)
	{
		return;
	}
	const FVector Center = FPanMoon::Center(Georeference);
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("PatchCenter"),
		FLinearColor(PatchCenter.X, PatchCenter.Y, PatchCenter.Z, 0.f));
	UKismetMaterialLibrary::SetVectorParameterValue(this, MoonParameters, TEXT("MoonCenter"),
		FLinearColor(Center.X, Center.Y, Center.Z, 0.f));
	UKismetMaterialLibrary::SetScalarParameterValue(this, MoonParameters, TEXT("PatchActive"), bHasPatch ? 1.f : 0.f);
}
