// Where an Actor and its parts are: what code reads and writes under each kind of parent, and what getting on and off one does

#include "Parts.h"
#include "Places.h"
#include "Scene.h"

using namespace Against;

namespace
{
	struct FParent
	{
		const TCHAR* Name, * Says;
		FVector At;
		FRotator Turn;
		FVector Size;
	};
	const FParent Parents[] =
	{
		{ TEXT("alone"), TEXT("with no parent"), V(0, 0, 0), FRotator(0, 0, 0), V(1, 1, 1) },
		{ TEXT("moved"), TEXT("that is 5 m off"), V(500, 0, 0), FRotator(0, 0, 0), V(1, 1, 1) },
		{ TEXT("turned"), TEXT("turned a quarter"), V(500, 0, 0), FRotator(0, 90, 0), V(1, 1, 1) },
		{ TEXT("tilted"), TEXT("turned about all three axes"), V(500, 0, 0), FRotator(20, 50, 35), V(1, 1, 1) },
		{ TEXT("scaled"), TEXT("twice as large"), V(500, 0, 0), FRotator(0, 0, 0), V(2, 2, 2) },
		{ TEXT("uneven"), TEXT("as large as 1, 2, 3"), V(500, 0, 0), FRotator(0, 0, 0), V(1, 2, 3) },
		{ TEXT("mirrored"), TEXT("mirrored"), V(500, 0, 0), FRotator(0, 0, 0), V(-1, 1, 1) },
		{ TEXT("tilted_uneven"), TEXT("turned, and as large as 1, 2, 3"), V(500, 0, 0), FRotator(20, 50, 35), V(1, 2, 3) },
		{ TEXT("tilted_mirrored"), TEXT("turned, and mirrored"), V(500, 0, 0), FRotator(20, 50, 35), V(1, -1, 1) },
	};
	const FParent Bent = { TEXT("uneven_mirrored"), TEXT("as large as -1, 2, 3"), V(500, 0, 0), FRotator(0, 0, 0), V(-1, 2, 3) };
	const TPair<const TCHAR*, EMove> Moves[] =
	{
		{ TEXT("reads"), EMove::None }, { TEXT("location"), EMove::Location }, { TEXT("rotation"), EMove::Rotation }, { TEXT("scale"), EMove::Scale }, { TEXT("transform"), EMove::Transform },
		{ TEXT("relative_location"), EMove::RelativeLocation }, { TEXT("relative_rotation"), EMove::RelativeRotation }, { TEXT("relative_scale"), EMove::RelativeScale }, { TEXT("relative_transform"), EMove::RelativeTransform },
		{ TEXT("world_offset"), EMove::WorldOffset }, { TEXT("local_offset"), EMove::LocalOffset }, { TEXT("world_turn"), EMove::WorldTurn }, { TEXT("local_turn"), EMove::LocalTurn }, { TEXT("location_and_rotation"), EMove::Both },
	};
	const TPair<const TCHAR*, EPart> Pulls[] =
	{
		{ TEXT("reads"), EPart::None }, { TEXT("relative_location"), EPart::RelativeLocation }, { TEXT("relative_rotation"), EPart::RelativeRotation }, { TEXT("relative_scale"), EPart::RelativeScale },
		{ TEXT("relative_transform"), EPart::RelativeTransform }, { TEXT("relative_both"), EPart::RelativeBoth }, { TEXT("world_location"), EPart::WorldLocation }, { TEXT("world_rotation"), EPart::WorldRotation },
		{ TEXT("world_scale"), EPart::WorldScale }, { TEXT("world_transform"), EPart::WorldTransform }, { TEXT("world_both"), EPart::WorldBoth }, { TEXT("world_offset"), EPart::WorldOffset }, { TEXT("local_offset"), EPart::LocalOffset },
		{ TEXT("relative_offset"), EPart::RelativeOffset }, { TEXT("world_turn"), EPart::WorldTurn }, { TEXT("local_turn"), EPart::LocalTurn }, { TEXT("relative_turn"), EPart::RelativeTurn },
	};
	const TCHAR* const Reads = TEXT("place turn size At* Turn Size Ahead Above Inside Out");
	const TCHAR* const ReadsOn = TEXT(" OnAt OnTurn OnSize"); // As the one it's attached to has it
	const TCHAR* const PartReads = TEXT("HandAt* HandTurn HandSize HandAhead HandOn HandOnTurn ElbowAt* Reach");

	bool IsOn(EMove How) // Those that ask for a place on the parent, where the others are of the level's
	{
		return How == EMove::None || How == EMove::RelativeLocation || How == EMove::RelativeRotation || How == EMove::RelativeScale || How == EMove::RelativeTransform;
	}

	void Near() // Nothing here is a solver's
	{
		Allow(TEXT("place"), 0.1);
		Allow(TEXT("turn"), 0.1);
		Allow(TEXT("number"), 0.1);
	}
}

