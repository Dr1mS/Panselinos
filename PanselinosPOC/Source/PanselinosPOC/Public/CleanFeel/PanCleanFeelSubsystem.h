// Pansélinos - Ressenti du nettoyage : colle Unreal (fil « Rendre le nettoyage satisfaisant »).
//
// Sous-système de monde, sur chaque machine qui affiche (pas de serveur dédié) :
// - tient la couche des sillons et la prédiction de ses propres passages
//   (Pan::CleanFeel::TraceLayer) ;
// - construit la fenêtre du creusé (FeelWindow) et l'envoie dans
//   /Game/CleanFeel/T_CleanFeel + MPC_Lune.CleanFeel* (lue par
//   Shaders/CleanFeel/CleanFeel.ush, branché par tools/cleanfeel/cleanfeel_integrate.py) ;
// - fait voler les grains (DustSim) dans un composant d'instances ;
// - calcule les paramètres du son de contact (ContactFeel) pour le lot son (E0-9) ;
// - creuse à chaque trame le passage en cours de la brosse (brouillon, jamais envoyé)
//   et montre l'outil en 3D sous le curseur (ToolModel), à la place du cercle de portée.
//
// Rien ici ne part sur le réseau. Le POC n'a que trois appels à ajouter
// (tools/cleanfeel/INTEGRATION.md) : passage local envoyé, passage confirmé,
// passage refusé. Non compilé dans le cloud : à compiler par le fil POC.
#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"

#include "Contracts/PanContracts.h"

#include <memory>
#include <vector>

#include "PanCleanFeelSubsystem.generated.h"

namespace Pan::Cleanliness { class CleanlinessAuthority; }
namespace Pan::CleanFeel { class TraceLayer; class FeelWindow; class DustSim; class ContactFeel; class ToolModel; }
namespace Pan::CleaningTools { class PlayerTools; }
class UTexture2D;
class UMaterialParameterCollection;
class UInstancedStaticMeshComponent;
class UStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UStaticMesh;
class ACesiumGeoreference;

/** Sorties du son de contact, lues par le lot son (E0-9). */
USTRUCT(BlueprintType)
struct FPanContactFeel
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly) float Dirt = 0.f;      // 0 propre .. 1 sale sous la tête (lissé)
	UPROPERTY(BlueprintReadOnly) float Grit = 0.f;      // volume « crissement granuleux »
	UPROPERTY(BlueprintReadOnly) float Smooth = 0.f;    // volume « frottement lisse et creux »
	UPROPERTY(BlueprintReadOnly) float Pitch = 1.f;
	UPROPERTY(BlueprintReadOnly) int32 ReserveTicks = 0;
	UPROPERTY(BlueprintReadOnly) float TickPitch = 1.f;
	UPROPERTY(BlueprintReadOnly) bool bSquareMeter = false;
	UPROPERTY(BlueprintReadOnly) float Rumble = 0.f;
	UPROPERTY(BlueprintReadOnly) float ToolDirt = 0.f;
};

