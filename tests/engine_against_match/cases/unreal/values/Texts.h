#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Texts.generated.h"

// Text: how numbers are written, and what a game does with a name
UCLASS()
class ATexts : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() FString Numbers = TEXT("");
	UPROPERTY() FString Floats = TEXT("");
	UPROPERTY() FString Sanitized = TEXT("");
	UPROPERTY() FString Vector = TEXT("");
	UPROPERTY() FString Cased = TEXT("");
	UPROPERTY() FString Parts = TEXT("");
	UPROPERTY() FString Cut = TEXT("");
	UPROPERTY() FString Clock = TEXT("");
	UPROPERTY() int32 Read = 0;
	UPROPERTY() float ReadFloat = 0;
	UPROPERTY() int32 Long = 0;
	UPROPERTY() int32 At = 0;
	UPROPERTY() bool bSame = false;
	UPROPERTY() bool bSameCase = false;
	UPROPERTY() bool bBegins = false;

	SIMULATE() void Work()
	{
		Ticks++;
		const float X = (Ticks - 30) * 1.37f;
		const int32 N = (Ticks - 30) * 123;
		Numbers = FString::Printf(TEXT("%d|%5d|%-5d|%05d|%x|%s"), N, N, N, N, Ticks, *FString::FromInt(N));
		Floats = FString::Printf(TEXT("%.2f|%8.3f|%.0f|%f"), X, X, X, X * 0.5f);
		Sanitized = FString::SanitizeFloat(X * 0.5f);
		Vector = FVector(X, N, 0.5f).ToString();
		const FString Name = FString::Printf(TEXT("Player %d of the Red Team"), Ticks);
		Cased = Name.ToUpper() + Name.ToLower();
		TArray<FString> Words;
		Name.ParseIntoArray(Words, TEXT(" "));
		Parts = FString::Join(Words, TEXT("-")) + FString::FromInt(Words.Num());
		Cut = Name.Left(4) + TEXT("|") + Name.Right(4) + TEXT("|") + Name.Mid(7, 5) + TEXT("|") + Name.Replace(TEXT("Red"), TEXT("Blue")) + TEXT("|") + Name.LeftChop(3) + TEXT("|") + (TEXT("  ") + Name + TEXT(" ")).TrimStartAndEnd();
		Clock = FString::Printf(TEXT("%02d:%02d"), Ticks * 7 / 60, Ticks * 7 % 60);
		Read = FCString::Atoi(*FString::Printf(TEXT("%d apples"), N));
		ReadFloat = FCString::Atof(*FString::Printf(TEXT("%.3f"), X));
		Long = Name.Len();
		At = Name.Find(TEXT("red"));
		bSame = Name == TEXT("player 9 OF the red team");
		bSameCase = Name.Equals(TEXT("player 9 OF the red team"), ESearchCase::CaseSensitive);
		bBegins = Name.StartsWith(TEXT("player 1"));
	}
};
