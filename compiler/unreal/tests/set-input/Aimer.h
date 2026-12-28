#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Aimer.generated.h"

class AAimer;
class UInputAction;

UENUM() enum class EAimStance : uint8 { Stand, Crouch };

USTRUCT() struct FAimLean { GENERATED_BODY()  UPROPERTY() float Left = 0;  UPROPERTY() float Right = 0; };

// The player's input, which plain code sets with Session::SetInput
USTRUCT(BlueprintType)
struct FAimInput : public FMatchInput
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite, Category = "Aim") float Yaw = 0;
	UPROPERTY() FVector2D Move = FVector2D::ZeroVector;
	UPROPERTY() FRotator View = FRotator::ZeroRotator;
	UPROPERTY(BlueprintReadWrite, Category = "Aim", meta = (DontExtrapolate)) bool bFire = false;   // Let go at once in a guess
	UPROPERTY() EAimStance Stance = EAimStance::Stand;
	UPROPERTY() FAimLean Lean;
	UPROPERTY(meta = (Absolute)) TObjectPtr<AAimer> Target;    // Kept while a guess goes on
	UPROPERTY(meta = (Accumulate)) FRotator Turn = FRotator::ZeroRotator; // Added up until a tick takes it
	UPROPERTY(meta = (Accumulate)) bool bTap = false;
	float Smoothed = 0;                          // This machine's: no UPROPERTY
	float Sideways() const { return Move.X + Lean.Left; }
};

USTRUCT() struct FPushed : public FMatchEvent { GENERATED_BODY()  UPROPERTY() float By = 0; };

UCLASS()
class AAimer : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<UInputAction> JumpAction;
	UPROPERTY() FAimInput Aim;                        // Plain code fills it, so it's this machine's
	UPROPERTY() float Facing = 0;
	UPROPERTY() int32 Shots = 0;
	UPROPERTY() bool bCrouched = false;
	UPROPERTY() AAimer* Mark = nullptr;

	virtual void Tick(float DeltaSeconds) override;

	SIMULATE(WithOwner) void Walk(const FAimInput& In);
	SIMULATE(WithOwner, After = Walk) void Look(FAimInput In);
	SIMULATE() virtual void Act(const FAimInput& In);
	ON(PlayerJoined) void Take(FPlayerID Who) { GiveOwnership(Who); }
	ON(Spawned) void Begin(const FAimInput& In);
	ON(Pushed) void Push(const FAimInput& In, const FPushed& E);
	void Turn(const FAimInput& In, float Speed);
	void Follow(const FAimInput& In);
	float Wish(const FAimInput& In) const { return In.Sideways(); }
};

UCLASS()
class AQuickAimer : public AAimer
{
	GENERATED_BODY()
public:
	virtual void Act(const FAimInput& In) override;
};

UCLASS()
class USteering : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() float Wheel = 0;
	// Named as a Blueprint's is, beside Input:: itself
	SIMULATE(WithOwner) void Steer(const FAimInput& Input) { Wheel = Input::IsKeyDown(EKeys::W) ? 0.0f : Input.View.Yaw; }
};
