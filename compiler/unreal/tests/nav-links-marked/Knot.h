#pragma once

#include "CoreMinimal.h"
#include "NavLinkCustomComponent.h"
#include "PurrPathFollowing.h"
#include "Knot.generated.h"

UCLASS()
class UKnotComponent : public UNavLinkCustomComponent
{
	GENERATED_BODY()
public:
	ON(SmartLinkReached) void Reached(const FSmartLinkReached& Link);
};
