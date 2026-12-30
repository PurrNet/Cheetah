#include "Twins.h"

static constexpr int32 Step = 300;
static int32 Raised(int32 Value) { return Value - Step; }

static int32 Kept(int32 Value) { return Value + 100; }

int32 Halved(int32 Value);

namespace
{
	struct FSwing
	{
		float Length = 0.5f;
		FSwing() {}
		explicit FSwing(float InLength) : Length(InLength) {}
	};
}

void ATwins::Second()
{
	Sum = Raised(Sum) + Step;
	int32 A = 1, B = 2;
	Swap(A, B);
	const FSwing Rope(2.5f);
	UE_LOG(LogTemp, Log, TEXT("sum %d, first's %d, %d %d, kept %d, half %d, rope %.1f"), Sum, Firsts, A, B, Kept(4), Halved(9), Rope.Length);
}
