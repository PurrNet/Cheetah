#pragma once
#include "Simulated.h"

USTRUCT() struct FPushed : public FMatchEvent { GENERATED_BODY()  UPROPERTY() float By = 0; };
USTRUCT() struct FTold : public FMatchEvent { GENERATED_BODY()  UPROPERTY() float By = 0; };

USTRUCT()
struct FAim : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY() float Yaw = 0;
	float Smoothed = 0;
	float Twice() const { return Yaw * 2; }
};

USTRUCT() struct FKept { GENERATED_BODY()  UPROPERTY() FAim In; };

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FAim Aim;
	UPROPERTY() float Yaw = 0;
	UPROPERTY() FKept Kept;
	UPROPERTY() TArray<FAim> All;
	SIMULATE() void Reads(const FAim& In)
	{
		Yaw = In.Smoothed;
		Yaw = In.Twice();
		Yaw = In.Pitch;
		Yaw = Aim.Yaw;
		In.Yaw = 1;
		Raise(In.Yaw);
		Aim = In;
		Session::SetInput(In);
		FAim Mine;
		Takes(FAim{.Yaw = 1});
		Kept.In = In;
		All.Add(In);
	}
	SIMULATE() void Changes(FAim& In) { }
	SIMULATE() void Two(const FAim& A, const FAim& B) { }
	SIMULATE() void Beside(float DeltaSeconds, const FAim& In) { }
	ON(PlayerJoined) void Joined(FPlayerID Who, const FAim& In) { }
	ON(Told) void Told(const FTold& E, const FAim& In) { Match::Send(FTold{.By = 1}); }
	ON(Pushed) void Pushed(const FPushed& E, const FAim& In, float By) { Charge(In); }
	COMMAND(WithOwnership) void Turn(const FAim& In) { }
	FMatchTask Charge(FAim In) { co_await Match::Wait(1); }
	FAim Gives() { return Aim; }
	void Takes(const FAim& In) { Gives(); }
	void Raise(float& By) { By += 1; }
};
