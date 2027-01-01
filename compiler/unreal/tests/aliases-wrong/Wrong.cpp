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
		(Hp > 3 ? Hp : Mp + 1) = 4;
		for (auto Pair : Scores) Pair.Value = 0;
		for (auto& Pair : Scores) Pair.Key = 0;
		Many();
	}

	// The lines after each are written once for either place it may be
	void Many()
	{
		int32& One = Hp > 1 ? Hp : Mp;
		int32& Two = Hp > 2 ? Hp : Mp;
		int32& Three = Hp > 3 ? Hp : Mp;
		int32& Four = Hp > 4 ? Hp : Mp;
		int32& Five = Hp > 5 ? Hp : Mp;
		int32& Six = Hp > 6 ? Hp : Mp;
		One = Two = Three = Four = Five = Six = 1;
	}
};
