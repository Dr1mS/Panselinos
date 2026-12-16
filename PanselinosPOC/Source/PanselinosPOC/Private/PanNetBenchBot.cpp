// Pansélinos - Banc réseau, scénario J : partie automatique de l'ère 0, de la brosse à dents à l'autolaveuse.
//
// Critère de tag de l'ère 0 (proposition, fin-ere0.md) : 3 parties à 4 instances hors écran, de la brosse
// à l'autolaveuse, entre 45 min et 1 h 30, sans plantage, avec la télémétrie.
//
// Chaque instance (A = hôte, B, C, D = clients) joue comme un joueur appliqué, sans téléportation ni
// Crédits de test :
//   - nettoie des allées parallèles dans sa bande, de l'autre côté du dépôt par rapport à la Base
//     Tranquillité ; tête d'outil en mode motif (rangs fixés au sol, débit largeur × vitesse du GDD) : le
//     regard suit le rang suivant et la marche garde la tête à mi-portée de l'outil ;
//   - réserve pleine : marche au dépôt, vide (E), puis revient où elle s'était arrêtée ;
//   - après le dépôt, l'hôte passe au mur d'équipement et achète l'achat conseillé par la visière tant
//     qu'il peut payer ; chacun équipe le meilleur outil livré ;
//   - l'hôte scanne une fois l'étage de descente d'Apollo 11 (premier Dossier Patrimoine) ;
//   - fin quand l'autolaveuse est débloquée.
// Tout ce qui est ici est Proposition (comportement de banc, pas de design).
#include "PanNetBenchSubsystem.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Cleaning/PanCleaningNet.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "CleaningTools/PanCleaningToolComponent.h"
#include "CleaningTools/PanToolHead.h"
#include "Components/CapsuleComponent.h"
#include "Contracts/PanContracts.h"
#include "Depot/PanDepotActor.h"
#include "Economy/PanEconomyAuthority.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Heritage/PanHeritageSiteActor.h"
#include "Hub/PanHubActor.h"
#include "Misc/Paths.h"
#include "MoonCharacter.h"
#include "PanDrivable.h"
#include "PanMoon.h"
#include "PanPlayerController.h"
#include "Slice/PanEra0Subsystem.h"
#include "UI/PanVisorHUD.h"
#include "UI/PanVisorModel.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogPanBot, Log, All);

namespace PanBot
{
	constexpr double kLaneLengthM = 36.0;  // longueur d'une allée
	constexpr double kStripWidthM = 40.0;  // largeur de la bande de chaque joueur
	constexpr double kWorkStartM = 45.0;   // début des bandes, depuis le dépôt, à l'opposé du module lunaire
	constexpr double kBlockGapM = 4.0;     // marge entre deux blocs d'allées
}

