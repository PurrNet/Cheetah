// Blueprint Interfaces as the plugin writes them (PurrGraphInterfaces.cpp): one with an event, a function of one output and
// one of two, and the Blueprints that have it, call it, send it a Message and show it
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"

UINTERFACE() class UBPI_Use_C : public UInterface
{
	GENERATED_BODY()
};
class IBPI_Use_C
{
	GENERATED_BODY()
public:
	UFUNCTION(BlueprintNativeEvent) void Glow(int32 Times);
	UFUNCTION(BlueprintNativeEvent) void Look(int32 At, int32& Left, FString& Says);
	UFUNCTION(BlueprintNativeEvent) int32 Price(const FString& Coin) const;
	UFUNCTION(BlueprintNativeEvent) void Use(ASimulatedActor* By, int32 Times);
};
UCLASS() class ABP_Door_C : public ASimulatedActor, public IBPI_Use_C
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Uses;
	VIEW_CALL() UFUNCTION() virtual void Glow_Implementation(int32 Times) override;
	virtual void Look_Implementation(int32 At, int32& Left, FString& Says) override
	{
		Left = (Uses - At);
		Says = TEXT("a door");
		return;
	}
	virtual int32 Price_Implementation(const FString& Coin) const override
	{
		return (Coin == TEXT("gold") ? 2 : 9);
	}
	virtual void Use_Implementation(ASimulatedActor* By, int32 Times) override
	{
		Uses = (Uses + Times);
	}
	virtual void Open(int32 Much)
	{
		Uses = (Uses + Much);
	}
};
UCLASS() class ABP_Gate_C : public ABP_Door_C
{
	GENERATED_BODY()
public:
	virtual void Use_Implementation(ASimulatedActor* By, int32 Times) override
	{
		Super::Use_Implementation(By, (Times * 2));
	}
	virtual void Open(int32 Much) override
	{
		Super::Open((Much * 100));
	}
};
UCLASS() class ABP_Post_C : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Kept;
};
UCLASS() class ABP_Hand_C : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TScriptInterface<IBPI_Use_C> Held;
	UPROPERTY() TArray<ASimulatedActor*> All;
	SIMULATE() void SimulatedTick()
	{
		int32 Kept1;
		int32 Kept2;
		FString Kept3;
		TScriptInterface<IBPI_Use_C> Kept4;
		TArray<ASimulatedActor*> Kept5;
		if ((Match::Tick() == 2))
		{
			for (int32 Index1 = 0; Index1 < (All).Num(); Index1++)
			{
				ASimulatedActor* const Item1 = All[Index1];
				IBPI_Use_C::Execute_Use(Item1, this, 3);
				Kept1 = IBPI_Use_C::Execute_Price(Item1, TEXT("gold"));
				if (UKismetSystemLibrary::DoesImplementInterface(Item1, UBPI_Use_C::StaticClass()))
				{
					IBPI_Use_C::Execute_Look(Item1, 1, Kept2, Kept3);
				}
				else
				{
					Kept2 = 0;
					Kept3 = FString();
				}
				UE_LOG(LogTemp, Display, TEXT("%s"), *(FString::FromInt(Kept1) + TEXT(" ") + FString::FromInt(Kept2) + TEXT(" ") + Kept3));
				IBPI_Use_C::Execute_Glow(Item1, 4);
				Kept4 = Cast<IBPI_Use_C>(Item1);
				if (Kept4)
				{
					Held = Kept4;
				}
			}
			IBPI_Use_C::Execute_Use(Held.GetObject(), nullptr, 1);
			UE_LOG(LogTemp, Display, TEXT("%s"), *FString::FromInt(IBPI_Use_C::Execute_Price(Held.GetObject(), TEXT("tin"))));
			if (IsValid((Held).GetObject()))
			{
				if (ABP_Door_C* Is = Cast<ABP_Door_C>((Held).GetObject()))
				{
					Is->Open(1);
					UE_LOG(LogTemp, Display, TEXT("%d uses"), Is->Uses);
				}
			}
			Held = this;
			UE_LOG(LogTemp, Display, TEXT("%s"), (IsValid((Held).GetObject()) ? TEXT("held") : TEXT("nothing")));
			UGameplayStatics::GetAllActorsWithInterface(this, UBPI_Use_C::StaticClass(), Kept5);
			UE_LOG(LogTemp, Display, TEXT("%d have it"), (Kept5).Num());
		}
	}
};
