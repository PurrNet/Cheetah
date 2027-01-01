#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Pack.generated.h"

UENUM()
enum class ETemper : uint8 { Calm, Angry };

USTRUCT()
struct FGrudge
{
	GENERATED_BODY()
	UPROPERTY() FPlayerID Against;
	UPROPERTY() int32 Since = 0;
};

UCLASS()
class AQuarry : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 3;
	UPROPERTY() TObjectPtr<AActor> Carries;

	bool IsAlive() const { return Hp > 0; }
};

// What several kinds of Actor share goes on a component
UCLASS()
class UChases : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerID Target;
	UPROPERTY() bool bOn = true;

	SHOULD_PREDICT() bool ChasesMe(FPlayerID Player) const { return bOn && Target == Player; }
};

UCLASS()
class AEnemy : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FPlayerID Target;
	UPROPERTY() ETemper Mood = ETemper::Calm;
	UPROPERTY() TArray<FGrudge> Grudges;
	UPROPERTY() TMap<FPlayerID, int32> Hits;
	UPROPERTY() TObjectPtr<AQuarry> Prey;
	UPROPERTY() float Sight = 800;
	UPROPERTY() int32 Predicted = 0;

	AEnemy();

	// The shortest one
	SHOULD_PREDICT() virtual bool ChasesMe(FPlayerID Player) const { return Target == Player; }

	// Without const, in the .cpp, with what it asks in methods of its own
	SHOULD_PREDICT() UFUNCTION() bool HoldsAGrudge(const FPlayerID& Who);

	// Another Actor, a map, the match's time and a query
	SHOULD_PREDICT() bool IsNear(FPlayerID Player) const;

	// The match may ask one too, and so may this machine
	SIMULATE() void Count();
	SIMULATE(After = Count) void Tell();
	virtual void Tick(float DeltaTime) override;

	bool Hates(FPlayerID Player) const;
	float HowFar(const AQuarry* Quarry) const;

	bool bShown = false;
};

// One with its own answer, and one more beside its base's
UCLASS()
class AAlpha : public AEnemy
{
	GENERATED_BODY()
public:
	UPROPERTY() bool bEveryones = true;

	virtual bool ChasesMe(FPlayerID Player) const override;
	SHOULD_PREDICT() bool SeenBy(FPlayerID Player) const;
};

// Inherits every one of them
UCLASS()
class AMinion : public AEnemy
{
	GENERATED_BODY()
};
