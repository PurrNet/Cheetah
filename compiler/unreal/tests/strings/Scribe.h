#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Scribe.generated.h"

UENUM()
enum class EMood : uint8 { Calm, Angry };

// FString's own methods in the match. The editor test calls Work on an Actor no match has, where Unreal itself answers,
// and holds each line the match writes to it (CheckStrings in PurrBlueprintTest.cpp)
UCLASS()
class AScribe : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TArray<FString> Said;
	UPROPERTY() FString Line = TEXT("  Give:Sword:3  ");
	UPROPERTY() int32 Where = 0;
	UPROPERTY() EMood Mood = EMood::Angry;
	UPROPERTY() FName Team = TEXT("ScribeRed");
	UPROPERTY() FName Nobody;
	UPROPERTY() TArray<FName> Marks;
	UPROPERTY() TMap<FName, int32> Held;
	static inline const FName Blue = TEXT("ScribeBlue");

	SIMULATE() void Step()
	{
		if (Said.Num() > 0) return;
		Work();
		for (const FString& One : Said) UE_LOG(LogTemp, Display, TEXT("%s"), *One);
	}
	void Work();
	void Formats(int32 N, float X, int64 Far);
	void Reads();
	void Changes();
	void Splits();
	void Letters();
	void Numbers();
	void Lists();
	void Nodes();
	void Names(FName Side);
	void Say(const FString& What) { Said.Add(What); }
	void Is(const TCHAR* What, bool bIt) { Said.Add(FString::Printf(TEXT("%s: %s"), What, bIt ? TEXT("yes") : TEXT("no"))); }
};
