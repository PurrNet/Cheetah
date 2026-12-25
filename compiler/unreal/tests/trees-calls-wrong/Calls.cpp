#include "Calls.h"

EBehaviorStatus AWorker::Work()
{
	return EBehaviorStatus::Success;
}

void AWorker::Think()
{
	Brain.Run();
	Brain.Run(Mate);
	Mate->Brain.Run(Mate);
	Brain.Stop(this);
	Brain.Reset(3);
	auto Copy = Brain;
	Counts.Run(this);
	Hollow.Run(this);
}

void AIdler::Think()
{
	AWorker::Brain.Run(this);
	AWorker::Brain.Reset(this);
	Boss->Brain.Reset(Boss);
	Tick(0);
}
