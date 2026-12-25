#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Seeker.generated.h"

UCLASS()
class UPurse : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Gold = 0;
};

UCLASS()
class AHealth : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) AHealth* Next = nullptr;
	UPROPERTY() TObjectPtr<UPurse> Purse;
	UPROPERTY(EditAnywhere) UPurrBodyComponent* Body;
	UPROPERTY() float Hp = 100;

	void Hurt(float By);
	bool IsAlive() const;
};

// Another Actor used with no test of it, each a method, and tested in each way Unreal's C++ has. expected.untested is what
// purrc says of them: the first untested use of each in a method
UCLASS()
class ASeeker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) AHealth* Target = nullptr;
	UPROPERTY(EditAnywhere) TObjectPtr<AHealth> Spare;
	UPROPERTY(EditAnywhere) ASimulatedActor* Plain = nullptr;
	UPROPERTY(EditAnywhere) TArray<AHealth*> All;
	UPROPERTY() float Read = 0;
	UPROPERTY() bool bSees = false;

	SIMULATE() void Reads();
	SIMULATE() void Changes();
	SIMULATE() void Calls();
	SIMULATE() void Asks();
	SIMULATE() void Chain();
	SIMULATE() void Elements();
	SIMULATE() void Places();
	SIMULATE() void Moves();
	SIMULATE() void Attached();
	SIMULATE() void Bodies();
	SIMULATE() void CastOnce();
	SIMULATE() void Stands();
	SIMULATE() void Destroys();
	SIMULATE() void Hides();
	SIMULATE() void Shows();
	SIMULATE() void Counts();

	SIMULATE() void If();
	SIMULATE() void Valid();
	SIMULATE() void Returns();
	SIMULATE() void ReturnsNull();
	SIMULATE() void And();
	SIMULATE() void Either();
	SIMULATE() void Kept();
	SIMULATE() void Declared();
	SIMULATE() void CastTo();
	SIMULATE() void Loops();
	SIMULATE() void Walks();
	SIMULATE() void Finds();
	SIMULATE() void Helper();
	SIMULATE() void TestedPlaces();
	SIMULATE() void TestedChanges();
	SIMULATE() void Looks();
	SIMULATE() void Acts();
	SIMULATE() void Filters();
	ON(Touched) void Struck(const FTouched& Touch);

private:
	bool HasTarget() const { return IsValid(Target); }
};
