// Pansélinos - Visière (lot E0-7, hub : lot E0-20)
//
// HUD de la vertical slice : la visière diégétique (GDD §6) au-dessus du HUD de
// mesure du POC, qui reste joignable par une touche de débogage (F4).
//
// NON COMPILÉ DANS LE CLOUD : le fil POC le compile et le branche (voir
// tools/ui/INTEGRATION.md). Toute la logique est dans le cœur C++ pur
// Pan::Visor::VisorModel (testé par tools/ui/) ; cette classe ne fait que :
//   1. rassembler les vues des autres lots 10 fois par seconde (lecture seule) ;
//   2. rendre la trame en FText et la passer au widget Slate SPanVisor ;
//   3. renvoyer les clics sous forme de commandes (achat, choix d'outil).
// Elle n'appelle jamais l'économie pour modifier quoi que ce soit, sauf en solo
// sans routeur, où elle soumet la commande d'achat à l'autorité locale comme le
// ferait l'hôte.
//
// Hub (E0-20) : boussole dessinée sur le Canvas en haut au centre (cap tiré de
// la caméra et de la géoréférence), livraison en route, achat au mur
// d'équipement du QG (touche d'interaction près du mur), Tab pour consulter et
// marquer partout. Sans fournisseur de mur (WallPoint), la visière garde le
// comportement d'E0-7 (achat dans la Matrice, où que l'on soit).
//
// Fonctionne déjà avec le POC actuel (compteurs provisoires du contrôleur et de
// APanCleaningNet), puis s'enrichit à mesure qu'E0-12 branche les lots.
#pragma once

#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "PanGameMode.h"
#include "UI/PanVisorModel.h"
#include "PanVisorHUD.generated.h"

class SPanVisor;
class SWidget;
struct FPanVisorDisplay;
class ACesiumGeoreference;
class UPanNarrativeComponent;
class UPanCleaningToolComponent;
class APanDepotActor;

UCLASS()
class PANSELINOSPOC_API APanVisorHUD : public APanHUD
{
	GENERATED_BODY()

public:
	APanVisorHUD();
	virtual ~APanVisorHUD() override;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void DrawHUD() override;

	// ---- Commandes (liées par E0-12 à IA_Pan_Visiere ; en attendant, interrogées au Tick) ----

	/** Touche de la visière : ouvre ou ferme l'écran de la Matrice. */
	UFUNCTION(BlueprintCallable, Category = "Visière") void ToggleMatrix();
	/** Touche de débogage : HUD de mesure du POC à la place de la visière. */
	UFUNCTION(BlueprintCallable, Category = "Visière") void ToggleMeasures() { bShowMeasures = !bShowMeasures; }
	/** Touche d'interaction près du mur d'équipement du QG (E0-20) : ouvre la Matrice en mode achat. */
	UFUNCTION(BlueprintCallable, Category = "Visière") bool OpenWall();

	UPROPERTY(EditAnywhere, Category = "Visière") bool bShowMeasures = false;
	/** Interroge VisorKey et MeasuresKey au Tick (à couper quand E0-12 lie les actions d'entrée). */
	UPROPERTY(EditAnywhere, Category = "Visière") bool bPollKeys = true;
	UPROPERTY(EditAnywhere, Category = "Visière") FKey VisorKey = EKeys::Tab;
	UPROPERTY(EditAnywhere, Category = "Visière") FKey VisorGamepadKey = EKeys::Gamepad_FaceButton_Top;
	UPROPERTY(EditAnywhere, Category = "Visière") FKey MeasuresKey = EKeys::F4;
	/** Interaction au mur d'équipement (E0-20). Même touche que IA_Pan_Interagir : E0-12 arbitre avec le dépôt et le globe. */
	UPROPERTY(EditAnywhere, Category = "Visière") FKey WallKey = EKeys::E;
	UPROPERTY(EditAnywhere, Category = "Visière") FKey WallGamepadKey = EKeys::Gamepad_FaceButton_Left;
	/** Boussole du hub (E0-20) en haut au centre. */
	UPROPERTY(EditAnywhere, Category = "Visière") bool bShowCompass = true;
	/** Largeur de la boussole en part de la largeur de l'écran (Proposition : 44 %, comme les maquettes du hub). */
	UPROPERTY(EditAnywhere, Category = "Visière") float CompassWidthRatio = 0.44f;
	/** Période de mise à jour de la trame (s, Proposition : 10 Hz suffit à des compteurs lus d'un coup d'œil). */
	UPROPERTY(EditAnywhere, Category = "Visière") float UpdateIntervalS = 0.1f;
	/** Textes du patrimoine (E0-8), relatif au dossier du projet. */
	UPROPERTY(EditAnywhere, Category = "Visière") FString HeritageTextsFile = TEXT("Data/Heritage/textes_fr.json");

	// ---- Branchements C++ (E0-12, E0-10) ----

