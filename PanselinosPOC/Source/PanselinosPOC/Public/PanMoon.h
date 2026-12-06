#pragma once

#include "CoreMinimal.h"

class ACesiumGeoreference;
class UWorld;
class AActor;

/** Repère lunaire : conversions et directions locales, à partir de la georeference de la carte. */
struct PANSELINOSPOC_API FPanMoon
{
	/** Étage de descente d'Apollo 11 (coordonnées LROC, à revérifier au critère T2). */
	static constexpr double Apollo11Lat = 0.67416;
	static constexpr double Apollo11Lon = 23.47314;
	/** Point de départ des joueurs (Proposition E0-12 : le GDD ne le fixe pas) : 140 m à l'est de l'étage
	 *  de descente, hors de la zone patrimoniale de 75 m où les outils se coupent, près du dépôt. */
	static constexpr double StartLat = 0.67416;
	static constexpr double StartLon = 23.47776;
	/** Pesanteur lunaire, m/s². */
	static constexpr double Gravity = 1.62;

	/** Georeference lunaire de la carte (celle qui porte le tag DEFAULT_GEOREFERENCE). */
	static ACesiumGeoreference* Find(const UWorld* World);

	static FVector Center(const ACesiumGeoreference* Geo);
	static FVector UpAt(const ACesiumGeoreference* Geo, const FVector& Location);
	static FVector EastAt(const ACesiumGeoreference* Geo, const FVector& Location);
	static FVector LlhToUnreal(const ACesiumGeoreference* Geo, double Latitude, double Longitude, double Height);
	/** Renvoie (longitude, latitude, hauteur en m). */
	static FVector UnrealToLlh(const ACesiumGeoreference* Geo, const FVector& Location);

	/** Point du sol à la verticale de Location (trace sur ±20 km). */
	static bool TraceGround(const UWorld* World, const ACesiumGeoreference* Geo, const FVector& Location,
		FVector& OutPoint, FVector& OutNormal, const AActor* Ignore = nullptr);

	/** Projette Direction sur le plan tangent défini par Up et la normalise. */
	static FVector Tangent(const FVector& Direction, const FVector& Up);
};
