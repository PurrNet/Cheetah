#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Crate.generated.h"

// What changes another Actor by what that Actor has, on one line: it's read as it is while it's changed
UCLASS()
class ACrate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TObjectPtr<ACrate> Other;
	UPROPERTY() int32 Hp = 9;
	UPROPERTY() int32 Armor = 2;
	UPROPERTY() TArray<int32> Bag = {50, 6, 7};
	UPROPERTY() TMap<int32, int32> Worth;

	int32 Half() const { return Hp / 2; }
	void Hurt(int32 By) { Hp -= By; }
	void Put(const FVector& At, float Damping) { SetActorLocation(At); Body->SetLinearDamping(Damping); }

	ON(Spawned) void Change()
	{
		if (!Other) return;
		Other->Hp = Other->Hp - 1;
		Other->Hurt(Other->Armor);
		UE_LOG(LogTemp, Display, TEXT("9 - 1 - 2 is %d"), Other->Hp);
		Other->Hp = Other->Half();
		Other->Hp -= Other->Armor;
		Other->Bag[Other->Hp] = Other->Bag[0] + Other->Hp;
		Other->Bag.Add(Other->Hp);
		UE_LOG(LogTemp, Display, TEXT("%d in a bag of %d, whose second is %d"), Other->Hp, Other->Bag.Num(), Other->Bag[1]);
		Other->Bag.RemoveAt(Other->Hp);
		Other->Worth.Add(Other->Hp, Other->Armor);
		Other->Worth.FindOrAdd(Other->Hp)++;
		UE_LOG(LogTemp, Display, TEXT("%d left, worth %d"), Other->Bag.Num(), Other->Worth[1]);
		Other->SetActorLocation(Other->GetActorLocation() + FVector(0, 0, Other->Hp));
		UE_LOG(LogTemp, Display, TEXT("up to %.0f"), Other->GetActorLocation().Z);
		Other->Put(Other->GetActorScale3D(), Other->Body->GetLinearDamping() + 1);
		Other->Body->SetLinearDamping(Other->Body->GetLinearDamping() + 1);
		UE_LOG(LogTemp, Display, TEXT("at %.0f, damped by %.2f"), Other->GetActorLocation().X, Other->Body->GetLinearDamping());
	}
};
