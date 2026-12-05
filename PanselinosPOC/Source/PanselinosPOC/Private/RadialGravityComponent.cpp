#include "RadialGravityComponent.h"

#include "CesiumGeoreference.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

namespace
{
	// Rayon de référence des cartes LOLA/SLDEM : 1 737 400 m, en cm.
	constexpr double MoonReferenceRadiusCm = 173740000.0;
}

URadialGravityComponent::URadialGravityComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PrePhysics;
}

void URadialGravityComponent::BeginPlay()
{
	Super::BeginPlay();

	AActor* Owner = GetOwner();
	Georeference = ACesiumGeoreference::GetDefaultGeoreferenceForActor(Owner);

	if (ACharacter* Character = Cast<ACharacter>(Owner))
	{
		Movement = Character->GetCharacterMovement();
	}

	if (Movement)
	{
		// La gravité doit être à jour avant que le Character Movement simule la frame.
		Movement->AddTickPrerequisiteComponent(this);

		const double WorldGravity = FMath::Abs(static_cast<double>(GetWorld()->GetGravityZ()));
		if (WorldGravity > UE_KINDA_SMALL_NUMBER)
		{
			Movement->GravityScale = static_cast<float>(SurfaceGravity / WorldGravity);
		}
	}

	UpdateGravity();
}

void URadialGravityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	UpdateGravity();
}

void URadialGravityComponent::UpdateGravity()
{
	if (!Georeference)
	{
		return;
	}

	// Le repère « centré sur l'astre » de Cesium a son origine au centre de la Lune
	// quand la Georeference utilise l'ellipsoïde lunaire.
	MoonCenter = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(FVector::ZeroVector);

	const FVector ToCenter = MoonCenter - GetOwner()->GetActorLocation();
	const FVector NewDirection = ToCenter.GetSafeNormal();
	if (NewDirection.IsZero())
	{
		return;
	}

	GravityDirection = NewDirection;
	if (Movement)
	{
		Movement->SetGravityDirection(GravityDirection);
	}
}

double URadialGravityComponent::GetAltitudeAboveReference() const
{
	return (GetOwner()->GetActorLocation() - MoonCenter).Length() - MoonReferenceRadiusCm;
}
