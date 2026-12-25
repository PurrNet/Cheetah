// What a Blueprint graph writes of a Timeline: Slide, which On Spawned plays, with a float track
// Alpha, a vector track Way, an event track Creak at 0.02 and 0.05, and its Update, Finished and Creak wired; Back, which goes
// round, stops itself, and sets itself back in its Update
#pragma once

#include "Curves/CurveFloat.h"
#include "Curves/CurveVector.h"
#include "Simulated.h"
#include "Door.generated.h"

UCLASS()
class ADoor : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() float Opened = 0;
	UPROPERTY() FVector Place = FVector::ZeroVector;
	UPROPERTY() int32 Ends = 0;
	UPROPERTY() int32 Rounds = 0;

	ON(Spawned) void OnSpawned()
	{
		Slide.PlayRate = 2;
		Timeline_Slide_Goes(0, false, true, true);
		Slide.Play();
	}

	SIMULATE() void SimulatedTick()
	{
		if (Match::Tick() == 7) Slide.Reverse();
		if (Match::Tick() == 8) Timeline_Slide_Goes(FMath::Clamp(0.075f, 0.0f, Slide.Length), false, true, false);
	}

	UPROPERTY() FPurrTimeline Slide = { .Length = 0.1f };
	void Timeline_Slide_Goes(float To, bool bEvents, bool bUpdate, bool bJumps)
	{
		float First, Last;
		Slide.Go(To, First, Last);
		if (bJumps) Slide.Snap();
		if (bEvents && Slide.Passes(First, Last, 0.02f)) Timeline_Slide_On_Creak();
		if (bEvents && Slide.Passes(First, Last, 0.05f)) Timeline_Slide_On_Creak();
		if (bUpdate) Timeline_Slide_Update();
	}
	SIMULATE(After = ADoor::SimulatedTick) void Timeline_Slide_Tick()
	{
		const float Seconds = Slide.bIgnoreTimeDilation ? Match::UnscaledDeltaTime() : Match::DeltaTime();
		if (!Slide.bPlaying || Seconds <= 0) return;
		const float Length = Slide.Length;
		float To = Slide.After(Seconds);
		bool bEnds = false;
		if (To > Length || To < 0)
		{
			const bool bPast = To > Length;
			if (Slide.bLooping)
			{
				Timeline_Slide_Goes(bPast ? Length : 0.0f, true, false, false);
				Timeline_Slide_Goes(bPast ? 0.0f : Length, false, false, true);
				To = Slide.Round(To);
			}
			else
			{
				To = bPast ? Length : 0.0f;
				Slide.bPlaying = false;
				bEnds = true;
			}
		}
		Timeline_Slide_Goes(To, true, true, false);
		if (bEnds) Timeline_Slide_Finished();
	}
	void Timeline_Slide_Update()
	{
		Opened = (Slide.bBegan ? PurrAsset<UCurveFloat>(TEXT("Drawn_0123456789abcdef"))->GetFloatValue(Slide.Position) : 0.0f);
		Place = (Slide.bBegan ? PurrAsset<UCurveVector>(TEXT("Way_00000001"))->GetVectorValue(Slide.Position) : FVector::ZeroVector);
		UE_LOG(LogTemp, Display, TEXT("%.3f: %.2f, %s, %s"), Slide.Position, Opened, *Place.ToString(), Slide.GetDirection() == ETimelineDirection::Backward ? TEXT("back") : TEXT("on"));
	}
	void Timeline_Slide_Finished()
	{
		UE_LOG(LogTemp, Display, TEXT("ends"));
		if (++Ends == 1) Slide.Reverse();
	}
	void Timeline_Slide_On_Creak()
	{
		UE_LOG(LogTemp, Display, TEXT("creak"));
	}

	UPROPERTY() FPurrTimeline Back = { .Length = 0.04f, .bPlaying = true, .bLooping = true, .bIgnoreTimeDilation = true };
	void Timeline_Back_Goes(float To, bool bEvents, bool bUpdate, bool bJumps)
	{
		float First, Last;
		Back.Go(To, First, Last);
		if (bJumps) Back.Snap();
		if (bEvents && Back.Passes(First, Last, 0)) Timeline_Back_On_Round();
		if (bUpdate) Timeline_Back_Update();
	}
	SIMULATE(After = ADoor::Timeline_Slide_Tick) void Timeline_Back_Tick()
	{
		const float Seconds = Back.bIgnoreTimeDilation ? Match::UnscaledDeltaTime() : Match::DeltaTime();
		if (!Back.bPlaying || Seconds <= 0) return;
		const float Length = Back.Length;
		float To = Back.After(Seconds);
		if (To > Length || To < 0)
		{
			const bool bPast = To > Length;
			if (Back.bLooping)
			{
				Timeline_Back_Goes(bPast ? Length : 0.0f, true, false, false);
				Timeline_Back_Goes(bPast ? 0.0f : Length, false, false, true);
				To = Back.Round(To);
			}
			else
			{
				To = bPast ? Length : 0.0f;
				Back.bPlaying = false;
			}
		}
		Timeline_Back_Goes(To, true, true, false);
	}
	void Timeline_Back_Update()
	{
		UE_LOG(LogTemp, Display, TEXT("round %d: %.3f"), Rounds, Back.Position);
		if (Rounds == 2 && Back.Position > 0.02f) Timeline_Back_Goes(0.01f, false, true, false);
	}
	void Timeline_Back_On_Round()
	{
		if (++Rounds == 3) Back.bPlaying = false;
	}
};
