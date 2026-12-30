// Traces and overlaps: how far, where, which way and whom, on each kind of shape

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Lanes.h"
#include "Rays.h"
#include "Scene.h"

using namespace Against;

namespace
{
	// Of one that's thick, where it touches is one of many places, and which way is told by way/ alone
	const TCHAR* Met(ECast By) { return By == ECast::Line ? TEXT("bMet bBlocks Far Time Stops* Meets* Way Whom") : By == ECast::Sphere ? TEXT("bMet bBlocks Far Time Stops* Meets* Whom") : TEXT("bMet bBlocks Far Time Stops* Whom"); }
	const TCHAR* const Several = TEXT("bMet Many Order Far");
	const TPair<const TCHAR*, ECast> Casts[] = { { TEXT("line"), ECast::Line }, { TEXT("sphere"), ECast::Sphere }, { TEXT("box"), ECast::Box }, { TEXT("capsule"), ECast::Capsule } };

	void Close(double Within = 0.5) // Nothing here is a solver's. What the very first tick meets is told by first_tick/ alone
	{
		Allow(TEXT("place"), Within);
		Allow(TEXT("number"), Within);
		From(2);
	}

	UStaticMesh* Roof(bool bComplex) // Two slopes that meet, one side open where it's complex
	{
		const TArray<FVector> Corners = { V(-100, -100, -100), V(-100, 100, -100), V(100, -100, -100), V(100, 100, -100), V(0, -100, 100), V(0, 100, 100) };
		const TArray<int32> Sides = { 0, 1, 5, 0, 5, 4, 2, 5, 3, 2, 4, 5, 0, 4, 2, 1, 3, 5 };
		return Mesh(bComplex ? TEXT("RoofComplex") : TEXT("RoofConvex"), Corners, Sides, bComplex);
	}
	UStaticMesh* Sheet(bool bFacesUs) // One square of two triangles across X
	{
		return Mesh(bFacesUs ? TEXT("SheetFront") : TEXT("SheetBack"), { V(0, -100, -100), V(0, 100, -100), V(0, 100, 100), V(0, -100, 100) }, bFacesUs ? TArray<int32>{ 0, 1, 2, 0, 2, 3 } : TArray<int32>{ 0, 2, 1, 0, 3, 2 }, true);
	}

	// Every kind of trace over a target, from under it to over it
	void Over(const FString& Name, const FString& Says, TFunction<void()> Make)
	{
		for (const auto& [How, Cast] : Casts)
		{
			Scene(Name + TEXT("/") + How, 0.75, Says + TEXT(" ") + How + TEXT(" goes over it from below."), [=]
			{
				Make();
				Watch(TEXT("ray"), Put<ASight>(V(-500, 3, -180), [Cast](ASight& Is) { Is.Kind = Cast; Is.Step = V(0, 0, 8.3); }), Met(Cast));
				Close(Cast == ECast::Line ? 0.5 : 3.5);
			});
		}
	}
	ATarget* Target(const FVector& At, int32 Number, const TCHAR* Profile = TEXT("BlockAllDynamic"))
	{
		return Put<ATarget>(At, [=](ATarget& Is) { Is.Number = Number; Is.Shape->SetCollisionProfileName(Profile); });
	}
}

