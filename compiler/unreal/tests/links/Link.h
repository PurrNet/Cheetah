#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Link.generated.h"

// A pointer that starts as `this` and goes on to others
UCLASS()
class ALink : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() ALink* Next = nullptr;
	UPROPERTY() int32 Number = 0;

	ALink* Last()
	{
		ALink* At = this;
		while (At->Next) At = At->Next;
		return At;
	}
	int32 Length() const
	{
		int32 Count = 0;
		for (const ALink* At = this; At; At = At->Next) Count++;
		return Count;
	}
	SIMULATE() void Count()
	{
		if (Number != 1) return;
		auto Far = this;
		if (Next) (Far) = Next;
		ALink* const Me = this;
		Me->Number = 1;
		UE_LOG(LogTemp, Display, TEXT("%d long, %d last, %d after"), Length(), Last()->Number, Far->Number);
		Number = -1;
	}
};
