#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavArea_Null.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "NavLinkCustomComponent.h"
#include "Navigation/NavLinkProxy.h"
#include "PurrPathFollowing.h"
#include "Simulated.h"
#include "Harbour.generated.h"

/** A proxy of the project's own, which is one to the match too. */
UCLASS()
class ARopeBridge : public ANavLinkProxy
{
	GENERATED_BODY()
};

/** Has a smart link of its own. */
UCLASS()
class APunt : public ASimulatedActor
{
	GENERATED_BODY()
public:
	APunt();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UNavLinkCustomComponent> Ramp;
	UPROPERTY() int32 Trips = 0;

	SIMULATE() void Sail();
};

/** Says what there is of links, and changes all of it. */
UCLASS()
class AHarbour : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ANavLinkProxy> Gate;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<ARopeBridge>> Bridges;
	UPROPERTY(EditAnywhere) TObjectPtr<APunt> Ferry;
	UPROPERTY(EditAnywhere) TSubclassOf<UNavArea> Water;
	UPROPERTY(EditAnywhere) FNavigationLink Jetty;
	UPROPERTY() TArray<FNavigationLink> Laid;

	SIMULATE() void Open();
	COMMAND(WithSender) void Order(FPlayerID Sender, const TArray<FNavigationLink>& Links, TSubclassOf<UNavArea> Of);
	void Say(const TCHAR* What, const UNavLinkCustomComponent* Link) const;
};
