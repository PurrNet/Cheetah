#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Made.generated.h"

// What Actors write down, in the order it happens
UCLASS()
class ABook : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Story = TEXT("");
	UPROPERTY() int32 Lines = 0;
	void Say(const FString& What)
	{
		Lines++;
		if (Lines < 60) Story += TEXT(" ") + What;
	}
};

// Is made as the match goes, and lives as it's told
UCLASS()
class ASpawnling : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ASpawnling() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY() TObjectPtr<ABook> Book;
	UPROPERTY(EditAnywhere) int32 Number = 0;
	UPROPERTY() int32 Power = 1;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 EndAt = -1;
	UPROPERTY() FVector From = FVector(0, 0, 0);

	ON(Spawned) void Begin()
	{
		Power = 7;
		From = GetActorLocation();
	}
	SIMULATE() void Live()
	{
		Ticks++;
		AddActorWorldOffset(FVector(0, 0, 1));
		if (Book && Ticks < 4) Book->Say(FString::Printf(TEXT("live%d"), Number));
		if (Ticks == EndAt)
		{
			Destroy();
			if (Book) Book->Say(TEXT("after"));
		}
	}
	SIMULATE() void LiveMore() { if (Book && Ticks < 4) Book->Say(FString::Printf(TEXT("more%d"), Number)); }
	ON(Destroyed) void End() { if (Book) Book->Say(FString::Printf(TEXT("end%d"), Number)); }
};

UENUM()
enum class EMakes : uint8 { One, ReadsIt, Three, Turned, InSpawned, DestroysSame, DestroysLater, KillsIt, KillsTwice, LifeSpan, Finds, Attached, KillsSelf };

UCLASS()
class AMaker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AMaker() { SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root"))); }
	UPROPERTY(EditAnywhere) TObjectPtr<ABook> Book;
	UPROPERTY(EditAnywhere) EMakes Does = EMakes::One;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() TObjectPtr<ASpawnling> Last;
	UPROPERTY() int32 Read = 0;
	UPROPERTY() int32 Many = 0;
	UPROPERTY() int32 LastTicks = 0;
	UPROPERTY() bool bThere = false;
	UPROPERTY() bool bValid = false;
	UPROPERTY() float Span = 0;

	ASpawnling* Make(int32 Number, const FVector& Off)
	{
		ASpawnling* Made = Match::Spawn<ASpawnling>(GetActorLocation() + Off);
		Made->Number = Number;
		Made->Book = Book;
		return Made;
	}
	ON(Spawned) void Begin() { if (Does == EMakes::InSpawned) Last = Make(1, FVector(50, 0, 0)); }
	SIMULATE() void Go()
	{
		Ticks++;
		if (Ticks == 5)
		{
			if (Does == EMakes::One || Does == EMakes::KillsIt || Does == EMakes::KillsTwice) Last = Make(1, FVector(50, 0, 0));
			if (Does == EMakes::ReadsIt)
			{
				Last = Make(1, FVector(50, 0, 0));
				Read = Last->Power * 100 + FMath::RoundToInt32(Last->From.Z - GetActorLocation().Z) + FMath::RoundToInt32(Last->GetActorLocation().X - GetActorLocation().X);
			}
			if (Does == EMakes::Three) for (int32 i = 1; i <= 3; i++) Last = Make(i, FVector(50 * i, 0, 0));
			if (Does == EMakes::Turned) Last = Match::Spawn<ASpawnling>(GetActorLocation() + FVector(10, 20, 30), FRotator(10, 20, 30));
			if (Does == EMakes::DestroysSame) { Last = Make(1, FVector(50, 0, 0)); Last->Destroy(); }
			if (Does == EMakes::DestroysLater) { Last = Make(1, FVector(50, 0, 0)); Last->EndAt = 6; }
			if (Does == EMakes::LifeSpan) { Last = Make(1, FVector(50, 0, 0)); Last->SetLifeSpan(0.3f); }
			if (Does == EMakes::Finds) { Make(1, FVector(50, 0, 0)); Make(2, FVector(100, 0, 0)); Read = Mine(); }
			if (Does == EMakes::Attached)
			{
				Last = Make(1, FVector(50, 0, 0));
				Last->AttachToActor(this, FAttachmentTransformRules::KeepWorldTransform);
			}
		}
		if (Does == EMakes::Attached && Ticks > 8) AddActorWorldRotation(FRotator(0, 3, 0));
		if (Ticks == 20)
		{
			if (Does == EMakes::KillsIt || Does == EMakes::KillsTwice) Last->Destroy();
			if (Does == EMakes::KillsTwice) Last->Destroy();
			if (Does == EMakes::KillsSelf) Destroy();
			if (Does == EMakes::Attached) Destroy();
		}
		bThere = Last != nullptr;
		bValid = IsValid(Last);
		if (IsValid(Last)) { LastTicks = Last->Ticks; Span = Last->GetLifeSpan() * 100; }
		if (Does == EMakes::Finds) Many = Mine();
	}
	SIMULATE() void GoOn() { if (Does == EMakes::KillsSelf && Book) Book->Say(FString::Printf(TEXT("on%d"), Ticks)); }
	// Of this one's, which are near it
	int32 Mine() const
	{
		int32 Out = 0;
		for (const ASpawnling* One : Match::FindAll<ASpawnling>()) if (FVector::Dist(One->GetActorLocation(), GetActorLocation()) < 1000) Out += One->Number;
		return Out;
	}
};

UCLASS()
class AMortal : public ASpawnling
{
	GENERATED_BODY()
public:
	AMortal() { InitialLifeSpan = 0.5f; }
	UPROPERTY() float Has = 0;
	SIMULATE() void Know() { Has = GetLifeSpan() * 100; }
};
