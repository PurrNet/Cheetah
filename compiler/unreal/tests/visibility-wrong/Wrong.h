#pragma once

#include "Simulated.h"
#include "Wrong.generated.h"

class UBoxComponent;

UCLASS()
class UPurse : public USimulatedComponent
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Coins = 0;
};

USTRUCT()
struct FTold : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() FAudience Who;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<UPurse> Purse;
	UPROPERTY() FVisibilityGroup Group;

	SIMULATE() void Step()
	{
		Visibility::Set(this, OwnerId);
		Visibility::Set(OwnerId, FAudience::All());
		Visibility::Set<UPurse>(FAudience::Only(OwnerId));
		Visibility::Set<UBoxComponent>(this, FAudience::None());
		Visibility::Reset(this);
		Visibility::Hide(this);
		Visibility::Set(Group, Group);
		FAudience Some = FAudience::Everybody();
		Some.Clear();
		Group.Set(FAudience::All());
		FAudience::All().Add(OwnerId);
	}
	SIMULATE() void Told() const
	{
		const FAudience Fixed = FAudience::None();
		Fixed.Add(OwnerId);
		UE_LOG(LogTemp, Display, TEXT("%d"), Fixed);
	}
	ON(Shown) void Appear() { }
	ON(Hidden, Local) void Vanish();
	ON(Shown, Local) UFUNCTION() void AppearTo(FPlayerID Player);
	ON(Shown, Local, Verified) UFUNCTION() void AppearSure();
	ON(Told, Local) UFUNCTION() void Hear(const FTold& Who);
	COMMAND(WithOwnership) void Tell(FAudience Who) { Visibility::Set(this, Who); }
};
