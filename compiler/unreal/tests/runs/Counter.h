#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Counter.generated.h"

UENUM(BlueprintType)
enum class EStep : uint8 { First, Second, Last = 7, Never UMETA(Hidden) };

USTRUCT(BlueprintType)
struct FPoke : public FMatchEvent
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite, Category = "Poke") int32 By = 1;
	UPROPERTY(BlueprintReadWrite, Category = "Poke") FString Why = TEXT("none");
};

// A command's value: a bool between an int and an enum, so its parts lie where C lays them
USTRUCT(BlueprintType)
struct FAim
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadWrite, Category = "Aim") FVector At = FVector::ZeroVector;
	UPROPERTY(BlueprintReadWrite, Category = "Aim") int32 Power = 0;
	UPROPERTY(BlueprintReadWrite, Category = "Aim") bool bHard = false;
	UPROPERTY(BlueprintReadWrite, Category = "Aim") EStep Step = EStep::First;
};

USTRUCT(BlueprintType)
struct FBell : public FMatchEvent { GENERATED_BODY()  UPROPERTY(BlueprintReadWrite, Category = "Bell") int32 Rung = 0; };

UCLASS()
class ABase : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Beats = 0;
	SIMULATE() void Beat();
	UFUNCTION(BlueprintCallable, Category = "Base") void Skip(int32 By) { Beats += By; }
	UFUNCTION(BlueprintCallable, Category = "Base") void Halves(int32 Of, int32& Half, int32& Rest) { Half = Of / 2; Rest = Of - Half; }
	UFUNCTION(BlueprintCallable, Category = "Base") void Thirds(int32 Of, int32& Third, int32& Rest) const { Third = Of / 3; Rest = Of - Third; }
	UPROPERTY() int32 Asked = 0;
	UPROPERTY() FPlayerID Asker;
	COMMAND(WithSender) UFUNCTION(BlueprintCallable, Category = "Base") void Ask(FPlayerID Sender, const TArray<int32>& All, EStep To);
};

UCLASS()
class AMark : public ABase
{
	GENERATED_BODY()
public:
	UPROPERTY(BlueprintReadWrite, Category = "Mark") int32 Poked = 10;
	UPROPERTY() FString Heard = TEXT("");
	UPROPERTY(EditAnywhere, Category = "Mark") TMap<FString, int32> Worth;
	ON(Poke) void Take(const FPoke& P);
	ON(Bell) void Ring(const FBell& B);
	void Nudge(const FVector& By);
	UFUNCTION(BlueprintCallable, Category = "Mark") int32 Spend(int32 Cost) { Poked -= Cost; return Poked; } // Changes the Mark, and says what is left
};

UCLASS()
class ACounter : public ABase
{
	GENERATED_BODY()
public:
	static constexpr float Half = 0.5f;
	UPROPERTY() AMark* Mark = nullptr;
	UPROPERTY() TArray<int32> Numbers;
	UPROPERTY() EStep Step = EStep::Last;
	ON(Spawned) void Start();
	UPROPERTY() ASimulatedActor* Whom = nullptr;
	UPROPERTY() FPlayerID By;
	UPROPERTY() FString Told;
	UPROPERTY(EditAnywhere) TSubclassOf<ABase> Thing;
	UPROPERTY() TArray<TSubclassOf<ABase>> Things;
	UPROPERTY() ABase* Made = nullptr;
	UPROPERTY() ABase* Named = nullptr;
	SIMULATE(After = Run) void Choose();
	SIMULATE(After = ABase::Beat) void Run();
	COMMAND(WithSender) void Tell(FPlayerID Sender, const TArray<int32>& All, EStep To, ASimulatedActor* Of, const FVector& At, bool bYes, float Share, const FString& Why);
	UPROPERTY() int32 Aimed = 0;
	COMMAND(WithSender) void Aim(FPlayerID Sender, const FAim& Where, int32 After);
	COMMAND(WithSender) void AimAll(FPlayerID Sender, const TArray<FAim>& All);

private:
	void Say(const FString& What, const FVector& V);
	int32 Sum(int32 From, int32 To) const;
	bool Done = false;
};
