// Pansélinos - Carte et globe (lot E0-19) : colle Unreal, côté monde.
//
// NON COMPILÉ DANS LE CLOUD : le fil d'intégration le compile et le branche
// (tools/map/INTEGRATION.md). Toute la logique est dans les cœurs C++ purs
// Pan::Map (PanMapCoverage.h, PanMapView.h, PanMapModel.h), testés par tools/map/.
//
// Ce sous-système de monde tient la couverture de la carte (vignettes de 0,96 m
// tirées du masque d'E0-1) et les repères partagés :
//   - hôte et solo : relit le masque autour de chaque joueur 3 fois par seconde
//     (UpdateFromMask), puis envoie les pixels changés toutes les 1,5 s à tous les
//     joueurs (CoverageSender, branché par APanCleaningNet sur le message
//     MapCoverage de la coop E0-10 ; état complet à l'arrivée par ExportCoverage) ;
//   - joueur : fusionne au maximum ce qu'il reçoit (ReceiveCoverage), la carte de
//     l'équipe, et relit son propre masque autour de lui en simple aperçu
//     (MaskRead::Preview) pour que son travail s'affiche sans attendre l'hôte.
//     L'aperçu est remplacé à chaque relecture et oublié hors du rayon : une copie
//     du masque passagèrement en avance ne reste jamais sur la carte
//     (voir tools/coop/CARTE.md) ;
//   - texture équirectangulaire du globe du QG, refaite au plus toutes les 2 s ;
//   - repères : joueurs, dépôts, patrimoine, puis ce que les autres lots ajoutent
//     (AddMarkerProvider : QG et dépôts avancés d'E0-18, fusées d'E0-16...).
// Elle ne modifie jamais le masque.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include <vector>

#include "PanMapSubsystem.generated.h"

namespace Pan::Map { class MapCoverage; class IReliefSampler; struct MapMarker; }
namespace Pan::Contracts { struct Vec3d; }
class ACesiumGeoreference;
class UTexture2D;
class FPanDem;

UCLASS()
class PANSELINOSPOC_API UPanMapSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UPanMapSubsystem();
	UPanMapSubsystem(FVTableHelper& Helper);
	virtual ~UPanMapSubsystem() override;

	static UPanMapSubsystem* Get(const UWorld* World);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaSeconds) override;
	virtual TStatId GetStatId() const override;

	// ---- Lecture (carte de poche, globe du QG) ----

	const Pan::Map::MapCoverage& GetCoverage() const { return *Coverage; }
	/** Relief pour l'ombrage de la carte (MNT NAC d'Apollo 11, puis relief global s'il est présent).
	 *  Partagé : la carte l'ombre dans une tâche de fond (lecture seule, sûre en multi-thread). */
	TSharedPtr<const Pan::Map::IReliefSampler> GetRelief() const;
	/** Texture équirectangulaire (R = propreté affichée) pour le globe 3D du QG. */
	UTexture2D* GetGlobeTexture() const { return GlobeTexture; }
	/** Repères de la partie (sans le joueur local : la carte l'ajoute). */
	void GatherMarkers(const APlayerController* LocalPC, std::vector<Pan::Map::MapMarker>& Out) const;
	/** Surface nettoyée par l'équipe (cm²) : propreté de cette machine, sinon les compteurs du POC. */
	int64 GetTeamCleanedCm2() const;

	bool ToMoonFixed(const FVector& Unreal, Pan::Contracts::Vec3d& Out) const;
	/** Cap de l'acteur (rad, sens horaire depuis le nord local) ; faux sans géoréférence. */
	bool HeadingOf(const AActor* Actor, double& OutRad) const;

	// ---- Branchements (E0-10, E0-12, E0-16, E0-18) ----

	/** Hôte : envoie un delta (pixels changés) à tous les joueurs. Sans lui, rien ne part. */
	TFunction<void(const TArray<uint8>& Payload)> CoverageSender;
	/** Joueur : delta ou état complet reçu de l'hôte, fusionné au maximum avec ce qu'il a déjà. */
	void ReceiveCoverage(const TArray<uint8>& Payload);
	/** Hôte : état complet pour un joueur qui arrive. */
	void ExportCoverage(TArray<uint8>& Out) const;
	/** Ajoute des repères (appelé à chaque mise à jour de la carte, 10 fois par seconde). */
	void AddMarkerProvider(TFunction<void(std::vector<Pan::Map::MapMarker>&)> Provider) { MarkerProviders.Add(MoveTemp(Provider)); }

	/** Période de relecture du masque (s, Proposition). */
	UPROPERTY(EditAnywhere, Category = "Carte") float CoverageUpdateS = 0.33f;
	/** Période d'envoi des deltas (s, Proposition). */
	UPROPERTY(EditAnywhere, Category = "Carte") float CoverageSendS = 1.5f;
	/** Octets au plus par delta (Proposition) : 6 Kio par 1,5 s, 4 Kio/s par joueur au pire ; le reste
	 *  part à l'envoi suivant. Mesuré : 0,26 Kio/s à 8 joueurs à l'aspirateur (tools/coop/CARTE.md). */
	UPROPERTY(EditAnywhere, Category = "Carte") int32 CoverageMaxDeltaBytes = 6 * 1024;
	/** Période minimale entre deux textures du globe (s). */
	UPROPERTY(EditAnywhere, Category = "Carte") float GlobeTextureS = 2.0f;
	/** Relief global (même format que le MNT NAC : <base>.json + <base>.f32), relatif au dossier du projet. */
	UPROPERTY(EditAnywhere, Category = "Carte") FString GlobalReliefBase = TEXT("Data/Map/lola_global");
	/** MNT local (NAC d'Apollo 11), relatif au dossier du projet. */
	UPROPERTY(EditAnywhere, Category = "Carte") FString LocalReliefBase = TEXT("../data/dem/apollo11/nac_apollo11");

private:
	bool IsAuthority() const;
	void UpdateCoverage();
	void UpdateGlobeTexture();
	ACesiumGeoreference* FindGeoreference() const;

	TUniquePtr<Pan::Map::MapCoverage> Coverage;
	TSharedPtr<const Pan::Map::IReliefSampler> Relief;
	TSharedPtr<const FPanDem> LocalDem;
	TSharedPtr<const FPanDem> GlobalDem;
	TArray<TFunction<void(std::vector<Pan::Map::MapMarker>&)>> MarkerProviders;

	double UpdateTimerS = 0.0;
	double SendTimerS = 0.0;
	double GlobeTimerS = 1e9;
	uint32 GlobeRevision = 0xFFFFFFFFu;
	bool bReceivedFromHost = false;

	UPROPERTY(Transient) TObjectPtr<UTexture2D> GlobeTexture;
	mutable TWeakObjectPtr<ACesiumGeoreference> Georeference;
};
