#include "PanClientAuthority.h"

#include "Components/PrimitiveComponent.h"
#include "GameFramework/Pawn.h"

UPanClientAuthorityComponent::UPanClientAuthorityComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.TickGroup = TG_PostPhysics;
	SetIsReplicatedByDefault(true);
}

void UPanClientAuthorityComponent::BeginPlay()
{
	Super::BeginPlay();
	if (const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(GetOwner()->GetRootComponent()))
	{
		bWantsPhysics = Root->BodyInstance.bSimulatePhysics;
	}
}

bool UPanClientAuthorityComponent::IsDrivenHere() const
{
	const APawn* Pawn = Cast<APawn>(GetOwner());
	return Pawn && Pawn->IsLocallyControlled();
}

void UPanClientAuthorityComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	AActor* Owner = GetOwner();
	const bool bDriven = IsDrivenHere();

	// Physique seulement là où le véhicule est piloté ; ailleurs il suit la position reçue.
	// Sans pilote (rover garé), l'hôte la garde pour que le rover reste posé au sol.
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()))
	{
		const APawn* Pawn = Cast<APawn>(Owner);
		const bool bParkedOnHost = Owner->HasAuthority() && Pawn && !Pawn->GetController();
		const bool bSimulate = bWantsPhysics && (bDriven || bParkedOnHost);
		if (Root->IsSimulatingPhysics() != bSimulate)
		{
			Root->SetSimulatePhysics(bSimulate);
		}
	}

	// Le pilote distant envoie sa position à l'hôte ; l'hôte n'a rien à envoyer (mouvement répliqué).
	if (bDriven && !Owner->HasAuthority())
	{
		SendTimer += DeltaTime;
		if (SendTimer >= 1.0 / FMath::Max(1.f, SendRateHz))
		{
			SendTimer = 0.0;
			ServerSetTransform(Owner->GetActorLocation(), Owner->GetActorQuat(), Owner->GetVelocity());
		}
	}
}

void UPanClientAuthorityComponent::ServerSetTransform_Implementation(FVector Location, FQuat Rotation, FVector_NetQuantize10 Velocity)
{
	// Contrôles de vraisemblance à venir (vitesse, sauts de position) : joueurs supposés honnêtes.
	AActor* Owner = GetOwner();
	Owner->SetActorLocationAndRotation(Location, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
	if (UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(Owner->GetRootComponent()))
	{
		Root->ComponentVelocity = Velocity;
	}
}
