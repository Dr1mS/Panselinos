#include "MoonCharacter.h"

#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "RadialGravityComponent.h"

AMoonCharacter::AMoonCharacter()
{
	RadialGravity = CreateDefaultSubobject<URadialGravityComponent>(TEXT("RadialGravity"));

	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetupAttachment(GetCapsuleComponent());
	Camera->SetRelativeLocation(FVector(0.0, 0.0, 70.0)); // yeux à ~1,6 m du sol
	Camera->bUsePawnControlRotation = false;
	Camera->SetFieldOfView(80.f);

	// L'orientation est pilotée ici (repère local de la gravité), pas par le contrôleur.
	bUseControllerRotationYaw = false;
	bUseControllerRotationPitch = false;
	bUseControllerRotationRoll = false;

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->bOrientRotationToMovement = false;
	Move->MaxWalkSpeed = WalkSpeed;
	Move->JumpZVelocity = 300.f; // ~2,8 m de haut sous 1,62 m/s²
	Move->AirControl = 0.35f;
	Move->BrakingDecelerationWalking = 600.f;
	Move->GroundFriction = 4.f;
}

FVector AMoonCharacter::PanHeading() const
{
	return Heading.IsNearlyZero() ? GetActorForwardVector() : Heading;
}

void AMoonCharacter::PanSetHeading(const FVector& InHeading)
{
	Heading = InHeading;
	Pitch = 0.f;
}

void AMoonCharacter::PanApplyInput(const FPanInput& Input, float DeltaTime)
{
	const FVector Up = -RadialGravity->GetGravityDirection();

	// Cap transporté sur le plan tangent : il ne dérive pas quand on fait le tour de la Lune.
	FVector Forward = (Heading.IsNearlyZero() ? GetActorForwardVector() : Heading);
	Forward = (Forward - Up * FVector::DotProduct(Forward, Up)).GetSafeNormal();
	if (Forward.IsNearlyZero())
	{
		Forward = (GetActorForwardVector() - Up * FVector::DotProduct(GetActorForwardVector(), Up)).GetSafeNormal();
	}
	Forward = Forward.RotateAngleAxis(Input.Look.X * LookSensitivity, Up);
	Heading = Forward;
	Pitch = FMath::Clamp(Pitch + Input.Look.Y * LookSensitivity, -89.f, 89.f);

	SetActorRotation(FRotationMatrix::MakeFromXZ(Forward, Up).Rotator());
	Camera->SetRelativeRotation(FRotator(Pitch, 0.f, 0.f));

	const FVector Right = FVector::CrossProduct(Up, Forward);
	const FVector Wish = Forward * Input.Move.Y + Right * Input.Move.X;
	if (!Wish.IsNearlyZero())
	{
		AddMovementInput(Wish.GetClampedToMaxSize(1.0), 1.f);
	}

	GetCharacterMovement()->MaxWalkSpeed = Input.bBoost ? SprintSpeed : WalkSpeed;

	if (Input.bUpPressed)
	{
		Jump();
	}
	else if (!Input.bUp)
	{
		StopJumping();
	}
}