	/** À abonner au bus d'événements de la partie (achats, ventes, scans, objectifs...). */
	Pan::Contracts::IGameEventSink* GetEventSink() const;
	/** Identifiant du joueur local (par défaut celui du composant d'outils, sinon 1). */
	void SetLocalPlayerId(uint32 Player);
	/** Économie vue de ce joueur (portefeuille d'équipe, Matrice) : lecture seule. */
	void SetEconomy(const Pan::Contracts::IEconomyAuthority* InEconomy) { Economy = InEconomy; }
	/** Solo et hôte sans routeur : autorité à qui soumettre l'achat. */
	void SetEconomyAuthority(Pan::Contracts::IEconomyAuthority* InAuthority) { EconomyAuthority = InAuthority; if (!Economy) Economy = InAuthority; }
	/** Propreté (E0-1) : cellule du joueur et cellules voisines, en m². */
	void SetCleanliness(const Pan::Contracts::ICleanAuthority* InCleanliness) { Cleanliness = InCleanliness; }
	/** Coop : envoie la commande d'achat à l'hôte (E0-10). Prioritaire sur l'autorité locale. */
	TFunction<void(const Pan::Contracts::TxRequest&)> PurchaseRouter;
	/** Compteur du canal « transactions » du joueur (partagé avec les ventes de E0-3). Sans lui : celui du composant d'outils. */
	TFunction<uint32()> NextTxSeq;
	/** Horloge de partie de l'hôte (ms). Sans elle : temps serveur répliqué. */
	TFunction<int64()> GameClockMs;
	/** Surface de l'équipe (cm²). Sans elle : APanCleaningNet (provisoire du POC). */
	TFunction<int64()> TeamCleanedCm2;
	/** Nombre de joueurs. Sans lui : joueurs de GameState. */
	TFunction<int32()> NumPlayers;

	// ---- Hub (E0-20) : lecture seule, tous facultatifs ----

	/** Repères de la boussole : QG et dépôts (Pan::Visor::AppendHqMarkers sur l'autorité E0-18), coéquipiers, station.
	 *  Sans lui : le dépôt le plus proche (POC) en repère « QG ». */
	TFunction<void(std::vector<Pan::Visor::CompassMarkerInput>&)> CompassMarkers;
	/** Mur d'équipement du QG d'attache (Pan::Visor::WallPointOf). Sans lui : pas d'achat au mur (comportement E0-7). */
	TFunction<bool(Pan::Contracts::Vec3d&)> WallPoint;
	/** Pas de tir et fusées en vol (Pan::Visor::LaunchFromPad sur la vue E0-16). Sans lui : pas de bloc de livraison. */
	TFunction<bool(Pan::Visor::LaunchInput&)> LaunchState;

	const Pan::Visor::VisorModel* GetModel() const { return Model.Get(); }

	/** Banc (scénario P) : mêmes commandes que les boutons « Acheter » et « Équiper » de la Matrice. */
	void BenchBuy() { OnBuy(); }
	void BenchSelect(uint32 Node) { OnSelectNode(Node); }
	void BenchEquip(uint8 Tool) { OnEquip(Tool); }

private:
	void EnsureWidget();
	void RemoveWidget();
	void GatherInputs(Pan::Visor::VisorInputs& In);
	void FillDisplay();
	void DrawWorldMarker();
	void DrawCompass();
	bool ComputeHeading(const FVector& At, const Pan::Contracts::Vec3d& AtMoon, double& OutDeg);
	void SetMatrixInputMode(bool bOpen);
	int64 NowMs() const;
	ACesiumGeoreference* FindGeoreference();
	bool ToMoonFixed(const FVector& Unreal, Pan::Contracts::Vec3d& Out);
	bool ToUnreal(const Pan::Contracts::Vec3d& MoonFixed, FVector& Out);
	UPanNarrativeComponent* FindNarrative() const;
	UPanCleaningToolComponent* FindToolComponent() const;
	APanDepotActor* FindNearestDepot(const FVector& From) const;

	void OnSelectNode(uint32 Node);
	void OnBuy();
	void OnEquip(uint8 Tool);
	void OnMark();

	TUniquePtr<Pan::Visor::VisorModel> Model;
	TUniquePtr<Pan::Visor::ITextResolver> Resolver;  // textes d'E0-6 et d'E0-8
	TSharedPtr<FPanVisorDisplay> Display;
	TSharedPtr<SPanVisor> Widget;
	TSharedPtr<SWidget> WidgetContainer;

	const Pan::Contracts::IEconomyAuthority* Economy = nullptr;
	Pan::Contracts::IEconomyAuthority* EconomyAuthority = nullptr;
	const Pan::Contracts::ICleanAuthority* Cleanliness = nullptr;
	TWeakObjectPtr<ACesiumGeoreference> Georeference;

	double UpdateTimer = 0.0;
	uint32 LocalPlayerId = 0;
	uint32 FallbackTxSeq = 0x40000000u;  // solo sans compteur partagé : loin de ceux du composant d'outils
	int32 SeenRefusal = 0;
	int64 SeenRefusalMs = -1;
	bool bWasMatrixOpen = false;
};
