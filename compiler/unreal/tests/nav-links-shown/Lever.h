#pragma once

#include "CoreMinimal.h"
#include "NavLinkCustomComponent.h"
#include "Navigation/NavLinkProxy.h"
#include "PurrPathFollowing.h"
#include "Lever.generated.h"

/** Switches links in the match, and tries to on this machine alone. */
UCLASS()
class ALever : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ALever();
	UPROPERTY() TObjectPtr<ANavLinkProxy> Gate;
	UPROPERTY() TObjectPtr<ANavLinkProxy> Unnamed;
	UPROPERTY() TObjectPtr<UNavLinkCustomComponent> Ladder;
	UPROPERTY() TObjectPtr<UNavLinkCustomComponent> Rope;

	SIMULATE() void Work();
	virtual void BeginPlay() override;
	virtual void Tick(float DeltaTime) override;

private:
	void Shut(bool bShut);
};
