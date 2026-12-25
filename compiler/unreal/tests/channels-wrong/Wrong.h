#pragma once

#include "CoreMinimal.h"
#include "Simulated.h"
#include "PurrBody.h"
#include "Wrong.generated.h"

UCLASS()
class AWrong : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrBodyComponent> Body;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Box;
	UPROPERTY() int32 Way = 0;
	SIMULATE() void Step()
	{
		Body->SetCollisionResponseToChannel(Way, ECR_Block);
		Body->SetCollisionResponseToChannel(ECC_Pawn, Way);
		Body->SetCollisionResponseToChannel(ECC_Pawn, Way ? ECR_Block : ECR_Max);
		Body->SetCollisionResponseToChannel(ECC_Pawn);
		Body->SetCollisionResponseToAllChannels(ECC_Pawn);
		Body->SetCollisionObjectType(ECC_Visibility);
		Body->SetCollisionResponse(ECC_Pawn, ECR_Block);
		Body->SetCollisionProfileName(TEXT("BlockAll"));
		Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Box->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	}
};
