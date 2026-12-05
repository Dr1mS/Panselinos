// Pansélinos - Ciel lunaire (lot C)
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PanSky.generated.h"

class ACesiumGeoreference;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UMeshComponent;
class UProceduralMeshComponent;
class UStaticMeshComponent;

/**
 * Ciel lunaire : champ d'étoiles, Terre et disque solaire, centrés sur la caméra et placés à
 * grande distance (40 000 km par défaut) pour que le relief de la Lune les cache naturellement.
 *
 * - Terre : position réelle vue du lieu (fixe dans le ciel, GDD §2.6), diamètre apparent ~1,9°,
 *   phase et éclairement calculés depuis la direction du Soleil, rotation sur elle-même.
 *   Masquée sur la face cachée.
 * - Étoiles : Yale BSC5 (~9 100 étoiles), visibles seulement quand l'œil est adapté au noir
 *   (ombre profonde, nuit : GDD §6). Modèle de magnitude limite = PROPOSITION.
 * - Soleil : disque de 0,53°, luminance réelle relative à l'éclairement du jeu.
 *
 * Réglages de direction artistique « 0 = réel » (fixés par le créateur de la partie) :
 * EarthSizeBoost et StarVisibilityBoost.
 *
 * Matériaux attendus (créés par tools/sky_integrate.py) : /Game/Sky/M_PanStars,
 * /Game/Sky/M_PanEarth, /Game/Sky/M_PanSun.
 */
UCLASS()
class PANSELINOSPOC_API APanSky : public AActor
{
	GENERATED_BODY()

public:
	APanSky();

	/**
	 * À appeler une fois après l'apparition. SunDirection : direction VERS le Soleil, en
	 * coordonnées Unreal (comme ToSun dans APanGameMode). Peut être rappelée.
	 */
	UFUNCTION(BlueprintCallable, Category = "Ciel")
	void Init(ACesiumGeoreference* InGeoreference, FVector SunDirection);

	/** Met à jour la direction du Soleil (cycle jour/nuit). Les étoiles tournent avec lui. */
	UFUNCTION(BlueprintCallable, Category = "Ciel")
	void SetSunDirection(FVector SunDirection);

	// --- Réglages de direction artistique (0 = réel), fixés par le créateur de la partie ---

	/** Taille de la Terre : 0 = réelle (1,9°), 1 = MaxEarthScale fois plus grande. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ciel|Réglages", meta = (ClampMin = "0", ClampMax = "1"))
	float EarthSizeBoost = 0.f;

	/** Visibilité des étoiles : 0 = réelle, 1 = MaxStarBoostMagnitudes de mieux. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ciel|Réglages", meta = (ClampMin = "0", ClampMax = "1"))
	float StarVisibilityBoost = 0.f;

	/** Facteur de taille de la Terre au maximum du curseur (proposition). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Réglages") float MaxEarthScale = 4.f;
	/** Gain de magnitude limite au maximum du curseur (proposition). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Réglages") float MaxStarBoostMagnitudes = 4.f;

	// --- Lien avec la lumière du jeu ---

	/** Éclairement du soleil du jeu (lux, intensité de la lumière directionnelle). POC : 10. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Ciel|Lumière") float SunIlluminanceLux = 10.f;
	/** Multiplicateur de la luminance du disque solaire (1 = réel ; baisser si le bloom déborde). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Lumière") float SunDiscLuminanceScale = 1.f;
	/**
	 * Réflectance de la Terre : multiplicateur des texels Blue Marble (linéaires). Proposition :
	 * 0,30 / moyenne linéaire de l'image (valeur écrite par tools/sky_integrate.py si connue).
	 */
	UPROPERTY(EditAnywhere, Category = "Ciel|Lumière") float EarthAlbedoScale = 2.f;

	// --- Temps ---

	/** Date de départ (UTC) : orientation de la Terre et saison. Défaut : alunissage d'Apollo 11. */
	UPROPERTY(EditAnywhere, Category = "Ciel|Temps") FDateTime StartDateUtc;
	/** Compression du temps (GDD §2.6 : ×60 par défaut). Fait tourner la Terre sur elle-même. */
	UPROPERTY(EditAnywhere, Category = "Ciel|Temps") float TimeCompression = 60.f;

	// --- Étoiles ---

