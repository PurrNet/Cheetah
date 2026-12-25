#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class UPack : public USimulatedComponent
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Held = 0;
	SIMULATE() void Look() { if (ComponentHasTag(TEXT("Red"))) Held++; }
};

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TSubclassOf<AWrong> Kind;
	UPROPERTY() TObjectPtr<UPack> Pack;
	UPROPERTY() TArray<int32> Numbers;

	SIMULATE() void Finds()
	{
		TArray<AActor*> Found;
		UGameplayStatics::GetAllActorsOfClass(this, Kind, Found);
		UGameplayStatics::GetAllActorsOfClass(this, ACharacter::StaticClass(), Found);
		UGameplayStatics::GetAllActorsOfClass(this, UPack::StaticClass(), Found);
		UGameplayStatics::GetAllActorsOfClass(this, AWrong::StaticClass(), Numbers);
		UGameplayStatics::GetAllActorsWithTag(this, Found);
		for (TActorIterator<ACharacter> It(GetWorld()); It; ++It) Numbers.Add(1);
	}
	SIMULATE() void Asks()
	{
		if (ActorHasTag(5)) return;
		if (Pack->ComponentHasTag(TEXT("Red"))) return;
		const bool bOrder = FName(TEXT("a")).FastLess(TEXT("b"));
		const FName One = TEXT("One");
		const FString Text = One.GetPlainNameString();
		const FName Two(TEXT("Two"), 3, 4);
	}
};
