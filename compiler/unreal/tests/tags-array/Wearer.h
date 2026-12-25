// Tags as the array they are, and tags worked out as the match plays
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Kismet/GameplayStatics.h"
#include "Wearer.generated.h"

UCLASS()
class AWearer : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere) FName Hunts = TEXT("Rabbit");
	UPROPERTY() int32 Round = 0;

	ON(EarlySpawned) void Made()
	{
		if (Tags.Num() > 2) Say(TEXT("made with"));
	}

	SIMULATE() void Work()
	{
		Round++;
		if (Hunts.IsNone()) return;
		if (Round == 1)
		{
			Say(TEXT("begins with"));
			TArray<AActor*> Prey;
			UGameplayStatics::GetAllActorsWithTag(this, Hunts, Prey);
			UE_LOG(LogTemp, Display, TEXT("%d to hunt, %d with none, %s"), Prey.Num(), ActorHasTag(NAME_None) || ActorHasTag(Nothing), *FName(TEXT("Den"), Round + 2).ToString());
			for (AActor* One : Prey) One->Tags.Remove(Hunts);
			Tags.Add(FName(*FString::Printf(TEXT("Team%d"), Round)));
			Tags.Add(TEXT("TEAM1"));
			Tags.AddUnique(TEXT("team1"));
		}
		if (Round == 2)
		{
			Say(TEXT("then"));
			AWearer* Pup = Match::Spawn<AWearer>(FVector::ZeroVector);
			Pup->Hunts = NAME_None;
			Pup->Tags.Add(TEXT("Pup"));
			Pup->Tags.Add(Tags[0]);
			Tags.RemoveSingle(TEXT("Team1"));
			Tags.Sort([](const FName& A, const FName& B) { return A.LexicalLess(B); });
		}
		if (Round == 4)
		{
			Say(TEXT("sorted"));
			TArray<AActor*> Prey;
			UGameplayStatics::GetAllActorsOfClassWithTag(this, AWearer::StaticClass(), Hunts, Prey);
			UE_LOG(LogTemp, Display, TEXT("%d left to hunt, a pup's %d"), Prey.Num(), ActorHasTag(TEXT("Pup")));
			Tags.Empty();
			Tags = { TEXT("New") };
			Say(TEXT("last"));
		}
	}

	void Say(const TCHAR* What)
	{
		FString All;
		for (const FName& One : Tags) All += One.ToString() + TEXT(" ");
		UE_LOG(LogTemp, Display, TEXT("%s %s"), What, *All);
	}

	UPROPERTY() FName Nothing;
};
