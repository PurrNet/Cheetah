#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Rows.generated.h"

USTRUCT()
struct FCall : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Number = 0;
};

UCLASS()
class UShield : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Left = 5;
};

UCLASS()
class AKind : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Kind = 0;
	bool IsKind(int32 Of) const { return Kind == Of; }
};

// What the loops go through: its own fields, a base's, a component's and its place are each read at the loop's row
UCLASS()
class AMember : public AKind
{
	GENERATED_BODY()
public:
	AMember();
	UPROPERTY() TObjectPtr<UShield> Shield;
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() bool bWell = false;
	UPROPERTY() FString Name;
	UPROPERTY() TArray<int32> Marks;
	UPROPERTY() AMember* Next = nullptr;

	ON(Call) void Answer(const FCall& Call);
	ON(PlayerJoined) void Meet(FPlayerID Player);

	bool IsNear(const FVector& At, float Within) const { return FVector::Distance(GetActorLocation(), At) < Within; }
	bool IsWell(int32 Least) const { return Hp >= Least; }
	int32 Hurt(int32 By) { Hp -= By; return Hp; }
	SIMULATE() void Total();
	void Log(const FCall& Call) const;
};

// No field of its own is read
UCLASS()
class APost : public ASimulatedActor
{
	GENERATED_BODY()
};

UCLASS()
class AWatch : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() AMember* Best = nullptr;
	SIMULATE() void Look();
	SIMULATE() void Count();
	SIMULATE() void Ends();
	ON(Call) void Ring(const FCall& Call);

private:
	AMember* Nearest(const FVector& To, int32 Kind) const;
	int32 Sum() const;
	void Better();
	void Change();
	void Compare();
};
