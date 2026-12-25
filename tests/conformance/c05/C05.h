// C05_determinism_math: Unreal (C++). The fields keep the names the other engines' have, which the runner's digests read.
// The runner places the two Actors as the editor writes a level's (event EarlySpawned C05Orbiter_Setup).

#pragma once

#include "Simulated.h"
#include "C05.generated.h"

UCLASS()
class AC05Orbiter : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() FVector velocity = FVector(0.5, 1.25, -0.5);
	UPROPERTY() float phase = 0.25f;
	UPROPERTY() float energy = 1.0f;
	UPROPERTY() int32 rng = 12345;
	UPROPERTY() int32 ticks = 0;

	SIMULATE()
	void Tick()
	{
		const float DeltaSeconds = Match::DeltaTime();
		ticks += 1;
		rng = rng * 1103515245 + 12345;
		const int32 RollBits = (rng >> 8) & 65535;
		const float Roll = float(RollBits) / 65536.0f;

		phase = phase + DeltaSeconds * (1.5f + Roll * 0.5f);
		const float Sx = FMath::Sin(phase);
		const float Cx = FMath::Cos(phase * 0.75f);
		const float Steer = FMath::Atan2(Sx, Cx + 1.5f);
		const FVector ForceDir = FVector(Sx, Cx * 0.5f, FMath::Sin(Steer + Roll)).GetSafeNormal();

		const FVector Pos = GetActorLocation();
		const float Dist = Pos.Size();
		const FVector Radial = (Pos + FVector(0.0, 0.125, 0.0)).GetSafeNormal();
		const float Align = FVector::DotProduct(ForceDir, Radial);
		const float Damping = FMath::Max(0.75f, FMath::Min(0.98f, 0.95f - FMath::Abs(Align) * 0.1f));
		const float Boost = FMath::Sqrt(Dist + 1.0f) * 0.25f;

		const FVector TargetVel = (ForceDir * (2.0f + Boost)) - (Radial * (Dist * 0.5f));
		const float Blend = FMath::Max(0.0f, FMath::Min(1.0f, DeltaSeconds * 4.0f + Roll * 0.0625f));
		velocity = FMath::Lerp(velocity * Damping, TargetVel, Blend);
		SetActorLocation(Pos + velocity * DeltaSeconds);
		energy = FMath::Max(0.0f, FMath::Min(100.0f, energy * 0.99f + velocity.Size() * DeltaSeconds));
	}
};

UCLASS()
class AC05RandomProbe : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() float sum = 0.0f;
	UPROPERTY() float lastRoll = 0.0f;
	UPROPERTY() int32 rolls = 0;

	SIMULATE()
	void Tick()
	{
		const float R = Match::FRand();
		lastRoll = R;
		sum = sum + R * FMath::Sqrt(float(rolls + 1));
		rolls += 1;
	}
};
