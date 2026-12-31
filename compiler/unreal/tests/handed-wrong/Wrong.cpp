#include "CoreMinimal.h"
#include "Simulated.h"

UCLASS()
class ANest : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<int32> Eggs;
	UPROPERTY() TArray<int32> More;
	UPROPERTY() int32 Hp = 1;

	TArray<int32>& Deep(int32 N) { if (N > 3) return Eggs; return Deep(N + 1); }
	TArray<int32>& Turns(bool First) { if (First) return Eggs; return Back(First); }
	TArray<int32>& Back(bool First) { Hp++; return Turns(!First); }

	SIMULATE() void Go()
	{
		for (int32& Egg : Deep(1)) Egg += 1;
		for (int32 Egg : Deep(1)) Eggs[0] = Egg;
		for (const int32& Egg : Turns(false)) Eggs[0] = 3;
		for (int32& Egg : Hp > 3 ? Deep(1) : More) Egg = 2;
		int32 Sum = 0;
		for (int32& Egg : Deep(1)) Sum += Egg; // It only reads
		Hp = Sum;
		Deep(1)[0] = 4;
		Deep(1).Add(4);
		TArray<int32>& Mine = Deep(1);
		Mine.Add(5);
		(Hp > 3 ? Deep(1) : More)[0]++;
	}
};
