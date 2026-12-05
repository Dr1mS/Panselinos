#include "MoonCharacter.h"

#include "RadialGravityComponent.h"

AMoonCharacter::AMoonCharacter()
{
	RadialGravity = CreateDefaultSubobject<URadialGravityComponent>(TEXT("RadialGravity"));
}