CASES(transforms)
{
	for (const FParent& Over : Parents)
	{
		for (const auto& [Name, How] : Moves)
		{
			Scene(FString::Printf(TEXT("%s/%s"), Over.Name, Name), 0.2, FString::Printf(TEXT("An Actor under a plain one %s: %s."), Over.Says, Name), [&Over, How]
			{
				Near();
				AMover* One = Put<AMover>(V(600, 50, 20), [How](AMover& Is) { Is.Move = How; Is.SetActorRotation(FRotator(0, 15, 0)); });
				if (Over.At.X) Hang(One, Empty(Over.At, Over.Turn, Over.Size));
				Watch(TEXT("one"), One, IsOn(How) ? FString(Reads) + ReadsOn : FString(Reads));
			});
		}
	}
	for (const EMove How : { EMove::None, EMove::RelativeLocation })
	{
		Scene(FString::Printf(TEXT("%s/%s"), Bent.Name, How == EMove::None ? TEXT("reads") : TEXT("relative_location")), 0.2, FString::Printf(TEXT("An Actor under a plain one %s."), Bent.Says), [How]
		{
			Near();
			AMover* One = Put<AMover>(V(600, 50, 20), [How](AMover& Is) { Is.Move = How; });
			Hang(One, Empty(Bent.At, Bent.Turn, Bent.Size));
			Watch(TEXT("one"), One, FString(Reads) + ReadsOn);
		});
		// Turned on it as well
		Scene(FString::Printf(TEXT("%s/turned_%s"), Bent.Name, How == EMove::None ? TEXT("reads") : TEXT("relative_location")), 0.2, FString::Printf(TEXT("An Actor turned on a plain one %s."), Bent.Says), [How]
		{
			Near();
			AMover* One = Put<AMover>(V(600, 50, 20), [How](AMover& Is) { Is.Move = How; Is.SetActorRotation(FRotator(0, 15, 0)); });
			Hang(One, Empty(Bent.At, Bent.Turn, Bent.Size));
			Watch(TEXT("one"), One, FString(Reads) + ReadsOn);
		});
	}
	for (const FParent& Over : Parents)
	{
		if (Over.Turn.Pitch != 0) continue; // On a tilted one Unreal's own place comes back a digit off, so it never turns there
		Scene(FString::Printf(TEXT("%s/shuttle"), Over.Name), 2, FString::Printf(TEXT("An Actor under a plain one %s goes to and fro on it, and turns back once it's there."), Over.Says), [&Over]
		{
			Near();
			AShuttle* One = Put<AShuttle>(V(600, 50, 20));
			if (Over.At.X) Hang(One, Empty(Over.At, Over.Turn, Over.Size));
			Watch(TEXT("one"), One, TEXT("place OnAt* Turns Sized"));
		});
	}
	// The same, where the parent is the match's too
	for (const FParent& Over : Parents)
	{
		if (!Over.At.X) continue;
		for (const auto& [Name, How] : Moves)
		{
			if (How != EMove::None && How != EMove::Location && How != EMove::RelativeTransform && How != EMove::LocalOffset && How != EMove::WorldTurn) continue;
			Scene(FString::Printf(TEXT("on_simulated/%s/%s"), Over.Name, Name), 0.2, FString::Printf(TEXT("An Actor under a simulated one %s: %s."), Over.Says, Name), [&Over, How]
			{
				Near();
				AMover* One = Put<AMover>(V(600, 50, 20), [How](AMover& Is) { Is.Move = How; Is.SetActorRotation(FRotator(0, 15, 0)); });
				Hang(One, Put<ACarrier>(Over.At, Over.Turn, Over.Size));
				Watch(TEXT("one"), One, IsOn(How) ? FString(Reads) + ReadsOn : FString(Reads));
			});
		}
	}
	for (const FParent& Over : Parents)
	{
		for (const auto& [Name, How] : Pulls)
		{
			// Every way on one that's as it was made, and those that say most on the others
			if (Over.At.X && How != EPart::None && How != EPart::WorldTransform && How != EPart::RelativeTurn && How != EPart::LocalOffset) continue;
			Scene(FString::Printf(TEXT("part/%s/%s"), Over.Name, Name), 0.2, FString::Printf(TEXT("A part of an Actor under a plain one %s: %s."), Over.Says, Name), [&Over, How]
			{
				Near();
				AArm* One = Put<AArm>(V(600, 50, 20), [How](AArm& Is) { Is.Move = How; });
				if (Over.At.X) Hang(One, Empty(Over.At, Over.Turn, Over.Size));
				Watch(TEXT("arm"), One, PartReads);
				Watch(TEXT("hand"), One->Hand, TEXT("place turn size"));
			});
		}
	}
	Scene(TEXT("part/spins"), 1, TEXT("The hand of an Actor that spins about its own axes."), []
	{
		Near();
		AArm* One = Put<AArm>(V(0, 0, 100), [](AArm& Is) { Is.Spin = FRotator(30, 90, 60); });
		Watch(TEXT("arm"), One, PartReads);
		Watch(TEXT("hand"), One->Hand, TEXT("place turn"));
	});

	Scene(TEXT("carried/moves"), 1, TEXT("An Actor on another that goes, spins and grows."), []
	{
		Near();
		ACarrier* Under = Put<ACarrier>(V(0, 0, 0), [](ACarrier& Is) { Is.Speed = V(100, 0, 50); Is.Spin = FRotator(0, 90, 0); Is.Grows = 1; });
		AMover* One = Put<AMover>(V(100, 0, 0));
		Hang(One, Under);
		Watch(TEXT("one"), One, FString(Reads) + ReadsOn);
		Watch(TEXT("under"), Under, TEXT("place turn size"));
		Allow(TEXT("place"), 0.2, 1);
		From(2); // Whether it reads that before the other has gone or after is by their classes
	});
	Scene(TEXT("carried/chain"), 1, TEXT("Three Actors, each on the last, and each turning."), []
	{
		Near();
		AActor* Last = nullptr;
		for (int32 i = 0; i < 3; i++)
		{
			ACarrier* One = Put<ACarrier>(V(100 * i, 0, 0), [](ACarrier& Is) { Is.Spin = FRotator(0, 60, 0); });
			if (Last) Hang(One, Last);
			Last = One;
			Watch(FString::Printf(TEXT("link%d"), i), One, TEXT("place turn"));
		}
	});
	const TPair<const TCHAR*, EHold> Holds[] = { { TEXT("keeps_world"), EHold::KeepWorld }, { TEXT("keeps_relative"), EHold::KeepRelative }, { TEXT("snaps"), EHold::Snap }, { TEXT("snaps_not_scale"), EHold::SnapNotScale } };
	for (const auto& [Name, On] : Holds)
	{
		for (const FParent& Over : Parents)
		{
			if (!Over.At.X) continue;
			Scene(FString::Printf(TEXT("attach/%s/%s"), Name, Over.Name), 0.8, FString::Printf(TEXT("An Actor gets on one %s that moves, %s, and off again."), Over.Says, Name), [&Over, On]
			{
				Near();
				if (On == EHold::KeepRelative) Allow(TEXT("place"), 0.3); // Its place in the level is its place on the seat then: a kilometer off
				ACarrier* Seat = Put<ACarrier>(Over.At, [&Over](ACarrier& Is) { Is.SetActorRotation(Over.Turn); Is.SetActorScale3D(Over.Size); Is.Speed = V(100, 0, 0); Is.Spin = FRotator(0, 45, 0); });
				ARider* One = Put<ARider>(V(100, 100, 0), [On, Seat](ARider& Is) { Is.On = On; Is.Seat = Seat; Is.SetActorRotation(FRotator(0, 10, 0)); });
				Watch(TEXT("one"), One, TEXT("place turn size bOn"));
			});
		}
	}
	// From a plain one, which the match doesn't have, to one it has, and off that
	const TPair<const TCHAR*, EHold> Leaves[] = { { TEXT("keeps_world"), EHold::KeepWorld }, { TEXT("keeps_relative"), EHold::KeepRelative }, { TEXT("snaps_not_scale"), EHold::SnapNotScale } };
	for (const auto& [Name, On] : Leaves)
	{
		for (const FParent& Over : Parents)
		{
			if (!Over.At.X || Over.Turn.Pitch != 0) continue;
			Scene(FString::Printf(TEXT("attach/from_a_plain_one/%s/%s"), Name, Over.Name), 0.8, FString::Printf(TEXT("An Actor under a plain one %s gets on one that moves, %s, and off again."), Over.Says, Name), [&Over, On]
			{
				Near();
				ACarrier* Seat = Put<ACarrier>(V(0, 300, 0), [](ACarrier& Is) { Is.SetActorRotation(FRotator(0, 45, 0)); Is.Speed = V(100, 0, 0); });
				ARider* One = Put<ARider>(V(600, 50, 20), [On, Seat](ARider& Is) { Is.On = On; Is.Off = On; Is.Seat = Seat; Is.SetActorRotation(FRotator(0, 15, 0)); });
				Hang(One, Empty(Over.At, Over.Turn, Over.Size));
				Watch(TEXT("one"), One, TEXT("place turn size OnAt OnTurn OnSize"));
			});
		}
	}
	Scene(TEXT("attach/off_relative"), 0.8, TEXT("An Actor gets off one that is turned, and keeps what was its place on it."), []
	{
		Near();
		ACarrier* Seat = Put<ACarrier>(V(500, 0, 0), [](ACarrier& Is) { Is.SetActorRotation(FRotator(0, 90, 0)); Is.Speed = V(100, 0, 0); });
		ARider* One = Put<ARider>(V(100, 100, 0), [Seat](ARider& Is) { Is.Off = EHold::KeepRelative; Is.Seat = Seat; });
		// The level's own middle isn't this cell's, which is where that place is counted from
		Watch(TEXT("one"), One, TEXT("place turn size bOn"));
	});
}