CASES(traces)
{
	Over(TEXT("cube"), TEXT("A cube:"), [] { Block(TEXT("Cube"), V(0, 0, 0), V(200, 200, 200)); });
	Over(TEXT("cube_turned"), TEXT("A turned cube:"), [] { Block(TEXT("Cube"), V(0, 0, 0), V(200, 200, 200), FRotator(20, 30, 40)); });
	Over(TEXT("sphere"), TEXT("A sphere:"), [] { Block(TEXT("Sphere"), V(0, 0, 0), V(200, 200, 200)); });
	Over(TEXT("sphere_uneven"), TEXT("A sphere in an uneven scale:"), [] { Block(TEXT("Sphere"), V(0, 0, 0), V(100, 200, 300)); });
	Over(TEXT("cylinder"), TEXT("A cylinder:"), [] { Block(TEXT("Cylinder"), V(0, 0, 0), V(200, 200, 200)); });
	Over(TEXT("cone"), TEXT("A cone:"), [] { Block(TEXT("Cone"), V(0, 0, 0), V(200, 200, 200)); });
	Over(TEXT("convex"), TEXT("A convex roof:"), [] { Block(Roof(false), V(0, 0, 0)); });
	Over(TEXT("complex"), TEXT("A roof of triangles:"), [] { Block(Roof(true), V(0, 0, 0)); });
	Over(TEXT("convex_scaled"), TEXT("A convex roof as large as 1, 1, -1.5:"), [] { Block(Roof(false), V(0, 0, 0), V(1, 1, -1.5)); });
	Over(TEXT("complex_scaled"), TEXT("A roof of triangles as large as 1, 1, -1.5:"), [] { Block(Roof(true), V(0, 0, 0), V(1, 1, -1.5)); });
	Over(TEXT("sheet_front"), TEXT("A sheet of triangles that faces them:"), [] { Block(Sheet(true), V(0, 0, 0)); });
	Over(TEXT("sheet_back"), TEXT("A sheet of triangles that faces away:"), [] { Block(Sheet(false), V(0, 0, 0)); });
	Over(TEXT("compound"), TEXT("An Actor of a box, a ball and a capsule:"), [] { Put<ARoundTarget>(V(0, 0, 0), [](ARoundTarget& Is) { Is.Number = 1; }); });
	Over(TEXT("compound_turned"), TEXT("An Actor of three shapes, turned and half as large again:"), [] { Put<ARoundTarget>(V(0, 0, 0), [](ARoundTarget& Is) { Is.Number = 1; Is.SetActorRotation(FRotator(30, 40, 50)); Is.SetActorScale3D(V(1.5, 1.5, 1.5)); }); });

	for (const auto& [How, Cast] : Casts)
	{
		Scene(FString(TEXT("aslant/")) + How, 0.75, FString::Printf(TEXT("A %s that is itself turned goes over a cube."), How), [Cast]
		{
			Block(TEXT("Cube"), V(0, 0, 0), V(200, 200, 200));
			Watch(TEXT("ray"), Put<ASight>(V(-400, -200, -200), [Cast](ASight& Is) { Is.Kind = Cast; Is.Step = V(0, 0, 6); Is.Tilt = FRotator(10, 45, 20); Is.SetActorRotation(FRotator(5, 28, 0)); }), Met(Cast));
			Close(Cast == ECast::Line ? 0.5 : 7);
		});
		// From inside: Unreal says where it starts, and that it starts in it
		Scene(FString(TEXT("inside/")) + How, 0.5, FString::Printf(TEXT("A %s starts before a target, then in it, then behind it."), How), [Cast]
		{
			Target(V(0, 0, 0), 1)->Shape->SetBoxExtent(V(100, 100, 100));
			Target(V(500, 0, 0), 2);
			Watch(TEXT("ray"), Put<ASight>(V(-200, 0, 0), [Cast](ASight& Is) { Is.Kind = Cast; Is.Step = V(15, 0, 0); }), Met(Cast));
			Close(1.5);
		});
		Scene(FString(TEXT("short/")) + How, 0.5, FString::Printf(TEXT("A %s that ends just before a target, then just in it."), How), [Cast]
		{
			Target(V(0, 0, 0), 1);
			Watch(TEXT("ray"), Put<ASight>(V(-200, 0, 0), [Cast](ASight& Is) { Is.Kind = Cast; Is.Long = 150; Is.Step = V(2, 0, 0); }), Met(Cast));
			Close(1.5);
		});
		Scene(FString(TEXT("nowhere/")) + How, 0.2, FString::Printf(TEXT("A %s of no length, beside a target and in one."), How), [Cast]
		{
			Target(V(0, 0, 0), 1);
			Watch(TEXT("beside"), Put<ASight>(V(-200, 0, 0), [Cast](ASight& Is) { Is.Kind = Cast; Is.Long = 0; }), Met(Cast));
			Watch(TEXT("within"), Put<ASight>(V(0, 50, 0), [Cast](ASight& Is) { Is.Kind = Cast; Is.Long = 0; }), Met(Cast));
			Close();
		});
		Scene(FString(TEXT("first_tick/")) + How, 0.2, FString::Printf(TEXT("A %s meets a cube from the match's first tick on."), How), [Cast]
		{
			Block(TEXT("Cube"), V(0, 0, 0), V(200, 200, 200));
			Watch(TEXT("ray"), Put<ASight>(V(-400, 0, 0), [Cast](ASight& Is) { Is.Kind = Cast; }), TEXT("bMet Far"));
			Close(1.5);
			From(1);
		});
		if (Cast != ECast::Line)
		{
			Scene(FString(TEXT("way/")) + How, 0.75, FString::Printf(TEXT("Which way a cube is where a %s touches it, from under it to over it."), How), [Cast]
			{
				Block(TEXT("Cube"), V(0, 0, 0), V(200, 200, 200));
				Watch(TEXT("ray"), Put<ASight>(V(-500, 3, -180), [Cast](ASight& Is) { Is.Kind = Cast; Is.Step = V(0, 0, 8.3); }), TEXT("Way"));
				Close(2);
			});
		}
		// Several, in the order they're met
		Scene(FString(TEXT("multi/channel_")) + How, 0.5, FString::Printf(TEXT("A %s on Visibility through three that overlap to one that blocks, with another behind."), How), [Cast]
		{
			Target(V(200, 0, 0), 3, TEXT("OverlapAllDynamic"));
			Target(V(-200, 0, 0), 1, TEXT("OverlapAllDynamic"));
			Target(V(0, 0, 0), 2, TEXT("OverlapAllDynamic"));
			Target(V(300, 0, 0), 4);
			Target(V(400, 0, 0), 5);
			Watch(TEXT("ray"), Put<ASight>(V(-500, 0, -150), [Cast](ASight& Is) { Is.Kind = Cast; Is.bMulti = true; Is.Step = V(0, 0, 10); }), Several);
			Close(1.5);
		});
		Scene(FString(TEXT("multi/objects_")) + How, 0.5, FString::Printf(TEXT("A %s for every kind of object through what blocks and what overlaps."), How), [Cast]
		{
			Target(V(200, 0, 0), 3, TEXT("OverlapAllDynamic"));
			Target(V(-200, 0, 0), 1);
			Target(V(0, 0, 0), 2, TEXT("Pawn"));
			Target(V(300, 0, 0), 4, TEXT("Trigger"));
			Watch(TEXT("ray"), Put<ASight>(V(-500, 0, 0), [Cast](ASight& Is) { Is.Kind = Cast; Is.bMulti = true; Is.bObjects = true; }), Several);
			Close(1.5);
		});
		Scene(FString(TEXT("multi/two_shapes_")) + How, 0.5, FString::Printf(TEXT("A %s for every kind of object through an Actor of three shapes: a hit a shape."), How), [Cast]
		{
			Put<ARoundTarget>(V(0, 0, 0), [](ARoundTarget& Is) { Is.Number = 1; });
			Watch(TEXT("ray"), Put<ASight>(V(-500, -20, -100), [Cast](ASight& Is) { Is.Kind = Cast; Is.bMulti = true; Is.bObjects = true; Is.Step = V(0, 0, 8); }), Several);
			Close(3.5);
		});
		if (Cast == ECast::Line) continue;
		Scene(FString(TEXT("overlap/")) + How, 1, FString::Printf(TEXT("A %s that goes by three targets, and which of them it overlaps."), How), [Cast]
		{
			Target(V(0, 0, 0), 1);
			Target(V(100, 0, 0), 2, TEXT("OverlapAllDynamic"));
			Put<ARoundTarget>(V(400, 0, 0), [](ARoundTarget& Is) { Is.Number = 4; });
			Watch(TEXT("feeler"), Put<AFeeler>(V(-250, 0, 60), [Cast](AFeeler& Is) { Is.Kind = Cast; Is.Step = V(13, 0, 0); }), TEXT("Many Sum"));
		});
	}

	// On each channel, through one target of each of Unreal's profiles in turn
	const TPair<const TCHAR*, ELane> Lanes[] =
	{
		{ TEXT("world_static"), ELane::WorldStatic }, { TEXT("world_dynamic"), ELane::WorldDynamic }, { TEXT("pawn"), ELane::Pawn }, { TEXT("visibility"), ELane::Visibility }, { TEXT("camera"), ELane::Camera },
		{ TEXT("physics_body"), ELane::PhysicsBody }, { TEXT("vehicle"), ELane::Vehicle }, { TEXT("destructible"), ELane::Destructible }, { TEXT("projectile"), ELane::Projectile }, { TEXT("hearing"), ELane::Hearing },
	};
	for (const auto& [Name, Lane] : Lanes)
	{
		for (const bool bObjects : { false, true })
		{
			if (bObjects && (Lane == ELane::Visibility || Lane == ELane::Camera || Lane == ELane::Hearing)) continue; // Those are no kind of object
			Scene(FString(bObjects ? TEXT("for/") : TEXT("on/")) + Name, 1, FString::Printf(TEXT("A line %s %s meets one of each profile, one a few ticks."), bObjects ? TEXT("for objects of") : TEXT("on the channel"), Name), [Lane, bObjects]
			{
				int32 Number = 1;
				for (const TCHAR* Profile : { TEXT("NoCollision"), TEXT("BlockAll"), TEXT("OverlapAll"), TEXT("BlockAllDynamic"), TEXT("OverlapAllDynamic"), TEXT("IgnoreOnlyPawn"), TEXT("OverlapOnlyPawn"), TEXT("Pawn"), TEXT("Spectator"),
					TEXT("CharacterMesh"), TEXT("PhysicsActor"), TEXT("Destructible"), TEXT("InvisibleWall"), TEXT("InvisibleWallDynamic"), TEXT("Trigger"), TEXT("Ragdoll"), TEXT("Vehicle"), TEXT("UI") })
				{
					Target(V(0, 210 * Number, 0), Number, Profile);
					Number++;
				}
				Watch(TEXT("ray"), Put<AScout>(V(-500, 0, 0), [=](AScout& Is) { Is.Lane = Lane; Is.bObjects = bObjects; Is.Step = V(0, 70, 0); }), TEXT("bMet Far Whom"));
				Close();
			});
		}
	}
}
