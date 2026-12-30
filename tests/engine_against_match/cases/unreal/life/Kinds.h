#pragma once

#include "CoreMinimal.h"
#include "Made.h"
#include "Simulated.h"
#include "Kinds.generated.h"

// Classes that derive from each other, whose methods the last of them says
UCLASS()
class AAnimal : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AAnimal() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY(EditAnywhere) TObjectPtr<ABook> Book;
	UPROPERTY(EditAnywhere) int32 Legs = 4;
	UPROPERTY(EditAnywhere) float Pace = 10;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() float Ran = 0;

	ON(Spawned) virtual void Born() { if (Book) Book->Say(TEXT("animal")); }
	SIMULATE() virtual void Live()
	{
		Ticks++;
		Ran += Pace * Speed();
		if (Book && Ticks < 4) Book->Say(Sound());
	}
	virtual float Speed() const { return 1; }
	virtual FString Sound() const { return TEXT("..."); }
	static int32 LegsOf(const AAnimal* One) { return One ? One->Legs : 0; }
};

UCLASS()
class ADog : public AAnimal
{
	GENERATED_BODY()
public:
	ADog() { Pace = 25; }
	UPROPERTY() int32 Barks = 0;
	virtual void Born() override
	{
		Super::Born();
		if (Book) Book->Say(TEXT("dog"));
	}
	virtual void Live() override
	{
		if (Book && Ticks < 3) Book->Say(TEXT("before"));
		Super::Live();
		Barks++;
	}
	virtual float Speed() const override { return 2 * Super::Speed(); }
	virtual FString Sound() const override { return TEXT("woof"); }
};

UCLASS()
class APuppy : public ADog
{
	GENERATED_BODY()
public:
	APuppy() { Legs = 3; }
	virtual float Speed() const override { return Super::Speed() + 0.5f; }
	virtual FString Sound() const override { return Super::Sound() + TEXT("!"); }
	// ...and one of its own, after its parents'
	SIMULATE() void Play() { if (Book && Ticks < 4) Book->Say(TEXT("plays")); }
};

// Looks at them as what they might be
UCLASS()
class AKeeper : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<AAnimal>> All;
	UPROPERTY() FString Sees = TEXT("");
	UPROPERTY() int32 Legs = 0;
	SIMULATE() void Look()
	{
		Sees = TEXT("");
		Legs = 0;
		for (const AAnimal* One : All)
		{
			if (Cast<APuppy>(One)) Sees += TEXT(" puppy");
			else if (Cast<ADog>(One)) Sees += TEXT(" dog");
			else Sees += TEXT(" animal");

			Legs += AAnimal::LegsOf(One);
		}
	}
};

// A part with code of its own, on an Actor with its own: which goes first
UCLASS(meta = (BlueprintSpawnableComponent))
class UPart : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY(EditAnywhere) TObjectPtr<ABook> Book;
	UPROPERTY() int32 Ticks = 0;
	ON(Spawned) void Begin() { if (Book) Book->Say(FString::Printf(TEXT("part%d begins"), Number)); }
	SIMULATE() void Go()
	{
		Ticks++;
		if (Book && Ticks < 4) Book->Say(FString::Printf(TEXT("part%d"), Number));
	}
};

UCLASS(meta = (BlueprintSpawnableComponent))
class UOtherPart : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<ABook> Book;
	UPROPERTY() int32 Ticks = 0;
	ON(Spawned) void Begin() { if (Book) Book->Say(TEXT("other begins")); }
	SIMULATE() void Go()
	{
		Ticks++;
		if (Book && Ticks < 4) Book->Say(TEXT("other"));
	}
};

UCLASS()
class AWhole : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AWhole()
	{
		First = CreateDefaultSubobject<UPart>(TEXT("First"));
		First->Number = 1;
		Second = CreateDefaultSubobject<UOtherPart>(TEXT("Second"));

	}
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPart> First;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UOtherPart> Second;
	UPROPERTY(EditAnywhere) TObjectPtr<ABook> Book;
	UPROPERTY() int32 Ticks = 0;
	ON(Spawned) void Begin() { if (Book) Book->Say(TEXT("whole begins")); }
	SIMULATE() void Go()
	{
		Ticks++;
		if (Book && Ticks < 4) Book->Say(TEXT("whole"));
	}
	SIMULATE() void GoOn() { if (Book && Ticks < 4) Book->Say(TEXT("whole on")); }
	SIMULATE(After = Stages::Physics) void GoLate() { if (Book && Ticks < 4) Book->Say(TEXT("whole late")); }
};
