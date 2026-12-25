#include "Door.h"

void AKey::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Lock && Lock->IsOpen()) // Reading is fine
	{
		Shown++;
	}
	Lock->Open();
	if (IOpens* Any = Cast<IOpens>(GetOwner()))
	{
		Any->Open();
	}
	IOpens::Execute_Shut(Lock.GetObject());
	IOpens::Execute_Knock(Lock.GetObject(), 2);
	Shown += IOpens::Execute_Locks(Lock.GetObject());
	Try(nullptr);
}

void AKey::Try(IOpens* What)
{
	What->Open();
}