void UPanNetBenchSubsystem::TickBotScenario(APanPlayerController* PC, AMoonCharacter* Me, float DeltaTime)
{
	using namespace PanBot;
	UWorld* World = GetWorld();
	UPanEra0Subsystem* Era0 = UPanEra0Subsystem::Get(World);
	UPanCleaningToolComponent* Tools = Me ? Me->GetTools() : nullptr;
	APanVisorHUD* Visor = PC ? Cast<APanVisorHUD>(PC->GetHUD()) : nullptr;
	if (!Me || !PC || !Era0 || !Tools || !Georeference || Me->IsWaitingForGround()) return;
	const Pan::Economy::EconomyAuthority* Eco = Era0->GetEconomy();
	const double Now = TotalTime;
	const double Elapsed = Now - SessionStartedAt;
	const FVector Up = -Me->GetGravityDirection();
	const FVector Here = Me->GetActorLocation();
	auto Flat = [&](const FVector& V) { return FVector::VectorPlaneProject(V, Up); };

	APanDepotActor* Depot = nullptr;
	for (TActorIterator<APanDepotActor> It(World); It; ++It) { Depot = *It; break; }
	APanHeritageSiteActor* Site = nullptr;
	for (TActorIterator<APanHeritageSiteActor> It(World); It; ++It) { Site = *It; break; }
	APanHubActor* Hub = APanHubActor::Get(World);
	if (!Depot) return;

	auto Credits = [&]() { return Eco ? int64(Eco->GetWallet().Balances.Values[0]) : 0; };
	auto Certif = [&]() { return Eco ? int64(Eco->GetWallet().Balances.Values[1]) : 0; };
	auto Dossiers = [&]() { return Eco ? int64(Eco->GetWallet().Balances.Values[2]) : 0; };
	auto Report = [&](const TCHAR* What)
	{
		const APanCleaningNet* Net = APanCleaningNet::Get(World);
		UE_LOG(LogPanBot, Display, TEXT("Bot %s (%.0f s) : %s ; outil %d, réserve %lld / %lld g, équipe %.1f m², %lld CA, %lld PC, %lld DP, bloc %d, allée %d, dépôts %d, coincé %d"),
			*RoleName, Elapsed, What, int32(Tools->GetEquippedTool()), Tools->GetReserveG(), Tools->GetReserveCapacityG(),
			Net ? Net->GetTotalCleanedCm2() / 10000.0 : -1.0, Credits(), Certif(), Dossiers(), Bot.Block, Bot.Lane, SessionTrips, Bot.Stuck);
	};
	auto Shot = [&](const FString& Name)
	{
		FScreenshotRequest::RequestScreenshot(FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Measurements") / Name), true, false);
	};
	auto Face = [&](const FVector& Dir, float Pitch)
	{
		const FVector F = Flat(Dir).GetSafeNormal();
		if (F.IsNearlyZero()) return;
		Me->PanSetHeading(F);
		Me->SetBenchPitch(Pitch);  // après le cap : PanSetHeading remet le tangage à 0
	};

	// Repère de travail, fixé une fois : Away = du module lunaire vers le dépôt (on travaille de l'autre
	// côté du dépôt), Side = à droite. Bande du joueur : décalée de (rôle - 1,5) largeurs de bande.
	if (!Bot.bFrame)
	{
		FVector Lm;
		FVector Away = Flat(FPanMoon::EastAt(Georeference.Get(), Depot->GetActorLocation())).GetSafeNormal();
		if (Site && Site->GetObjectLocation(TEXT("etage_descente"), Lm))
		{
			const FVector A = Flat(Depot->GetActorLocation() - Lm);
			if (!A.IsNearlyZero()) Away = A.GetSafeNormal();
		}
		else if (Elapsed < 20.0)
		{
			return;  // les objets du patrimoine se posent quand le sol fin est chargé : on les attend un peu
		}
		Bot.Away = Away;
		Bot.Side = FVector::CrossProduct(Up, Away).GetSafeNormal();
		Bot.Origin = Depot->GetActorLocation() + Away * (kWorkStartM * 100.0) + Bot.Side * ((RoleIndex - 1.5) * kStripWidthM * 100.0);
		Bot.bFrame = true;
		Bot.State = 0;
		Bot.StateAt = Now;
		Bot.LastProgressAt = Now;
		Bot.LastProgressPos = Here;
		Tools->bFollowAim = false;  // motif automatique : le débit du GDD sans dépendre d'un geste de souris
		Report(TEXT("départ"));
	}

	// Paramètres de la tête de l'outil en main. Largeur balayée d'une allée = longueur d'un rang (SpanMm).
	const Pan::Contracts::ToolId Equipped = Pan::Contracts::ToolId(Tools->GetEquippedTool());
	const Pan::CleaningTools::ToolHeadParams HeadP = Pan::CleaningTools::DefaultHeadParams(Equipped);
	const double SpanM = FMath::Max(0.2, double(HeadP.SpanMm) * 1e-3);
	const double MinReachM = double(HeadP.MinReachMm) * 1e-3;
	const double MaxReachM = double(HeadP.MaxReachMm) * 1e-3;
	const double MidReachM = 0.5 * (MinReachM + MaxReachM);

	// Allée courante : bloc (le long de Away) et décalage dans la bande (le long de Side), aller ou retour.
	auto LaneStart = [&](FVector& OutStart, FVector& OutDir)
	{
		const FVector Base = Bot.Origin + Bot.Away * (Bot.Block * (kLaneLengthM + kBlockGapM) * 100.0)
			+ Bot.Side * ((Bot.LaneOffsetM + 0.5 * SpanM) * 100.0);
		OutDir = Bot.bBack ? -Bot.Away : Bot.Away;
		OutStart = Bot.bBack ? Base + Bot.Away * (kLaneLengthM * 100.0) : Base;
	};
	auto NextLane = [&]()
	{
		++Bot.Lane;
		Bot.LaneProgressM = 0.0;
		Bot.LaneOffsetM += SpanM;
		Bot.bBack = !Bot.bBack;
		if (Bot.LaneOffsetM + SpanM > kStripWidthM)
		{
			++Bot.Block;
			Bot.LaneOffsetM = 0.0;
			Bot.bBack = false;
		}
	};

	if ((Flat(Here - Bot.LastProgressPos)).Size() > 50.0) { Bot.LastProgressAt = Now; Bot.LastProgressPos = Here; }

	// Marche vers un point (sans nettoyer). Vrai à l'arrivée. Coincé 3 s : saut et pas de côté.
	auto WalkTo = [&](const FVector& Target, double ArriveM) -> bool
	{
		const FVector D = Flat(Target - Here);
		const double DistM = D.Size() / 100.0;
		if (DistM < ArriveM) { Me->BenchSpeedOverride = 0.f; return true; }
		Face(D, -10.f);
		// Près du but, on ralentit pour s'arrêter dans la tolérance.
		Me->BenchSpeedOverride = DistM < 3.0 ? float(FMath::Clamp(DistM * 100.0, 40.0, 200.0)) : 0.f;
		FPanInput In;
		In.Move.Y = 1.0;
		In.bBoost = DistM > 6.0;
		if (Now - Bot.LastProgressAt > 3.0)
		{
			In.bUp = true;
			In.bUpPressed = true;
			In.Move.X = (FMath::Fmod(Now, 8.0) < 4.0) ? 1.0 : -1.0;
			Bot.LastProgressAt = Now;
			Bot.LastProgressPos = Here;
			++Bot.Stuck;
			if (Bot.Stuck % 10 == 0) Report(TEXT("coincé"));
		}
		Me->PanApplyInput(In, DeltaTime);
		return false;
	};

	auto EquipBest = [&]()
	{
		if (!Visor || !Visor->GetModel()) return;
		for (int32 T = 4; T >= 1; --T)
		{
			if (int32(Tools->GetEquippedTool()) == T) return;
			if (Visor->GetModel()->CanEquip(Pan::Contracts::ToolId(T)))
			{
				Visor->BenchEquip(uint8(T));
				Report(TEXT("outil équipé"));
				return;
			}
		}
	};

	const bool bDone = Eco && Eco->IsMachineUnlocked(Pan::Contracts::MachineId::RideOnScrubber);
	if (bDone && Bot.State != 9)
	{
		PC->bBenchClean = false;
		Me->BenchSpeedOverride = 0.f;
		Report(TEXT("AUTOLAVEUSE DÉBLOQUÉE"));
		Shot(FString::Printf(TEXT("partie_fin_%s.png"), *RoleName));
		Bot.State = 9;
		Bot.StateAt = Now;
	}
	if (int32(Elapsed / 60.0) != Bot.LastMinute)
	{
		Bot.LastMinute = int32(Elapsed / 60.0);
		Report(TEXT("point minute"));
	}

	switch (Bot.State)
	{
	case 0:  // aller au point de reprise de l'allée courante
	{
		PC->bBenchClean = false;
		FVector S, Dir;
		LaneStart(S, Dir);
		if (WalkTo(S + Dir * (Bot.LaneProgressM * 100.0), 0.2))
		{
			Bot.State = 1;
			Bot.StateAt = Now;
		}
		break;
	}
	case 1:  // nettoyer l'allée
	{
		FVector S, Dir;
		LaneStart(S, Dir);
		const FVector Right = FVector::CrossProduct(Up, Dir).GetSafeNormal();
		// Tête : distance devant les pieds, le long de l'allée (0 tant qu'aucun rang n'est posé).
		const FVector Head = Tools->GetHeadWorldLocation();
		const bool bHead = !Head.Equals(Here, 1.0);
		const double AheadM = bHead ? FVector::DotProduct(Flat(Head - Here), Dir) / 100.0 : 0.0;
		// Regard : sur le rang suivant (le motif ne continue que si le point visé le suit), à mi-portée sinon.
		const double AimM = FMath::Clamp(bHead && AheadM > MinReachM ? AheadM + 0.05 : MidReachM, MinReachM + 0.05, MaxReachM - 0.05);
		FVector EyeLoc;
		FRotator EyeRot;
		Me->GetActorEyesViewPoint(EyeLoc, EyeRot);  // pas la caméra du timelapse
		const double HalfH = Me->GetCapsuleComponent() ? Me->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() : 90.0;
		const FVector AimPt = Here - Up * HalfH + Dir * (AimM * 100.0);
		const FVector ToAim = (AimPt - EyeLoc).GetSafeNormal();
		Face(Dir, float(FMath::RadiansToDegrees(FMath::Asin(FMath::Clamp(FVector::DotProduct(ToAim, Up), -1.0, 1.0)))));
		PC->bBenchClean = true;
		// Marche réglée sur la tête : on la garde à mi-portée ; on recolle l'axe de l'allée par le côté.
		const double WalkMs = bHead ? FMath::Clamp((AheadM - MidReachM) * 1.5, 0.0, 4.0) : 0.0;
		const double LateralM = FVector::DotProduct(Flat(Here - S), Right) / 100.0;
		FPanInput In;
		In.Move.Y = WalkMs > 0.01 ? 1.0 : 0.0;
		In.Move.X = FMath::Clamp(-LateralM * 2.0, -0.5, 0.5);
		Me->BenchSpeedOverride = float(FMath::Max(5.0, WalkMs * 100.0));
		Me->PanApplyInput(In, DeltaTime);
		Bot.LastProgressAt = Now;  // le nettoyage avance lentement : pas de détection de blocage ici
		Bot.LaneProgressM = FMath::Max(Bot.LaneProgressM, FVector::DotProduct(Flat(Here - S), Dir) / 100.0);
		if (Bot.LaneProgressM >= kLaneLengthM)
		{
			NextLane();
			Bot.State = 0;
			Bot.StateAt = Now;
		}
		if (Tools->GetReserveCapacityG() > 0 && Tools->GetReserveG() >= Tools->GetReserveCapacityG())
		{
			PC->bBenchClean = false;
			Me->BenchSpeedOverride = 0.f;
			Bot.State = 2;
			Bot.StateAt = Now;
		}
		// Rien n'avance depuis 60 s (tête jamais posée, sol déjà propre…) : allée suivante.
		if (Bot.State == 1 && Now - Bot.StateAt > 60.0 && Bot.LaneProgressM < 0.5)
		{
			Report(TEXT("allée sans avancée, suivante"));
			NextLane();
			Bot.State = 0;
			Bot.StateAt = Now;
		}
		break;
	}
	case 2:  // au dépôt
		PC->bBenchClean = false;
		if (Depot->IsInReach(Here) || WalkTo(Depot->GetActorLocation(), 1.5))
		{
			Me->BenchSpeedOverride = 0.f;
			Face(Depot->GetActorLocation() - Here, -10.f);
			const bool bOk = Tools->Interact();
			if (bOk) ++SessionTrips;
			Report(bOk ? TEXT("dépôt vidé") : TEXT("dépôt HORS DE PORTÉE"));
			if (bOk || Now - Bot.StateAt > 60.0)
			{
				Bot.State = 3;
				Bot.StateAt = Now;
				Bot.Buys = 0;
				Bot.Sub = 0;
			}
		}
		break;
	case 3:  // l'hôte va au mur d'équipement (capsule de l'équipe, au hub)
		if (!bIsA || !Hub || !Visor)
		{
			Bot.State = 6;
			Bot.StateAt = Now;
			break;
		}
		if (WalkTo(Hub->HubToUnreal(-5.0, 2.5, 0.0), 0.6) || Now - Bot.StateAt > 120.0)
		{
			Bot.State = 4;
			Bot.StateAt = Now;
			Bot.Sub = 0;
		}
		break;
	case 4:  // E au mur, « Acheter », on referme ; on recommence tant qu'un achat passe
	{
		const double T = Now - Bot.StateAt;
		Me->BenchSpeedOverride = 0.f;
		Face(Hub->HubToUnreal(-8.0, 6.0, 0.0) - Here, -5.f);
		if (T > 1.0 && Bot.Sub == 0)
		{
			Bot.CreditsBefore = Credits();
			Bot.Sub = Visor->OpenWall() ? 1 : 3;
			if (Bot.Sub == 3) Report(TEXT("mur d'équipement HORS DE PORTÉE"));
		}
		else if (T > 2.0 && Bot.Sub == 1)
		{
			Visor->BenchBuy();
			Bot.Sub = 2;
		}
		else if (T > 3.5 && Bot.Sub == 2)
		{
			if (Visor->GetModel() && Visor->GetModel()->IsMatrixOpen()) Visor->ToggleMatrix();
			Bot.Sub = 4;
		}
		else if (T > 4.0 && (Bot.Sub == 3 || Bot.Sub == 4))
		{
			const bool bBought = Bot.Sub == 4 && Credits() < Bot.CreditsBefore;
			if (bBought)
			{
				++Bot.Buys;
				Report(TEXT("achat au mur"));
			}
			Bot.Sub = 0;
			Bot.StateAt = Now;
			if (!bBought || Bot.Buys >= 8)
			{
				Bot.State = (Dossiers() == 0 && !Bot.bScanTried && Site) ? 5 : 6;
				Bot.StateAt = Now;
			}
		}
		break;
	}
	case 5:  // scan de l'étage de descente (premier Dossier Patrimoine), depuis 20 m, en marchant
	{
		FVector Lm;
		if (!Site || !Site->GetObjectLocation(TEXT("etage_descente"), Lm) || Now - Bot.StateAt > 240.0)
		{
			Bot.bScanTried = true;
			Bot.State = 6;
			Bot.StateAt = Now;
			break;
		}
		// L'objet est posé à la hauteur LOLA : distance horizontale, visée à hauteur d'yeux au-dessus de lui.
		const FVector Stand = Lm + Flat(Here - Lm).GetSafeNormal() * 2000.0;
		if (Bot.Sub == 0 && !WalkTo(Stand, 2.0)) break;
		Me->BenchSpeedOverride = 0.f;
		FVector EyeLoc;
		FRotator EyeRot;
		Me->GetActorEyesViewPoint(EyeLoc, EyeRot);  // pas la caméra du timelapse
		Face(Lm - EyeLoc, -2.f);
		if (Bot.Sub == 0)
		{
			Bot.Sub = 1;
			Bot.SubAt = Now;
		}
		else if (Now - Bot.SubAt > 1.5)
		{
			const bool bAimed = PC->TryScanHeritage();
			Bot.bScanTried = true;
			Bot.Sub = 0;
			Report(bAimed ? TEXT("scan d'Apollo 11") : TEXT("scan : AUCUN OBJET VISÉ"));
			Shot(TEXT("partie_scan.png"));
			Bot.State = 6;
			Bot.StateAt = Now;
		}
		break;
	}
	case 6:  // meilleur outil livré, puis retour à l'allée
		EquipBest();
		Bot.State = 0;
		Bot.StateAt = Now;
		break;
	case 9:  // fin
		if (Now - Bot.StateAt > 5.0) Finish(TEXT("partie terminée : autolaveuse débloquée"));
		break;
	}
	// Timelapse (hôte, -PanBotTimelapse=<s>) : toutes les N s, une caméra posée derrière le dépôt, 35 m de
	// haut, regarde le chantier ; une image, puis retour à la vue du joueur. Le geste ne dépend pas de la
	// caméra (regard pris sur les yeux du personnage).
	if (bIsA && Bot.bFrame)
	{
		if (Bot.TimelapseS < 0.0)
		{
			Bot.TimelapseS = 0.0;
			FParse::Value(FCommandLine::Get(), TEXT("PanBotTimelapse="), Bot.TimelapseS);
		}
		if (Bot.TimelapseS > 0.0)
		{
			if (Bot.TlPhase == 0 && Now - Bot.TlAt >= Bot.TimelapseS)
			{
				if (!HubCamera.IsValid())
				{
					FActorSpawnParameters P;
					P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
					HubCamera = World->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), FTransform::Identity, P);
					if (HubCamera.IsValid()) HubCamera->GetCameraComponent()->bConstrainAspectRatio = false;
				}
				if (HubCamera.IsValid())
				{
					const FVector Target = Depot->GetActorLocation() + Bot.Away * ((kWorkStartM + 18.0 + Bot.Block * (kLaneLengthM + kBlockGapM)) * 100.0);
					const FVector From = Depot->GetActorLocation() - Bot.Away * 2500.0 + Up * 3500.0;
					HubCamera->SetActorLocationAndRotation(From, FRotationMatrix::MakeFromXZ((Target - From).GetSafeNormal(), Up).Rotator());
					HubCamera->GetCameraComponent()->SetFieldOfView(75.f);
					PC->SetViewTarget(HubCamera.Get());
					Bot.TlPhase = 1;
					Bot.TlAt = Now;
				}
			}
			else if (Bot.TlPhase == 1 && Now - Bot.TlAt > 0.3)
			{
				Shot(FString::Printf(TEXT("timelapse/tl_%05d.png"), Bot.TlFrame++));
				Bot.TlPhase = 2;
			}
			else if (Bot.TlPhase == 2 && Now - Bot.TlAt > 0.8)
			{
				PC->SetViewTarget(Me);
				Bot.TlPhase = 0;
			}
		}
	}
	// Outil livré en cours de route (capsule au QG) : on regarde toutes les 30 s.
	if (Bot.State == 1 && int32(Elapsed / 30.0) != Bot.LastEquipCheck)
	{
		Bot.LastEquipCheck = int32(Elapsed / 30.0);
		EquipBest();
	}
}
