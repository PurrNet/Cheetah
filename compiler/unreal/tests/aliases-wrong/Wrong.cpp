#include "CoreMinimal.h"
#include "Simulated.h"

UCLASS()
class ATwin : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Hp = 1;
	UPROPERTY() int32 Mp = 1;
	UPROPERTY() TMap<int32, int32> Scores;

	SIMULATE() void Go()
	{
		int32& Either = Hp > 3 ? Hp : Mp;
		Either = 1;
		(Hp > 3 ? Hp : Mp) = 4;
		for (auto Pair : Scores) Pair.Value = 0;
		for (auto& Pair : Scores) Pair.Key = 0;
	}
};
