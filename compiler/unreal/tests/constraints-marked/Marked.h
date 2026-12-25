#pragma once

#include "CoreMinimal.h"
#include "PhysicsEngine/PhysicsConstraintComponent.h"
#include "Simulated.h"
#include "Marked.generated.h"

UCLASS()
class UOwnHinge : public UPhysicsConstraintComponent
{
	GENERATED_BODY()
public:
	SIMULATE() void Turn();
};
