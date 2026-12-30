#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Painter.generated.h"

// FLinearColor and FColor, kept, given, sent, changed and asked. The editor test calls Work on an Actor no match has, where
// Unreal itself answers, and holds each line the match writes to it (CheckSaid in PurrBlueprintTest.cpp)
// One that is a color, with more to it
USTRUCT()
struct FLacquer : public FLinearColor
{
	GENERATED_BODY()

	UPROPERTY() float Gloss = 0.5f;
};

USTRUCT()
struct FCoat
{
	GENERATED_BODY()

	UPROPERTY() FLinearColor Base = FLinearColor(0.25f, 0.5f, 0.75f);
	UPROPERTY() FColor Trim = FColor(10, 20, 30);
	UPROPERTY() float Gloss = 0.5f;
};

USTRUCT()
struct FSplashed : public FMatchEvent
{
	GENERATED_BODY()

	UPROPERTY() FLinearColor With = FLinearColor(0, 0, 0, 0);
};

UCLASS()
class APainter : public ASimulatedActor
{
	GENERATED_BODY()
public:
	static const FLinearColor House;

	UPROPERTY() TArray<FString> Said;
	UPROPERTY() FLinearColor Wall = FLinearColor::White;
	UPROPERTY() FLinearColor Bare;
	UPROPERTY() FColor Door = FColor::Orange;
	UPROPERTY() TArray<FLinearColor> Pots;
	UPROPERTY() TArray<FColor> Tins;
	UPROPERTY() FCoat Coat;
	UPROPERTY() FTransform Hung;

	SIMULATE() void Step()
	{
		if (Said.Num() > 0) return;
		Work();
		for (const FString& One : Said) { UE_LOG(LogTemp, Display, TEXT("%s"), *One); }
		FSplashed Splash;
		Splash.With = House;
		Match::Send(Splash);
		Flash(House, FColor::Emerald);
	}
	ON(Splashed) void Splashed(const FSplashed& Splash)
	{
		Coat.Base = Splash.With;
		UE_LOG(LogTemp, Display, TEXT("splashed with %s"), *Coat.Base.ToString());
	}
	ON_CHANGED(Wall) void Repainted(const FLinearColor& Was, const FLinearColor& Is) { UE_LOG(LogTemp, Display, TEXT("from %s to %s"), *Was.ToString(), *Is.ToString()); }
	COMMAND(WithSender) void Paint(FPlayerID Sender, FLinearColor To, FColor Edge, const TArray<FColor>& All, const FTransform& At)
	{
		Wall = To;
		Door = Edge;
		Tins = All;
		Hung = At;
	}
	VIEW_CALL() UFUNCTION() void Flash(FLinearColor With, const FColor& Edge);
	void Work();

	FLinearColor Flashed; // This machine's
	FColor FlashedEdge;

private:
	void Kept();
	void Sums();
	void Hues();
	void Bytes();
	void Library();
	void Tint(FLinearColor& What, float By) const { What *= By; }
	void Say(const TCHAR* What, float Number) { Said.Add(FString::Printf(TEXT("%s %.7f"), What, Number)); }
	void Say(const TCHAR* What, const FLinearColor& C) { Said.Add(FString::Printf(TEXT("%s %.7f %.7f %.7f %.7f"), What, C.R, C.G, C.B, C.A)); }
	void Say(const TCHAR* What, const FColor& C) { Said.Add(FString::Printf(TEXT("%s %d %d %d %d"), What, C.R, C.G, C.B, C.A)); }
	void Say(const TCHAR* What, const FString& Is) { Said.Add(FString::Printf(TEXT("%s '%s'"), What, *Is)); }
	void Say(const TCHAR* What, bool bIt) { Said.Add(FString::Printf(TEXT("%s %s"), What, bIt ? TEXT("yes") : TEXT("no"))); }
};
