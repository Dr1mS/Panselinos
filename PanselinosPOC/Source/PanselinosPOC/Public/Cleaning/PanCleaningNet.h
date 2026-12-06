// Pansélinos - PROVISOIRE (fil POC, 2026-12-05) : premier geste de nettoyage en coop.
// Chemin d'un passage (contrats E0-0, PanCleaning.h) : le client découpe le geste en CleanStroke,
// l'envoie à l'hôte (APanPlayerController::ServerCleanStroke) ; l'hôte l'applique avec les limites
// du joueur, puis diffuse le passage accepté (ReplicatedStroke) que chaque client rejoue dans le
// même ordre. L'état est celui du lot E0-1 (Pan::Cleanliness::CleanlinessAuthority) ; les lots
// E0-3 / E0-10 remplaceront le reste de cette colle (réserve, contrôles, arrivée d'un joueur).
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include <vector>

#include "PanCleaningNet.generated.h"

namespace Pan::Cleanliness { class CleanlinessAuthority; }
namespace Pan::GroundDetail { class FootprintStore; class StepTracker; }
class UDecalComponent;
class UMaterialInterface;
namespace Pan::Contracts { struct CleanStroke; class ICleanAuthority; struct TxRequest; }
class UTexture2D;

/** Passage d'outil sur le réseau (CleanStroke + limites + ordre de l'hôte). */
USTRUCT()
struct FPanNetStroke
{
	GENERATED_BODY()

	UPROPERTY() FVector From = FVector::ZeroVector; // lune-fixe, m (doubles)
	UPROPERTY() FVector To = FVector::ZeroVector;
	UPROPERTY() FVector Up = FVector::ZeroVector;
	UPROPERTY() int32 WidthMm = 0;
	UPROPERTY() int32 Tool = 0;
	UPROPERTY() int32 Player = 0;
	UPROPERTY() int32 Seq = 0;
	UPROPERTY() int64 TimeMs = 0;
	UPROPERTY() int32 DurationMs = 0;
	UPROPERTY() int64 HostOrder = 0;
	UPROPERTY() int64 LimitDustG = 0;
	UPROPERTY() int32 LimitWidthMm = 0;
	UPROPERTY() int32 LimitHeadSpeedMmPerS = 0;
};

/**
 * Propreté partagée de la partie : une copie de l'état sur chaque machine, l'hôte fait autorité.
 * Affiche aussi le masque autour du joueur local (rendu E0-2) : fenêtre proche de 64 × 64 m à 4 cm
 * (/Game/Regolith/T_CleanMask, MPC_Lune.CleanMask*) et fenêtre lointaine de 320 × 320 m à 20 cm
 * (T_CleanMaskFar, MPC_Lune.CleanFar*), que lit le matériau régolithe.
 */
/** Coût des empreintes de pas (banc E, -PanLatency) : temps de TickFootprints par trame. */
struct FPanFootprintStats
{
	int32 Prints = 0;
	int32 Decals = 0;
	int64 Frames = 0;
	double TotalMs = 0.0;
	double MaxMs = 0.0;
	// Dernière mise à jour des décalques : tuiles proches, tuiles qui portent des empreintes, empreintes
	// placées dans le monde, distance de la plus proche (m).
	int32 Tiles = 0;
	int32 TilesWithPrints = 0;
	int32 Framed = 0;
	double NearestM = -1.0;
	int64 Strokes = 0;   // passages vus par le magasin d'empreintes
	int64 Erased = 0;    // empreintes effacées par ces passages
	int64 TilesImported = 0;   // client : instantanés de tuile reçus
	uint64 Hash = 0;           // TileHash des tuiles proches, combinés (comparer hôte et client)
	TArray<FVector> Nearest;   // centres des 8 décalques les plus proches (banc E : viser une empreinte)
};

UCLASS(NotPlaceable)
class PANSELINOSPOC_API APanCleaningNet : public AActor
{
	GENERATED_BODY()

public:
	APanCleaningNet();
	virtual ~APanCleaningNet() override;

	static APanCleaningNet* Get(const UWorld* World);

	/** Passage du contrat (E0-0) vers sa forme réseau (banc, diagnostics). */
	static FPanNetStroke FromContract(const Pan::Contracts::CleanStroke& Stroke);
	/** Autorité de propreté de cette machine (lecture : visière, récit, banc). */
	const Pan::Contracts::ICleanAuthority* GetCleanliness() const;
	/** Accès en écriture au masque de cette machine (menu de test E0-13 : « sol à neuf »). */
	Pan::Cleanliness::CleanlinessAuthority* GetMutableCleanliness() { return State.Get(); }

	virtual void Tick(float DeltaSeconds) override;

	// ---- Coop (E0-10) ----
	/** Hôte : paquet reçu d'un contrôleur distant (ServerCoop). */
	void HostReceive(class APanPlayerController* From, const TArray<uint8>& Packet);
	/** Client : paquet reçu de l'hôte (ClientCoop). */
	void ClientReceive(const TArray<uint8>& Packet);
	/** Branche le composant d'outils du joueur local (hôte : soumission locale ; client : session). Faux tant que la session n'est pas prête. */
	bool WireLocalTools(class UPanCleaningToolComponent* Tools);
	/** Achat de la visière (E0-7) : soumis par l'hôte, ou envoyé à l'hôte par un client. */
	bool SubmitPurchase(const Pan::Contracts::TxRequest& Request);
	bool IsCoopReady() const;

