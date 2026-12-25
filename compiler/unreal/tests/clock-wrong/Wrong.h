// What a match's clock can't do, each with what to write
#pragma once

#include "Simulated.h"
#include "Wrong.generated.h"

static constexpr float Fast = 2.0f;

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()

public:
	static constexpr float Back = -0.5f;
	UPROPERTY() float Way = 0;

	SIMULATE() void Sets()
	{
		Match::SetTimeScale(2);
		Match::SetTimeScale(-1.0f);
		Match::SetTimeScale(Fast * 0.75f);
		Match::SetTimeScale(Back);
		Match::SetTimeScale();
		Match::SetTimeScale(0.5f);
	}
	SIMULATE() void Reads()
	{
		Way += Match::DeltaTime(2);
		Way += Match::TimeDilation();
		UGameplayStatics::SetGlobalTimeDilation(this, 0.5f);
		UGameplayStatics::SetGamePaused(this, true);
	}
};
