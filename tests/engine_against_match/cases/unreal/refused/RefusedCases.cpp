// What a game of Unreal's does that the match says no to, and so has no way of its own to differ: each says so with a code

#include "BodyKept.h"
#include "ChannelKept.h"
#include "Engine/StaticMeshActor.h"
#include "Falloff.h"
#include "Heap.h"
#include "PowerOfTwo.h"
#include "RoundsUp.h"
#include "Scene.h"
#include "ShortNumber.h"
#include "Stream.h"
#include "Sweeps.h"
#include "TimerGiven.h"
#include "TwoGuns.h"
#include "Unsigned.h"
#include "WhatItIs.h"
#include "Within.h"
#include "WorldTime.h"

using namespace Against;

namespace
{
	template <typename T>
	void Alone(const TCHAR* Name, const TCHAR* Says, const TCHAR* Of)
	{
		Scene(Name, 0.7, Says, [Of] { Watch(TEXT("it"), Put<T>(V(0, 0, 0)), Of); });
	}
}

CASES(refused)
{
	Scene(TEXT("moves_with_a_sweep"), 1, TEXT("A box that SetActorLocation moves with bSweep stops at a wall."), []
	{
		Block(TEXT("Cube"), V(300, 0, 0), V(100, 400, 400));
		Watch(TEXT("box"), Put<ASweeper>(V(-200, 0, 0), [](ASweeper& Is) { Is.Speed = V(500, 0, 0); }), TEXT("place bHit HitTime HitNormal"));
	});
	Scene(TEXT("body_in_a_local"), 0.5, TEXT("A body is chosen, kept in a local and pushed."), []
	{
		ACrate* Other = Put<ACrate>(V(300, 0, 0));
		Put<ABodyKept>(V(0, 0, 0), [Other](ABodyKept& Is) { Is.Other = Other; });
		Watch(TEXT("other"), Other, TEXT("place"));
	});
	Scene(TEXT("falloff_chosen"), 0.5, TEXT("A radial impulse's falloff is chosen by a flag."), []
	{
		ACrate* Other = Put<ACrate>(V(300, 0, 0));
		Put<AFalloff>(V(0, 0, 0), [Other](AFalloff& Is) { Is.On = Other; });
		Watch(TEXT("other"), Other, TEXT("place"));
	});
	Scene(TEXT("channel_kept"), 0.2, TEXT("A line trace on a channel that a variable has."), []
	{
		Block(TEXT("Cube"), V(300, 0, 0), V(100, 400, 400));
		Watch(TEXT("it"), Put<AChannelKept>(V(0, 0, 0)), TEXT("Far"));
	});
	Scene(TEXT("two_of_a_component"), 0.2, TEXT("An Actor with two components of one class, each with code of its own."), []
	{
		ATwoGuns* Has = Put<ATwoGuns>(V(0, 0, 0));
		Watch(TEXT("left"), Has->Left, TEXT("Shots"));
		Watch(TEXT("right"), Has->Right, TEXT("Shots"));
	});
	Alone<ATimerGiven>(TEXT("timer_given_a_value"), TEXT("A timer by a delegate that has a value for its function."), TEXT("Rings"));
	Alone<AWorldTime>(TEXT("world_time"), TEXT("The time and the tick's length, as the world has them."), TEXT("Now Delta"));
	Alone<AUnsigned>(TEXT("unsigned"), TEXT("A hash worked out in uint32."), TEXT("Hashed"));
	Alone<ARoundsUp>(TEXT("divide_and_round_up"), TEXT("FMath::DivideAndRoundUp."), TEXT("Tables"));
	Alone<APowerOfTwo>(TEXT("round_up_to_power_of_two"), TEXT("FMath::RoundUpToPowerOfTwo."), TEXT("Power"));
	Alone<AWithin>(TEXT("is_within"), TEXT("FMath::IsWithin."), TEXT("bIn"));
	Scene(TEXT("is_a"), 0.2, TEXT("Whether another Actor is of a class: IsA."), []
	{
		ACrate* Other = Put<ACrate>(V(300, 0, 0));
		Watch(TEXT("it"), Put<AWhatItIs>(V(0, 0, 0), [Other](AWhatItIs& Is) { Is.Other = Other; }), TEXT("bCrate"));
	});
	Alone<AHeap>(TEXT("heap"), TEXT("An array as a heap: HeapPush and HeapPop."), TEXT("Least"));
	Alone<AShortNumber>(TEXT("percent_g"), TEXT("A number written by %g."), TEXT("Says"));
	Alone<AStream>(TEXT("random_stream"), TEXT("A random stream of a seed."), TEXT("Die Part"));
}
