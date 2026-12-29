#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Garage.generated.h"

UCLASS()
class ACar : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Seats = 2;
	void Fill(int32 By) { Seats += By; }
};

// An Actor spawned by a method of one's own, used by what called it: it's there at once, as one spawned in place is
UCLASS()
class AGarage : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() ACar* Kept = nullptr;
	UPROPERTY() int32 First = 0;
	UPROPERTY() int32 Seats = 0;
	UPROPERTY() int32 Ticks = 0;

	ACar* Build(int32 Count)
	{
		ACar* Car = Match::Spawn<ACar>(FVector(0, 0, 100));
		Car->Seats = Count;
		return Car;
	}
	ACar* BuildBig() { return Build(8); }

	SIMULATE() void Run()
	{
		Ticks++;
		if (Ticks == 1)
		{
			ACar* Car = Build(4);
			First = Car->Seats;
		}
		if (Ticks == 2)
		{
			ACar* Big = BuildBig();
			Seats = Big->Seats;
			Big->Seats = 9;
			Kept = Big;
		}
		if (Ticks == 4)
		{
			if (Kept) UE_LOG(LogTemp, Display, TEXT("kept has %d seats"), Kept->Seats);
			ACar* Tested = Build(3);
			if (Tested) UE_LOG(LogTemp, Display, TEXT("a tested one is here, with %d seats"), Tested->Seats);
			UE_LOG(LogTemp, Display, TEXT("the first had %d seats, and the next %d"), First, Seats);
		}
	}
};
