#pragma once
#include "Simulated.h"

UCLASS()
class APurse : public ASimulatedActor
{
	GENERATED_BODY()
public:
	APurse();
	UPROPERTY() int32 Gold = 0;
	UPROPERTY() TArray<int32> Coins;
	UPROPERTY() TObjectPtr<APurse> Other;
	float Shine = 0;
	int32 Shown = 0;

	SIMULATE() void Earn();
	void Take(int32 Coin);

	// Nothing the match runs calls these
	void Spend(int32 Coin);
	void Give(APurse* To, int32 Coin);
	void Throw();
	static void Rob(APurse* Of);
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Landed(const FHitResult& Hit) override;

	// These change nothing of the match's, or set what the Actor starts with
	void Glow(float By);
	int32 Worth() const { return Gold + Coins.Num(); }
	void Ask();
	void Fill();
	void Start(int32 Coin);
	virtual void OnConstruction(const FTransform& Transform) override;
	UFUNCTION(CallInEditor) void Sort();
	COMMAND(WithOwnership) void Buy(int32 Coin);
};

UENUM()
enum class EGait : uint8 { Stand, Walk };

// A machine and a tree that nothing runs, so nothing runs what they name either
UCLASS()
class AIdler : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() EGait Gait = EGait::Stand;
	UPROPERTY() int32 Steps = 0;
	void Walk() { Steps++; }
	EBehaviorStatus Think()
	{
		Steps--;
		return EBehaviorStatus::Success;
	}
	static inline const TStateMachine<AIdler, EGait> Feet = TStateMachine(&AIdler::Gait).State(EGait::Walk, nullptr, &AIdler::Walk);
	static inline const TBehaviorTree<AIdler> Mind = TBehaviorTree<AIdler>::Selector(&AIdler::Think);
};

// Nor does anything here: a constructor in the header calls Hold, and nothing calls the tree's Reset
UCLASS()
class ABag : public ASimulatedActor
{
	GENERATED_BODY()
public:
	explicit ABag(const FObjectInitializer& With) : Super(With) { Hold(4); }
	UPROPERTY() int32 Held = 0;

	SIMULATE() void Think() { Brain.Run(this); }
	EBehaviorStatus Grow()
	{
		Held++;
		return EBehaviorStatus::Success;
	}
	static inline const TBehaviorTree<ABag> Brain = TBehaviorTree<ABag>::Selector(&ABag::Grow);

private:
	void Hold(int32 Count) { Held = Count; }
};
