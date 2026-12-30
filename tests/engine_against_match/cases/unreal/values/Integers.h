#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Integers.generated.h"

// Whole numbers at their ends, below 0 and in small types
UCLASS()
class AIntegers : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() uint8 Small = 0;
	UPROPERTY() uint8 Added = 0;
	UPROPERTY() uint8 Taken = 0;
	UPROPERTY() uint8 Times = 0;
	UPROPERTY() int32 Sum = 0;
	UPROPERTY() int32 Divided = 0;
	UPROPERTY() int32 Left = 0;
	UPROPERTY() int32 Shifted = 0;
	UPROPERTY() int32 ShiftedDown = 0;
	UPROPERTY() int32 Bits = 0;
	UPROPERTY() int32 Not = 0;
	UPROPERTY() int32 Wraps = 2147483600;
	UPROPERTY() int64 Long = 0;
	UPROPERTY() int32 Cut = 0;
	UPROPERTY() int32 Hashed = 17;
	UPROPERTY() float Half = 0;
	UPROPERTY() int32 Clamped = 0;

	SIMULATE() void Work()
	{
		Ticks++;
		const int32 N = Ticks - 30;
		Small = uint8(Ticks * 11);
		Added += 13;
		Taken -= 7;
		Times = uint8(Small * 3);
		Sum = Small + Added + Taken;
		Divided = N / 7;
		Left = N % 7;
		Shifted = N << 3;
		ShiftedDown = N >> 2;
		Bits = (N & 0x55) | (Ticks ^ 0x0F);
		Not = ~N;
		Wraps += 5;
		Long = int64(Ticks) * 1000000007;
		Cut = int32(Long);
		Hashed = Hashed * 31 + Ticks;
		Half = N / 2;
		Clamped = FMath::Clamp(N, -5, 9);
	}
};
