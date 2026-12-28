#include "Bomb.h"

void ABomb::Step()
{
	Fuse.Step([this]() { Hits++; });
	Fuse.Warn(3, [this](int32 At, bool bLast) { Hits += At; });
}
