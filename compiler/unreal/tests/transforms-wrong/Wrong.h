#pragma once
#include "CoreMinimal.h"
#include "Simulated.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FMatrix Kept;
	UPROPERTY() FTransform Place;
	UPROPERTY() float Far;
	SIMULATE() void Work()
	{
		Far = Place.GetRotation().Size3();
		Far = Place.GetTranslation2D().X;
		int32 Order[3] = { 1, 2, 3 };

		const FMatrix M = Place.ToMatrixWithScale();
		Far = M.M[0][1];
		Far = M.GetFrustumNearPlane();
		SetActorTransform(3);
		FTransform Off(1, 2, 3, 4);
		Swap(Far, 3);
		Exchange(Order[0], Far);
	}
};