UCLASS()
class PANSELINOSPOC_API UPanCleanFeelSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	UPanCleanFeelSubsystem();
	/** Déclaré ici pour que le code généré ne détruise pas les std::unique_ptr de types incomplets. */
	UPanCleanFeelSubsystem(FVTableHelper& Helper);
	virtual ~UPanCleanFeelSubsystem() override;

	static UPanCleanFeelSubsystem* Get(const UWorld* World);

	virtual bool ShouldCreateSubsystem(UObject* Outer) const override;
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;

	/** Masque de cette machine (APanCleaningNet), pour savoir ce qui est déjà propre et lire la profondeur. */
	void SetMask(const Pan::Cleanliness::CleanlinessAuthority* InMask);
	/** Quarts de couche par passage, par outil (comme le masque ; brosse à dents = 1). */
	void SetQuartersPerPass(Pan::Contracts::ToolId Tool, int32 Quarters);
	/** Joueur de cette machine (ses passages confirmés n'émettent pas de grains une 2e fois). */
	void SetLocalPlayer(Pan::Contracts::PlayerId Player) { LocalPlayer = Player; }
	/** Outils du joueur local (une fois, après leur création). À chaque trame, le
	 *  sous-système en lit le passage en cours (creusé sans attendre la fin du
	 *  morceau de 100 ms) et la tête (outil en 3D). nullptr pour arrêter. */
	void SetLocalTools(const Pan::CleaningTools::PlayerTools* Tools);
	const Pan::CleaningTools::PlayerTools* GetLocalTools() const { return LocalTools; }

	/** Appel 1 : le joueur local envoie un passage à l'hôte (le sol se creuse tout de suite). */
	void OnLocalStroke(const Pan::Contracts::CleanStroke& Stroke);
	/** Appel 2 : un passage accepté (rejoué sur cette machine), de n'importe quel joueur. */
	void OnStrokeConfirmed(const Pan::Contracts::CleanStroke& Stroke, const Pan::Contracts::CleanResult& Result);
	/** Appel 3 : l'hôte a refusé un passage du joueur local. */
	void OnStrokeRejected(Pan::Contracts::CommandId Stroke);

	/** État du joueur pour le son (outil, action tenue, réserve, total nettoyé). */
	void SetPlayerState(Pan::Contracts::ToolId Tool, bool bActive, Pan::Contracts::MassG ReserveG, Pan::Contracts::MassG CapacityG, Pan::Contracts::AreaCm2 CleanedCm2);

	UFUNCTION(BlueprintCallable, Category = "Panselinos|Nettoyage")
	FPanContactFeel GetContactFeel() const { return Contact; }

	/** Curseur « poussière soulevée plus visible » (GDD §6), 0 = réel. */
	void SetDustVisibility(float Value);

private:
	void UpdateWindow(const FVector& FeetEcef, bool bForce);
	void UpdateGrains(double NowS);
	void UpdateTool(const FVector& FeetEcef, float DeltaTime);
	bool EnsureView();

	std::unique_ptr<Pan::CleanFeel::TraceLayer> Traces;
	std::unique_ptr<Pan::CleanFeel::FeelWindow> Window;
	std::unique_ptr<Pan::CleanFeel::DustSim> Dust;
	std::unique_ptr<Pan::CleanFeel::ContactFeel> ContactCalc;
	std::unique_ptr<Pan::CleanFeel::ToolModel> ToolPose;
	const Pan::CleaningTools::PlayerTools* LocalTools = nullptr;
	Pan::Contracts::ToolId ShownTool = Pan::Contracts::ToolId::None;
	const Pan::Cleanliness::CleanlinessAuthority* Mask = nullptr;
	Pan::Contracts::PlayerId LocalPlayer = 0;

	// Fenêtre (repère lune-fixe, m) et son envoi.
	FVector WinCenter = FVector::ZeroVector, WinOrigin = FVector::ZeroVector, WinEast = FVector::ZeroVector, WinNorth = FVector::ZeroVector;
	bool bWinValid = false;
	bool bWindowReset = true;  // tout renvoyer au GPU (masque ou sillons remplacés)
	std::vector<uint8_t> WinData;
	FVector OriginUnreal = FVector(1e30);
	float SentDepthCm = -1.f;
	double LatencyFirstStrokeS = -1.0;  // -PanLatency : premier passage pas encore envoyé au GPU  // pan.Nettoyage.ProfondeurCm envoyée à MPC_Lune.CleanFeelDepthCm

	// Son : ce qu'ont trouvé les passages prédits depuis la trame précédente.
	uint32 SweptTexels = 0, DirtyTexels = 0;
	Pan::Contracts::ToolId PlayerTool = Pan::Contracts::ToolId::None;
	bool bPlayerActive = false;
	Pan::Contracts::MassG PlayerReserveG = 0, PlayerCapacityG = 0;
	Pan::Contracts::AreaCm2 PlayerCleanedCm2 = 0;
	FPanContactFeel Contact;
	double ClockS = 0.0;
	int64 ClockMs = 0;

	UPROPERTY(Transient) TObjectPtr<UTexture2D> FeelTexture;
	UPROPERTY(Transient) TObjectPtr<UMaterialParameterCollection> MoonParameters;
	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;
	UPROPERTY(Transient) TObjectPtr<AActor> GrainActor;
	UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Grains;
	UPROPERTY(Transient) TObjectPtr<AActor> ToolActor;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> ToolMeshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> ToolMaterials;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> ToolCube;
	UPROPERTY(Transient) TObjectPtr<UStaticMesh> ToolCylinder;
	UPROPERTY(Transient) TObjectPtr<UMaterialInterface> ToolShapeMaterial;
};
