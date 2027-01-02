// The level's Kill Z, and World Bounds Checks off: who is destroyed under it, when, and what a class's own FellOutOfWorld does

#include "Fallers.h"
#include "GameFramework/WorldSettings.h"
#include "Scene.h"

using namespace Against;

namespace
{
	void Raised()
	{
		World()->GetWorldSettings()->KillZ = -1000;
		Allow(TEXT("place"), 25, 2); // A falling body is a little behind Unreal's (docs/pages/physics.md)
		Allow(TEXT("flag"), 1, 2);
		Allow(TEXT("count"), 1, 2);
	}

	template <typename T = AFaller>
	T* Falls(const TCHAR* Name, const FVector& At, TFunction<void(AFaller&)> Set = {}, const TCHAR* Of = TEXT("there place"))
	{
		AFallsKept* Kept = Put<AFallsKept>(V(0, 3000, 0));
		T* One = Put<T>(At, [&](T& Is) { Is.Kept = Kept; if (Set) Set(Is); });
		Watch(Name, One, Of);
		Watch(FString(Name) + TEXT(" ended"), Kept, TEXT("Gone"));
		return One;
	}
	void Still(AFaller& Is) { Is.Body->Type = EPurrBodyType::Kinematic; }
}

CASES(killz)
{
	Scene(TEXT("falls/crate"), 2.5, TEXT("A crate falls past the level's Kill Z of -1000, and one stays on a floor."), []
	{
		Raised();
		Floor(nullptr, 1000);
		Falls(TEXT("crate"), V(2000, 0, 300));
		Falls(TEXT("held"), V(0, 0, 100));
	});
	Scene(TEXT("falls/thrown"), 2.5, TEXT("A crate thrown over a floor's edge falls past Kill Z."), []
	{
		Raised();
		Floor(nullptr, 1000);
		Falls(TEXT("crate"), V(0, 0, 151), [](AFaller& Is) { Is.Speed = V(800, 0, 300); });
	});
	Scene(TEXT("falls/lands_under"), 3, TEXT("A crate falls onto a floor that's under Kill Z."), []
	{
		Raised();
		Block(TEXT("Cube"), V(0, 0, -1550), V(1000, 1000, 100));
		Falls(TEXT("crate"), V(0, 0, 0));
	});
	Scene(TEXT("falls/walker"), 4, TEXT("A character walks off a floor, and falls past Kill Z."), []
	{
		Raised();
		Allow(TEXT("place"), 30, 2);
		Floor(nullptr, 1000);
		Watch(TEXT("walker"), Put<ALemming>(V(0, 0, 90.15)), TEXT("there place"));
	});

	Scene(TEXT("stays/begins_under"), 1, TEXT("Two that begin under Kill Z: one physics moves, one it doesn't."), []
	{
		Raised();
		Falls(TEXT("moved"), V(0, 0, -1500));
		Falls(TEXT("still"), V(1000, 0, -1500), &Still);
	});
	Scene(TEXT("stays/code_moves_it"), 1.5, TEXT("Code moves one that physics doesn't under Kill Z, bit by bit and at once."), []
	{
		Raised();
		Falls(TEXT("bit by bit"), V(0, 0, -900), [](AFaller& Is) { Still(Is); Is.Sinks = ESinks::Set; });
		Falls(TEXT("at once"), V(1000, 0, 0), [](AFaller& Is) { Still(Is); Is.Sinks = ESinks::SetOnce; });
	});
	Scene(TEXT("falls/put_under"), 1, TEXT("Code puts one that physics moves under Kill Z."), []
	{
		Raised();
		Falls(TEXT("crate"), V(0, 0, 0), [](AFaller& Is) { Is.Sinks = ESinks::SetOnce; });
	});

	Scene(TEXT("own/buoy"), 4, TEXT("A class's own FellOutOfWorld puts it back up twice, and then Super's destroys it."), []
	{
		Raised();
		Falls<ABuoy>(TEXT("buoy"), V(0, 0, 0), {}, TEXT("there place Fell"));
	});
	Scene(TEXT("own/derived"), 4, TEXT("...and the FellOutOfWorld of a class that derives from it calls that."), []
	{
		Raised();
		Falls<ALastBuoy>(TEXT("buoy"), V(0, 0, 0), {}, TEXT("there place Fell Said"));
	});

	LevelOfItsOwn(TEXT("off/crate"), 2.5, TEXT("A crate falls past a Kill Z of -1000 in a level whose World Bounds Checks are off."), []
	{
		Raised();
		World()->GetWorldSettings()->bEnableWorldBoundsChecks = false;
		Falls(TEXT("crate"), V(0, 0, 0));
	});
}
