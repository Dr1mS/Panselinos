#include "PanMoon.h"

#include "CesiumGeoreference.h"
#include "Engine/World.h"
#include "EngineUtils.h"

ACesiumGeoreference* FPanMoon::Find(const UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}
	ACesiumGeoreference* Fallback = nullptr;
	for (TActorIterator<ACesiumGeoreference> It(World); It; ++It)
	{
		// Même tag que ACesiumGeoreference::DEFAULT_GEOREFERENCE_TAG (privé dans le plugin).
		if (It->ActorHasTag(FName(TEXT("DEFAULT_GEOREFERENCE"))))
		{
			return *It;
		}
		if (!Fallback)
		{
			Fallback = *It;
		}
	}
	return Fallback;
}

FVector FPanMoon::Center(const ACesiumGeoreference* Geo)
{
	return Geo->TransformEarthCenteredEarthFixedPositionToUnreal(FVector::ZeroVector);
}

FVector FPanMoon::UpAt(const ACesiumGeoreference* Geo, const FVector& Location)
{
	return (Location - Center(Geo)).GetSafeNormal();
}

FVector FPanMoon::EastAt(const ACesiumGeoreference* Geo, const FVector& Location)
{
	// Calcul dans le repère centré Lune (droitier), puis conversion vers Unreal (gaucher).
	const FVector Ecef = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(Location);
	const FVector EastEcef = FVector::CrossProduct(FVector::UnitZ(), Ecef.GetSafeNormal()).GetSafeNormal();
	return Geo->TransformEarthCenteredEarthFixedDirectionToUnreal(EastEcef).GetSafeNormal();
}

FVector FPanMoon::LlhToUnreal(const ACesiumGeoreference* Geo, double Latitude, double Longitude, double Height)
{
	return Geo->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Longitude, Latitude, Height));
}

FVector FPanMoon::UnrealToLlh(const ACesiumGeoreference* Geo, const FVector& Location)
{
	return Geo->TransformUnrealPositionToLongitudeLatitudeHeight(Location);
}

bool FPanMoon::TraceGround(const UWorld* World, const ACesiumGeoreference* Geo, const FVector& Location,
	FVector& OutPoint, FVector& OutNormal, const AActor* Ignore)
{
	const FVector Up = UpAt(Geo, Location);
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(PanGroundTrace), true, Ignore);
	if (!World->LineTraceSingleByChannel(Hit, Location + Up * 2000000.0, Location - Up * 2000000.0, ECC_Visibility, Query))
	{
		return false;
	}
	OutPoint = Hit.ImpactPoint;
	OutNormal = Hit.ImpactNormal;
	return true;
}

FVector FPanMoon::Tangent(const FVector& Direction, const FVector& Up)
{
	return (Direction - Up * FVector::DotProduct(Direction, Up)).GetSafeNormal();
}