	/** Demi-taille des points d'étoile, en pixels (la tache gaussienne fait ~2 px à mi-hauteur). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Étoiles") float StarQuadHalfPixels = 2.5f;
	/** Largeur du fondu à la magnitude limite (magnitudes). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Étoiles") float StarFadeMagnitudes = 1.f;
	/** Luminosité affichée d'une étoile à 1 magnitude sous la limite (valeur d'écran, indépendante de l'exposition). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Étoiles") float StarGain = 0.6f;
	/** Compression de l'écart de flux entre étoiles (1 = rapport réel, 0,5 = racine). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Étoiles") float StarFluxCompression = 0.5f;
	/** Plafond de luminosité relative des étoiles les plus brillantes. */
	UPROPERTY(EditAnywhere, Category = "Ciel|Étoiles") float StarMaxBrightness = 12.f;
	/** Saturation des couleurs d'étoiles (0 = blanches, 1 = couleur du corps noir). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Étoiles") float StarSaturation = 0.5f;
	/** Teste l'ombre portée sur la caméra par un tracé vers le Soleil. */
	UPROPERTY(EditAnywhere, Category = "Ciel|Étoiles") bool bTraceCameraShadow = true;
	/** Longueur du tracé d'ombre (km). */
	UPROPERTY(EditAnywhere, Category = "Ciel|Étoiles") float ShadowTraceKm = 30.f;

	// --- Géométrie ---

	/** Distance du ciel à la caméra (km). Doit dépasser le diamètre de la Lune vu de la caméra. */
	UPROPERTY(EditAnywhere, Category = "Ciel|Géométrie") float SkyDistanceKm = 40000.f;

	// --- Sorties pour le reste du jeu ---

	/** Direction vers la Terre depuis la caméra (Unreal). */
	UFUNCTION(BlueprintPure, Category = "Ciel") FVector GetEarthDirection() const { return EarthDirectionUnreal; }
	/** Terre au-dessus de l'horizon géométrique (fausse sur la face cachée). */
	UFUNCTION(BlueprintPure, Category = "Ciel") bool IsEarthAboveHorizon() const { return bEarthAboveHorizon; }
	/** Angle de phase de la Terre (0 = pleine, 180 = nouvelle), degrés. */
	UFUNCTION(BlueprintPure, Category = "Ciel") float GetEarthPhaseDeg() const { return EarthPhaseDeg; }
	/**
	 * Clair de Terre normal à la direction de la Terre, dans les unités du jeu (même rapport au
	 * Soleil que dans la réalité, ~1/8 000 à Terre pleine). Pour une lumière d'appoint de nuit.
	 */
	UFUNCTION(BlueprintPure, Category = "Ciel") float GetEarthshineLux() const { return EarthshineGameLux; }
	/** Magnitude limite courante, curseur compris. */
	UFUNCTION(BlueprintPure, Category = "Ciel") float GetLimitingMagnitude() const { return LimitingMagnitude; }

	virtual void Tick(float DeltaSeconds) override;

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Root;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UProceduralMeshComponent> StarMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> EarthMesh;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> SunMesh;

	UPROPERTY(Transient) TObjectPtr<ACesiumGeoreference> Georeference;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> StarMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> EarthMaterial;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> SunMaterial;

	FVector SunDirectionUnreal = FVector(0, 0, 1);
	bool bSetupDone = false;
	bool bMeToUnrealIsMirror = false;
	double StartJulianDay = 0.0;
	double SkySeconds = 0.0;
	double BuiltPixelAngle = 0.0;
	double AdaptLog10 = 3.0;
	double ShadowTraceTimer = 0.0;
	bool bCameraInSunlight = true;

	FVector EarthDirectionUnreal = FVector::ZeroVector;
	bool bEarthAboveHorizon = false;
	float EarthPhaseDeg = 0.f;
	float EarthshineGameLux = 0.f;
	float LimitingMagnitude = -5.f;

	void Setup();
	UMaterialInstanceDynamic* MakeMaterial(const TCHAR* Path, UMeshComponent* Mesh);
	void BuildStars(double PixelAngleRad);
	bool GetView(FVector& OutLocation, FRotator& OutRotation, float& OutHorizontalFovDeg, FVector2D& OutViewSize) const;
	FVector MoonFixedToUnreal(const FVector& Direction) const;
};