	/** Surface nettoyée par l'équipe, vue par cette machine. */
	int64 GetTotalCleanedCm2() const;
	uint64 GetStateHash() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	struct FCoop;
	TSharedPtr<FCoop> Coop;

	// Empreintes de pas (sol proche, PR 17) : l'hôte suit les pas de tous les personnages, fabrique les
	// empreintes et les diffuse ; chaque machine les garde (FootprintStore, mêmes règles que le masque)
	// et les affiche en décalques jusqu'à 25 m.
	void TickFootprints(float DeltaSeconds);
	void UpdateFootprintDecals();
public:
	/** Toutes les machines : après qu'un passage a été appliqué au masque (efface les empreintes). */
	void OnStrokeAppliedForFootprints(const Pan::Contracts::CleanStroke& Stroke);
	/** Client : empreinte diffusée par l'hôte. */
	void OnFootprintReceived(const std::vector<uint8_t>& Payload);
	/** Client : empreintes d'une tuile du masque reçue (arrivée, demande, réparation). */
	void OnFootprintTileReceived(uint64 Tile, const uint8_t* Data, size_t Size);
	/** Client : tuile rendue à l'hôte, ses empreintes partent avec. */
	void OnFootprintTileReleased(uint64 Tile);
	FPanFootprintStats GetFootprintStats() const;
	void ResetFootprintTiming();
	/** Banc E : N empreintes au hasard autour du joueur local (hôte ou solo), pour le coût sous charge. */
	int32 InjectTestFootprints(int32 Count, double RadiusM);
private:
	FPanFootprintStats FootprintStats;
	FVector FootprintLastPawn = FVector(1e30);
	bool bFootprintMaterialMissing = false;
	TMap<TPair<uint64, uint32>, FVector> FootprintGround;   // (tuile, X << 16 | Y) -> point au sol (Unreal)
	TSharedPtr<Pan::GroundDetail::FootprintStore> Footprints;
	TMap<TWeakObjectPtr<AActor>, TSharedPtr<Pan::GroundDetail::StepTracker>> StepTrackers;
	uint32 FootprintOrder = 0;
	double FootprintDecalTimer = 0.0;
	TMap<uint64, uint32> FootprintTileRev;
	UPROPERTY(Transient) TArray<TObjectPtr<UDecalComponent>> FootprintDecals;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> FootprintMaterial;
	void TickCoop();
	int64 CoopNowMs() const;
	FVector FeetEcef(const APawn* Pawn) const;

	void UpdateDisplay(bool bForce);

	void UpdateResidency();

	TSharedPtr<Pan::Cleanliness::CleanlinessAuthority> State; // partagé : le type est incomplet ici (en-tête C++ pur)
	double ResidencyTimer = 1.0;
	uint32 Revision = 0;
	double DisplayAccum = 0.0;

	/** Fenêtre du masque affichée (rendu E0-2), repère lune-fixe en m. */
	struct FMaskWindow
	{
		const TCHAR* Prefix = TEXT("");  // paramètres de MPC_Lune : <Prefix>Hi, Lo, East, North, SizeCm
		double SizeM = 0.0;
		int32 Texels = 0;
		int32 Samples = 1;               // sous-échantillons par axe et par texel
		double RecenterM = 0.0;
		double MinIntervalS = 0.0;
		FVector Center = FVector::ZeroVector, Origin = FVector::ZeroVector, East = FVector::ZeroVector, North = FVector::ZeroVector;
		bool bValid = false;
		uint64 Stamp = 0;                // empreinte des (tuile, révision) prises en compte
		double SinceUpdateS = 1e9;
		TArray<uint8> Data;
		UTexture2D* Texture = nullptr;   // tenue par NearTexture / FarTexture (UPROPERTY)
		/** Révision de chaque tuile déjà dessinée : entre deux redessins complets, seules les tuiles
		 *  modifiées sont reprises (le nettoyage ne fait que croître). Redessin complet au recentrage
		 *  et toutes les 5 s (remise à zéro du menu de test, instantané reçu). */
		TMap<uint64, uint32> DrawnRev;
		double SinceFullS = 0.0;
	};
	struct FTileCache;
	void UpdateWindow(FMaskWindow& W, const FVector& PawnEcef, double DeltaSeconds);
	void RefreshTileCache(const std::vector<uint64_t>& Tiles, bool bPrune);

	FMaskWindow Near, Far;
	TMap<uint64, TSharedPtr<FTileCache>> TileCache;

	UPROPERTY(Transient) TObjectPtr<UTexture2D> MaskTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> FarMaskTexture;
	UPROPERTY(Transient) TObjectPtr<class UMaterialParameterCollection> MoonParameters;
	UPROPERTY(Transient) TObjectPtr<class ACesiumGeoreference> Georeference;
};
