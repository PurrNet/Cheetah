#pragma once

#include "Simulated.h"
#include "Courier.generated.h"

UCLASS()
class ACourier : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 age = 0;
	UPROPERTY() int32 distance = 0;
	UPROPERTY() int32 speed = 0;
	UPROPERTY() int32 cargo = 0;
	UPROPERTY() int32 score = 0;
	UPROPERTY() int32 lap = 0;
	UPROPERTY() int32 boost = 0;
	UPROPERTY() int32 spent = 0;
	UPROPERTY() int32 digest = 0;

	SIMULATE()
	void Ride()
	{
		if (age >= 1200) return;
		age += 1;
		const int32 Goal = 80 + (lap % 3) * 20;
		if (cargo == 0) speed += 1;
		else speed -= 1;
		if (speed > 4) speed = 4;
		if (speed < -4) speed = -4;
		if (age >= 240 && boost == 1 && cargo == 0 && spent == 0)
		{
			speed = 12;
			spent = 1;
		}
		distance += speed;
		if (distance >= Goal)
		{
			distance = Goal;
			speed = 0;
			cargo = 1 + lap % 3;
		}
		if (distance <= 0 && cargo > 0)
		{
			distance = 0;
			speed = 0;
			score += cargo;
			cargo = 0;
			lap += 1;
		}
		digest = digest * 31 + distance + cargo * 128 + score * 512;
	}
};
