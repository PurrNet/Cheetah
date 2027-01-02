#include "Wrong.h"

void AWrong::Calls()
{
	Shield->SetCollisionEnabled(ECollisionEnabled::ProbeOnly);
	Shield->SetCollisionEnabled(false);
	Shield->SetCollisionEnabled();
	Shield->SetCollisionProfileName(TEXT("BlockAll"));
	Shield->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
	Shield->AddImpulseAtLocation(FVector(0, 0, 1), FVector(0));
	Shield->SetCollisionEnable(ECollisionEnabled::NoCollision);
	Shield->SetHiddenInGame(true);
	Shield->ComponentTags.Add(TEXT("Open"));
	Own->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Shield->SetGenerateOverlapEvents();
	Shield->GetGenerateOverlapEvents(true);
	Body->SetGenerateOverlapEvents(false);
}

void AWrong::Holds()
{
	Shield = Own;
	AWrong* Me = Shield;
	UBoxComponent* It = Cast<UBoxComponent>(Shield);
	UPrimitiveComponent* What = Cast<UPrimitiveComponent>(Other);
}

void AWrong::Finds()
{
	UBoxComponent* First = FindComponentByClass<UBoxComponent>();
	TArray<UPrimitiveComponent*> All;
	GetComponents(All);
	for (UPrimitiveComponent* One : Match::FindAll<UPrimitiveComponent>()) Hp++;
}
