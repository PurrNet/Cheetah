// Numbers with no sign, which the match has as a mask and nothing else
#include "CoreMinimal.h"
#include "Simulated.h"

UCLASS()
class ANumbers : public ASimulatedActor
{
	GENERATED_BODY()
	UPROPERTY() int32 Hp = 1;
	UPROPERTY() int64 Far = 1;
	UPROPERTY() float Speed = 1;

	SIMULATE() void Go()
	{
		Far = 0xFF000000;
		Far = Far & 0xFFFFFFFF;
		Speed = Speed * 0.1 + 5000000000LL;
		Hp = Hp - 5u;
		Hp = -1 < 5u ? 1 : 0;
		Hp = ~0u;
		Far = 5ull;
		Far = 0xFFFFFFFFFFFFFFFF;
		auto Kept = 0xFF000000;
	}
};
