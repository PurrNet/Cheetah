// The match's clock under its own time scale: what each reads as the match slows down, pauses and
// goes on, what falls and what stands on what moves meanwhile
#pragma once

#include "PurrCharacterMovement.h"
#include "Clock.generated.h"

static constexpr float Slow = 1.0f / 2;

UCLASS()
class AClock : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() float Moved = 0;
	UPROPERTY() float Menu = 0;
	UPROPERTY() int32 Beats = 0;

	// 0.5 from tick 20 on, paused from 40 to 60, and at its own speed from there
	SIMULATE() void Set()
	{
		if (Match::Tick() == 20) Match::SetTimeScale(Slow);
		if (Match::Tick() == 40) Match::SetTimeScale(0);
		if (Match::Tick() == 60) Match::SetTimeScale(Match::TimeScale() + 5); // Held to 1
		if (Match::Tick() == 100) Match::SetTimeScale(Match::Time() - 100); // Refused, and said
	}
	SIMULATE() void Sample()
	{
		Moved += 60 * Match::DeltaTime();
		Menu += Match::UnscaledDeltaTime();
		if (Match::Tick() % 15 == 0)
		{
			UE_LOG(LogTemp, Display, TEXT("%d: at %.2f, %.3f s, %.3f of the physics, %.3f unscaled, %.1f moved, menu %.3f, %d beats"), Match::Tick(), Match::TimeScale(), Match::Time(),
				Match::FixedTime(), Match::UnscaledTime(), Moved, Menu, Beats);
		}
		Steps(Match::FixedDeltaTime() - Match::Dt() + Match::T() - Match::UnscaledTime());
	}
	void Steps(float None) const
	{
		if (None != 0) UE_LOG(LogTemp, Display, TEXT("the raw clocks differ"));
	}
	ON(Spawned) FMatchTask Beat()
	{
		while (true)
		{
			co_await Match::Wait(0.1f);
			Beats++;
		}
	}
	COMMAND(WithOwnership) void Pause() { Match::SetTimeScale(0); }
	COMMAND(WithSender) void Halve(FPlayerID Sender) { Match::SetTimeScale(Match::TimeScale() * 0.5f); }
};

UCLASS()
class AFalls : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Lane = 0;

	SIMULATE(After = AClock::Sample) void Say()
	{
		if (Match::Tick() % 15 == 0) UE_LOG(LogTemp, Display, TEXT("  %d is at %.2f, turned %.1f"), Lane, GetActorLocation().Z, GetActorRotation().Yaw);
	}
	ON(Touched) void Meets(const FTouched& E)
	{
		// The step's own length, whatever the scale is
		UE_LOG(LogTemp, Display, TEXT("  %d met something at %.3f, a step of %.4f"), Lane, Match::Time(), Match::DeltaTime());
	}
};

// Rides what moves, with the plugin's own movement
UCLASS()
class ARider : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() ASimulatedActor* Ride = nullptr;
	UPROPERTY() FVector From;

	SIMULATE(After = AFalls::Say) void Think()
	{
		if (Match::Tick() == 100) Movement->Jump();
		if (Match::Tick() % 15 == 0 && Ride)
		{
			const FVector Off = GetActorLocation() - Ride->GetActorLocation();
			UE_LOG(LogTemp, Display, TEXT("  rider %.1f %.1f %.1f off its ride, going %.0f %.0f"), Off.X, Off.Y, Off.Z, Movement->Velocity.X, Movement->Velocity.Z);
		}
	}
};

UCLASS()
class AHoist : public ASimulatedActor
{
	GENERATED_BODY()

public:
	SIMULATE() void Go() { AddActorWorldOffset(FVector(60, 0, 30) * Match::DeltaTime()); }
};
