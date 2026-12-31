#pragma once
#include "Simulated.h"

UENUM() enum class ETone : uint8 { Low, High };

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FString Name;
	UPROPERTY() int32 Count = 0;
	UPROPERTY() float Speed = 0;
	UPROPERTY() ETone Tone = ETone::Low;
	UPROPERTY() TArray<int32> Numbers;

	SIMULATE() void Formats()
	{
		FString Text = FString::Printf(TEXT("%f"), Count);
		Text = FString::Printf(TEXT("%d"), Speed);
		Text = FString::Printf(TEXT("%d"), *Name);
		Text = FString::Printf(TEXT("%s"), Count);
		Text = FString::Printf(TEXT("%s"), Speed);
		Text = FString::Printf(TEXT("%d"), Tone);
		Text = FString::Printf(TEXT("%c"), *Name);
		Text = FString::Printf(TEXT("%*d"), 5, Count);
		Text = FString::Printf(TEXT("%g"), Speed);
		Text = FString::Printf(TEXT("%p"), this);
		Text = FString::Printf(TEXT("%.99f"), Speed);
		Text = FString::Printf(TEXT("%d %d"), Count);
		Text = FString::Printf(TEXT("%d"), Count, Count);
		Text = FString::Printf(*Name);
	}
	SIMULATE() void Letters()
	{
		Name[0] = TEXT('a');
		const TCHAR Two = TEXT("ab");
		const TCHAR One = 'ab';
		Name = TEXT("\a");
		Name = TEXT("a1,2,3,4 b"); // Two characters of the lowering's own, written as they are
		Name += Count;
	}
	SIMULATE() void Calls()
	{
		Name = Name.GetCharArray();
		Name = Name.Mid(1).Encode();
		const bool bHas = Name.Contains(TEXT("a"), Count);
		const int32 At = Name.Find(TEXT("a"), ESearchCase::IgnoreCase, Count);
		Name = FString::SanitizeFloat(Speed, Count);
		Name = FString::Join(Numbers, TEXT(","));
		Name = FString::FromHexBlob(nullptr, 0);
		Name = LexToString(Tone);
		LexFromString(Name, TEXT("5"));
		Count = FCString::Strlen(*Name);
		Name = UKismetStringLibrary::ToUpper(Name);
		Count = FChar::IsVowel(Name[0]);
		Name.FindChar(TEXT('a'), Speed);
		Name = FText::AsNumber(Count).ToString();
		Name = FDateTime::Now().ToString();
	}
};
