#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Ghost.generated.h"

// Falls onto the floor, and goes through it once it's a ghost
UCLASS()
class AGhost : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AGhost();
	UPROPERTY(EditAnywhere) FString Named;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) int32 Haunt = 0;
	UPROPERTY() int32 Ticks = 0;
	UPROPERTY() int32 Into = 0;
	SIMULATE() void Step();
	void Fade(bool bGhost) { Body->SetCollisionResponseToChannel(ECC_WorldStatic, bGhost ? ECR_Ignore : ECR_Block); }
	ON(Touched) void Enter(const FTouched& Touch)
	{
		const AGhost* Met = Cast<AGhost>(Touch.Other);
		if (!Met) return;
		if (Touch.bSensor) Into++;
		UE_LOG(LogTemp, Display, TEXT("%s met %s at %d, a sensor %d"), *Named, *Met->Named, Ticks, Touch.bSensor);
	}
	ON(Parted) void Leave(const FParted& Touch)
	{
		if (const AGhost* Met = Cast<AGhost>(Touch.Other)) UE_LOG(LogTemp, Display, TEXT("%s left %s at %d, a sensor %d"), *Named, *Met->Named, Ticks, Touch.bSensor);
	}
};

// Query Only, so it stops nobody: which kinds of object it blocks is what their channels' traces meet
UCLASS()
class AScreen : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AScreen();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Step()
	{
		Ticks++;
		if (Ticks == 5) Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Block);
		if (Ticks == 10) Body->SetCollisionResponseToAllChannels(ECR_Block);
		if (Ticks == 15) Body->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
		if (Ticks % 5 != 3 || Ticks > 20) return;
		FHitResult Hit;
		const bool bPawn = Match::LineTrace(Hit, GetActorLocation() + FVector(0, 0, 100), GetActorLocation(), nullptr, ECC_Pawn);
		const bool bVehicle = Match::LineTrace(Hit, GetActorLocation() + FVector(0, 0, 100), GetActorLocation(), nullptr, ECC_Vehicle);
		UE_LOG(LogTemp, Display, TEXT("by %d the screen is met on Pawn %d, on Vehicle %d"), Ticks, bPawn, bVehicle);
	}
};

// Its gate lets through whoever is of the team's own kind
UCLASS()
class AGate : public ASimulatedActor
{
	GENERATED_BODY()
public:
	AGate();
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY() TObjectPtr<AGhost> Turns;
	UPROPERTY() int32 Met = 0;
	UPROPERTY() int32 Ticks = 0;
	SIMULATE() void Open()
	{
		Ticks++;
		if (Ticks == 5) Body->SetCollisionResponseToAllChannels(ECR_Ignore);
		if (Ticks == 5 && Turns) Turns->Body->SetCollisionObjectType(ECC_Vehicle);
		if (Ticks == 10) Body->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Block);
		if (Ticks == 10) Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
		if (Ticks != 3 && Ticks != 9 && Ticks != 12) return;
		FHitResult Hit;
		if (Match::LineTrace(Hit, GetActorLocation() + FVector(0, 0, 100), GetActorLocation(), Turns) && Hit.GetActor() == this) Met += Ticks;
		UE_LOG(LogTemp, Display, TEXT("by %d a trace met the gate %d"), Ticks, Met);
	}
};
