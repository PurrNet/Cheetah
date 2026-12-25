#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Hero.generated.h"

UCLASS()
class ALocalHud : public AActor
{
	GENERATED_BODY()
public:
	COMMAND(Dev, Local) UFUNCTION() static void SetLabel(const FString& Text, bool bOn);
	static FString LastLabel;
};

constexpr float TopSpeed = 900.0f;

UENUM(BlueprintType)
enum class EStance : uint8 { Standing, Running UMETA(DisplayName = "Run"), Down = 5 };

USTRUCT(BlueprintType)
struct FPouch
{
	GENERATED_BODY()
	UPROPERTY() int32 Coins = 2;
	UPROPERTY() FVector From = FVector(1, 0, 0);
};

USTRUCT()
struct FDamage : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY() int32 Amount = 0;
	UPROPERTY() class AHero* From = nullptr;
};

USTRUCT()
struct FRoundOver : public FMatchEvent { GENERATED_BODY()  UPROPERTY() int32 Round = 0; };

/** What has a place and goes away. */
UCLASS(Abstract)
class ATimed : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) int32 Life = 40;

	SIMULATE() void Age();
	bool IsOld() const { return Life < 10; }
};

UCLASS()
class PURRTEST_API ABullet : public ATimed
{
	GENERATED_BODY()

public:
	ABullet() { Speed = 2000; }

	UPROPERTY(EditAnywhere, meta = (ClampMin = "0")) float Speed = 1600;
	UPROPERTY() TObjectPtr<AHero> Shooter;

	SIMULATE(After = ATimed::Age)
	void Fly();
};

UCLASS()
class PURRTEST_API AHero : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AHero();

	static constexpr int32 FullHealth = 3;

	UPROPERTY(EditAnywhere, Category = "Hero") float Speed = 600;
	UPROPERTY() int32 Hp = FullHealth;
	UPROPERTY() double Walked = 0.0;
	UPROPERTY() EStance Stance = EStance::Standing;
	UPROPERTY() FPouch Pouch;
	UPROPERTY() TArray<int32> Hits;
	UPROPERTY() TArray<FVector> Trail;
	UPROPERTY() FString Title = TEXT("Hero");
	UPROPERTY() AHero* Rival = nullptr;
	UPROPERTY() uint8 bReady : 1;
	UPROPERTY() FQuat Aim;
	UPROPERTY(VisibleAnywhere) TObjectPtr<class UStaticMeshComponent> Mesh; // This machine's: Unreal keeps it
	UPROPERTY(EditAnywhere) TSubclassOf<AActor> Corpse;

	SIMULATE(WithOwner) void Move();
	SIMULATE(After = Move) void Count();
	ON(Spawned) void Setup();
	ON(Damage) void Hurt(const FDamage& D);
	ON(RoundOver) void Reset();
	ON(PlayerJoined) void Joined(FPlayerID Player);
	ON(PlayerJoined) void Resume(FPlayerID Player, bool bRejoined);
	ON(Damage, Local) UFUNCTION() void ShowHit(const FDamage& D);
	ON(Damage, Local, Verified) UFUNCTION() void Score(const FDamage& D);
	ON(PlayerJoined, Local) UFUNCTION() void Greet(FPlayerID Player);
	ON(PlayerJoined, Local) UFUNCTION() void WelcomeBack(FPlayerID Player, bool bRejoined);
	ON(RoundOver, Local, Verified, WithOwner) UFUNCTION() void EndRound();
	COMMAND(WithSender) void Restart(FPlayerID Sender, int32 Health);
	COMMAND(WithOwnership, Secret, Dev) void SetTitle(const FString& To);
	COMMAND(Dev, Local) UFUNCTION() void SetFov(float Value);
	VIEW_CALL() UFUNCTION() void PlayHit(int32 Amount, AHero* From, const FString& Said, int32 Times = 2);
	VIEW_CALL(Verified) UFUNCTION() void PlayScore(int32 Amount);
	VIEW_CALL() UFUNCTION() static void Rang(int32 Amount);

	virtual void Tick(float DeltaSeconds) override;

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

	// This machine's: what its handlers heard
	float LocalFov = 0;
	int32 Seen = 0, Scored = 0, Rounds = 0, Greeted = 0;
	AHero* HitBy = nullptr;
	bool bBegan = false;
	static int32 Ended;
	// ...and what simulated code called of its VIEW_CALLs
	int32 Played = 0, PlayedSure = 0;
	AHero* PlayedBy = nullptr;
	FString PlayedSaid;
	static int32 Rings;

private:
	void Heal(int32 By);
	bool IsDown() const { return Hp <= 0; }
	float Reach(float Scale) const;
	void Push(const FVector& By);

	class UTextRenderComponent* Label = nullptr;
	TMap<FName, TFunction<void(int32)>> Anything;
	float Flash = 0;
};
