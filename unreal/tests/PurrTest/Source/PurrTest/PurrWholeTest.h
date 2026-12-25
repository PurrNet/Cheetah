// What stands on the ground of a level that the editor leaves unloaded: PurrWholeTest.cpp
#pragma once

#include "PurrBody.h"
#include "Simulated.h"
#include "PurrWholeTest.generated.h"

UCLASS()
class AStander : public ASimulatedActor
{
	GENERATED_BODY()

public:
	AStander();

	UPROPERTY() TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(EditAnywhere) int32 Which = 0;
	UPROPERTY() int32 Stood = 0;

	SIMULATE() void Stand() { Stood++; }
};
