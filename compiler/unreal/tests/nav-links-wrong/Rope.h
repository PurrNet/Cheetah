#pragma once

#include "CoreMinimal.h"
#include "NavLinkCustomComponent.h"
#include "Navigation/NavLinkProxy.h"
#include "PurrPathFollowing.h"
#include "Rope.generated.h"

UCLASS()
class UKnotComponent : public UNavLinkCustomComponent
{
	GENERATED_BODY()
};

USTRUCT()
struct FKeptLink
{
	GENERATED_BODY()
	UPROPERTY() UNavLinkCustomComponent* Which = nullptr;
};

UCLASS()
class ARope : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<ANavLinkProxy> Gate;
	UPROPERTY() TObjectPtr<UNavLinkCustomComponent> Knot;
	UPROPERTY() TObjectPtr<UNavLinkCustomComponent> Other;
	UPROPERTY() TObjectPtr<UPurrPathFollowing> Path;
	UPROPERTY() int32 Count = 0;

	COMMAND(WithOwnership) void Send(UNavLinkCustomComponent* Which);
	ON(SmartLinkReached) void Jump(const FSmartLinkReached& Link);
	SIMULATE() void Proxies();
	SIMULATE() void Knots();
	SIMULATE() void Code();
	SIMULATE() void Arcs();
};
