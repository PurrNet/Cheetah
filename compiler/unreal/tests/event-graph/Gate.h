// What a Blueprint's Event Tick touches, as the plugin writes it (PurrGraphShown.cpp): each line that isn't fine is refused
#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "Gate.generated.h"

UCLASS()
class AGate : public ASimulatedActor
{
	GENERATED_BODY()

public:
	UPROPERTY() int32 Hp = 10;
	UPROPERTY() TMap<int32, int32> Keys;
	UPROPERTY() FTimerHandle Opening;
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;

	ON(Spawned) void Start();
	void Open();
	COMMAND(WithSender) void Ask(FPlayerID Sender);
	UFUNCTION(BlueprintCallable) void Heal();
	UFUNCTION(BlueprintCallable) int32 Left() const;

	virtual void Tick(float DeltaSeconds) override;
};

inline void AGate::Start()
{
	GetWorldTimerManager().SetTimer(Opening, this, &AGate::Open, 1);
}

inline void AGate::Open()
{
	Hp--;
	Body->AddForce(FVector(0, 0, 1));
	Keys.Add(Hp, Left());
}

inline void AGate::Ask(FPlayerID Sender)
{
	Heal();
}

inline void AGate::Heal()
{
	Hp = 10;
}

inline int32 AGate::Left() const
{
	return Hp;
}

inline void AGate::Tick(float DeltaSeconds)
{
	SetActorTransform(FTransform());
	Ask(FPlayerID());
}

UCLASS() class BP_Gate_1234abcd : public AGate
{
	GENERATED_BODY()
public:
	UPROPERTY() int32 Uses;
	int32 Shown;
	UPROPERTY() FTimerHandle Timer_Close;
	ON(Spawned) void OnSpawned()
	{
		GetWorldTimerManager().SetTimer(Timer_Close, this, &BP_Gate_1234abcd::Close, 1, false);
	}
	void Close()
	{
		Uses = Uses + 1;
	}
	void PurrEventGraph()
	{
		Shown = 0; // Fine
		Uses = 0;
		AGate* It1 = nullptr; It1->Hp = 0;
		It1->Keys = 0;
		Ask(); // Fine: it's sent
		Left(); // Fine
		Heal();
		Close();
		Timer_Close.IsValid();
		BP_Gate_1234abcd* It2 = nullptr; It2->Timer_Close.IsValid();
		Body->AddForce();
		AGate* It3 = nullptr; It3->Body->SetMass();
		SetActorLocation();
		TeleportTo();
		AGate* It4 = nullptr; It4->Destroy();
		SetLifeSpan(0);
		GetLifeSpan();
	}
};
