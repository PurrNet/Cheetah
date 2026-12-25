#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

class AWrong;

int32 Nowhere(int32 Value);
int32 Two(int32 A, float B);
int32 Two(float A, int32 B);

USTRUCT()
struct FPart
{
	GENERATED_BODY()

	FPart() { Count = Two(1, 2); }
	FPart(const FPart& Other) : Count(Other.Count) { }
	FPart& operator=(const FPart& Other)
	{
		Count = Other.Count;
		return *this;
	}
	explicit FPart(int32 InCount) : Count(InCount) { }

	UPROPERTY() int32 Count = 0;
	UPROPERTY() TArray<int32> All;

	int32& First()
	{
		Count++;
		return All[0];
	}
	void Add(int32 More) { Count += More; }
	int32 Missing() const;
};

USTRUCT()
struct FBase
{
	GENERATED_BODY()
	UPROPERTY() int32 A = 1;
};

USTRUCT()
struct FOver : public FBase
{
	GENERATED_BODY()
	UPROPERTY() int32 B = 2;
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = Nowhere(3);
	UPROPERTY() FPart Part;
	UPROPERTY() FOver Over;
	UPROPERTY() TObjectPtr<AWrong> Other;
	UPROPERTY() FVector Aim;

	static const int32 Unsaid;
	static const TMap<int32, int32> Prices;

	SIMULATE() void Step();
	SIMULATE() void Constant();
	int32 Own(int32 Value) { return Value; }
};
