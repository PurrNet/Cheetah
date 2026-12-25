#pragma once

#include "CoreMinimal.h"
#include "PurrBody.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FMatchRewind Kept;
	UPROPERTY() FHitResult Met;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;

	SIMULATE(WithOwner) void Fire()
	{
		FMatchRewind Past;
		FHitResult Hit;
		if (Match::Rewind(Past)) return; // Max Rewind is 0
		if (Match::Rewind()) return;
		if (Match::Rewind(Hit)) return;
		if (Past.LineTrace(Met, FVector::ZeroVector, FVector(100, 0, 0), this)) return;
		if (Past.LineTrace(Hit, FVector::ZeroVector)) return;
		if (Past.Raycast(Hit, FVector::ZeroVector, FVector(100, 0, 0))) return;
		Body->SetEnableRewind(true);
	}

	COMMAND(WithOwnership) void Shoot(const FMatchRewind& Past) {}
};
