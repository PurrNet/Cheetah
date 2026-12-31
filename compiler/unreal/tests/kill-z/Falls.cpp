#include "Falls.h"

void ACrate::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("%d: gone at %.0f"), Number, GetActorLocation().Z);
}

// Simulated code may call it too
void ABuoy::Sink()
{
	if (Number == 8) FellOutOfWorld(*GetDefault<UDamageType>());
}

void ABuoy::FellOutOfWorld(const UDamageType& dmgType)
{
	UE_LOG(LogTemp, Display, TEXT("%d: fell out"), Number);
	if (Fell++ == 0)
	{
		SetActorLocation(FVector(0, Number * 200, 0));
		return;
	}
	Super::FellOutOfWorld(dmgType);
}

void ABuoy::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("%d: gone"), Number);
}

void ALamp::FellOutOfWorld(const UDamageType& Type)
{
	UE_LOG(LogTemp, Display, TEXT("%d: the lamp"), Number);
	Super::FellOutOfWorld(Type);
}

void ADiver::Gone()
{
	UE_LOG(LogTemp, Display, TEXT("%d: gone at %.0f"), Number, GetActorLocation().Z);
}
