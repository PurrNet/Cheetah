// What stops what, what overlaps what, and who hears of it: shapes, channels, profiles, and what code changes of them

#include "Engine/CollisionProfile.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "Meeting.h"
#include "Scene.h"

using namespace Against;

namespace
{
	const TCHAR* const Notes = TEXT("Touches Parts Hits Story");

	ANotedBox* Falls(const FVector& At, int32 Number = 1, TFunction<void(ANotedBox&)> Set = {})
	{
		return Put<ANotedBox>(At, [&](ANotedBox& One) { One.Number = Number; if (Set) Set(One); });
	}

	// A ramp of triangles, whose top goes up along X from 0 to 200 over 6 m
	UStaticMesh* Ramp(bool bComplex)
	{
		const TArray<FVector> Corners = { V(-300, -300, 0), V(300, -300, 0), V(300, -300, 200), V(-300, 300, 0), V(300, 300, 0), V(300, 300, 200) };
		const TArray<int32> Sides = { 0, 5, 2, 0, 3, 5, /* the slope */ 0, 1, 4, 0, 4, 3, /* under */ 1, 2, 5, 1, 5, 4, /* the back */ 0, 2, 1, 3, 4, 5 };
		return Mesh(bComplex ? TEXT("RampComplex") : TEXT("RampConvex"), Corners, Sides, bComplex);
	}

	// A body of three shapes that weighs what they do. Raise Mass To Power aside, which the match hasn't
	AHammer* Hammer(const FVector& At, const FRotator& Turn = FRotator::ZeroRotator, const FVector& Size = FVector::OneVector)
	{
		AHammer* Made = Put<AHammer>(At, Turn, Size);
		UPrimitiveComponent* const All[] = { Made->Shaft, Made->Head, Made->Knob };
		for (UPrimitiveComponent* One : All) One->SetPhysMaterialOverride(Material(0.7f, 0, -1, -1, 1, 1));
		return Made;
	}

	// Two boxes side by side along X, the second as a scene sets it
	UStaticMesh* Two(const TCHAR* Name, TFunctionRef<void(FKBoxElem&)> Set)
	{
		UStaticMesh* Made = Mesh(Name, { V(-100, -50, -50), V(100, -50, -50), V(100, 50, -50), V(-100, 50, 50) }, { 0, 2, 1, 0, 3, 2, 0, 1, 3, 1, 2, 3 }, false);
		FKAggregateGeom& Is = Made->GetBodySetup()->AggGeom;
		Is.EmptyElements();
		for (const double X : { -50, 50 })
		{
			FKBoxElem One(100, 100, 100);
			One.Center = V(X, 0, 0);
			if (X > 0) Set(One);
			Is.BoxElems.Add(One);
		}
		Made->GetBodySetup()->InvalidatePhysicsData();
		Made->GetBodySetup()->CreatePhysicsMeshes();
		return Made;
	}

	// From a little above, and not for long: how one tumbles on is the solver's
	void On(const FString& Name, const FString& Says, TFunction<void()> Under, double Z = 180, double X = 0)
	{
		Scene(TEXT("shapes/") + Name, 1, Says, [=]
		{
			Under();
			const bool bAslant = X != 0; // On one edge of it first
			Watch(TEXT("box"), Falls(V(X, 0, Z)), bAslant ? TEXT("place bHit") : TEXT("place turn bHit"));
			Watch(TEXT("ball"), Put<ANotedBall>(V(X, 200, Z)), TEXT("place bHit"));
			Watch(TEXT("pill"), Put<ANotedPill>(V(X, -200, Z + 30)), TEXT("place bHit"));
			Allow(TEXT("place"), bAslant ? 45 : 30, 3);
			Allow(TEXT("turn"), 20, 3);
			Allow(TEXT("flag"), 1, 3);
		});
	}
	// Scenery that hears of overlaps, which a Static Mesh Actor of the level's doesn't before it's told to
	UStaticMeshComponent* Hears(AStaticMeshActor* Is)
	{
		Is->GetStaticMeshComponent()->SetGenerateOverlapEvents(true);
		return Is->GetStaticMeshComponent();
	}
}

CASES(collisions)
{
	// Each shape, still, with a box, a ball and a capsule that fall on it
	On(TEXT("cube"), TEXT("Three bodies fall on a cube."), [] { Block(TEXT("Cube"), V(0, 0, 0), V(200, 800, 200)); });
	On(TEXT("cube_turned"), TEXT("Three bodies fall on a cube on its edge."), [] { Block(TEXT("Cube"), V(0, 0, 0), V(200, 800, 200), FRotator(30, 0, 0)); }, 220);
	On(TEXT("spheres"), TEXT("Three bodies fall on spheres, off their middle."), [] { for (const double Y : { -200, 0, 200 }) Block(TEXT("Sphere"), V(0, Y, 0), V(180, 180, 180)); }, 170, 20);
	On(TEXT("sphere_uneven"), TEXT("Three bodies fall on spheres in an uneven scale."), [] { for (const double Y : { -200, 0, 200 }) Block(TEXT("Sphere"), V(0, Y, 0), V(180, 180, 90)); }, 130, 20);
	On(TEXT("cylinders"), TEXT("Three bodies fall on cylinders."), [] { for (const double Y : { -200, 0, 200 }) Block(TEXT("Cylinder"), V(0, Y, 0), V(150, 150, 200)); }, 180, 10);
	On(TEXT("cylinders_lying"), TEXT("Three bodies fall on a cylinder that lies."), [] { Block(TEXT("Cylinder"), V(0, 0, 0), V(150, 150, 900), FRotator(0, 0, 90)); }, 160, 20);
	On(TEXT("cones"), TEXT("Three bodies fall on cones."), [] { for (const double Y : { -200, 0, 200 }) Block(TEXT("Cone"), V(0, Y, 0), V(180, 180, 200)); }, 170, 30);
	On(TEXT("convex"), TEXT("Three bodies fall on a ramp that is a convex hull."), [] { Block(Ramp(false), V(0, 0, 0)); }, 210, 100);
	On(TEXT("complex"), TEXT("Three bodies fall on a ramp of triangles."), [] { Block(Ramp(true), V(0, 0, 0)); }, 210, 100);
	On(TEXT("convex_turned"), TEXT("Three bodies fall on a convex ramp that is turned."), [] { Block(Ramp(false), V(0, 0, 0), V(1, 1, 1), FRotator(0, 180, 0)); }, 150, 100);
	On(TEXT("complex_uneven"), TEXT("Three bodies fall on a ramp of triangles as large as 1, 1, 2."), [] { Block(Ramp(true), V(0, 0, 0), V(1, 1, 2)); }, 340, 100);
	On(TEXT("convex_mirrored"), TEXT("Three bodies fall on a mirrored convex ramp."), [] { Block(Ramp(false), V(0, 0, 0), V(-1, 1, 1)); }, 150, 100);
	On(TEXT("complex_mirrored"), TEXT("Three bodies fall on a mirrored ramp of triangles."), [] { Block(Ramp(true), V(0, 0, 0), V(-1, 1, 1)); }, 150, 100);
	On(TEXT("on_a_parent"), TEXT("Three bodies fall on a cube whose plain parent is turned, off and twice as large."), []
	{
		AActor* Parent = Empty(V(100, 0, 0), FRotator(0, 45, 0), V(2, 2, 2));
		AActor* Is = Block(TEXT("Cube"), V(0, 0, 0), V(400, 800, 100));
		Is->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		Hang(Is, Parent);
	});
	On(TEXT("scaled_by_a_parent"), TEXT("Three bodies fall on a cube whose size its plain parent gives it."), []
	{
		AActor* Parent = Empty(V(0, 0, 0), FRotator(0, 30, 0), V(4, 8, 2));
		AActor* Is = Block(TEXT("Cube"), V(0, 0, 0), V(100, 100, 100));
		Is->GetRootComponent()->SetMobility(EComponentMobility::Movable);
		Is->AttachToActor(Parent, FAttachmentTransformRules::KeepRelativeTransform);
		Is->SetActorRelativeLocation(V(0, 0, 0));
	});
	Scene(TEXT("shapes/compound"), 3, TEXT("A hammer of two boxes and a sphere, which weighs what they do, falls on a floor."), []
	{
		Floor(Material(0.7f, 0));
		Watch(TEXT("hammer"), Hammer(V(0, 0, 200)), TEXT("place turn Weighs Middle*"));
		Soft();
		From(2);
	});
	Scene(TEXT("shapes/compound_in_the_air"), 1, TEXT("A hammer spins in the air, round its center of mass."), []
	{
		AHammer* Is = Hammer(V(0, 0, 200));
		Is->Spin = V(0, 90, 200);
		Watch(TEXT("hammer"), Is, TEXT("place turn Middle*"));
		Allow(TEXT("place"), 5);
		From(2);
	});
	Scene(TEXT("shapes/compound_as_it_begins"), 0.2, TEXT("What a hammer weighs and where its middle is, from the first tick on."), []
	{
		Watch(TEXT("hammer"), Hammer(V(0, 0, 200)), TEXT("Weighs Middle*"));
	});
	Scene(TEXT("shapes/compound_scaled"), 2, TEXT("A hammer twice as large falls."), []
	{
		Floor(Material(0.7f, 0));
		Watch(TEXT("hammer"), Hammer(V(0, 0, 300), FRotator(20, 0, 0), V(2, 2, 2)), TEXT("place turn Weighs Middle*"));
		Soft();
		From(2);
	});

	Scene(TEXT("shapes/part_without_mass"), 0.2, TEXT("What a mesh of two boxes weighs, one of which has Contribute To Mass off, and where its middle is."), []
	{
		Watch(TEXT("mesh"), Put<ANotedMesh>(V(0, 0, 200), [](ANotedMesh& Is)
		{
			Is.Shape->SetStaticMesh(Two(TEXT("PartWithoutMass"), [](FKBoxElem& One) { One.SetContributeToMass(false); }));
			Is.Shape->SetPhysMaterialOverride(Material(0.7f, 0, -1, -1, 1, 1));
		}), TEXT("Weighs Middle*"));
	});
	for (const ECollisionEnabled::Type Has : { ECollisionEnabled::QueryOnly, ECollisionEnabled::PhysicsOnly })
	{
		const bool bAsked = Has == ECollisionEnabled::QueryOnly;
		Scene(FString(TEXT("shapes/part_")) + (bAsked ? TEXT("asked_only") : TEXT("solid_only")), 1, TEXT("Two boxes fall on a mesh of two, the second of which is for queries or for physics alone."), [=]
		{
			Hears(Block(Two(bAsked ? TEXT("PartAskedOnly") : TEXT("PartSolidOnly"), [Has](FKBoxElem& One) { One.SetCollisionEnabled(Has); }), V(0, 0, 0)));
			Watch(TEXT("first"), Falls(V(-60, 0, 150), 1), TEXT("place bHit"));
			Watch(TEXT("second"), Falls(V(60, 0, 150), 2), TEXT("place bHit"));
			Allow(TEXT("place"), 15, 3);
			Allow(TEXT("flag"), 1, 3);
		});
	}

	// Every collision profile of Unreal's own
	for (const TCHAR* Profile : { TEXT("NoCollision"), TEXT("BlockAll"), TEXT("OverlapAll"), TEXT("BlockAllDynamic"), TEXT("OverlapAllDynamic"), TEXT("IgnoreOnlyPawn"), TEXT("OverlapOnlyPawn"), TEXT("Pawn"), TEXT("Spectator"), TEXT("CharacterMesh"),
		TEXT("PhysicsActor"), TEXT("Destructible"), TEXT("InvisibleWall"), TEXT("InvisibleWallDynamic"), TEXT("Trigger"), TEXT("Ragdoll"), TEXT("Vehicle"), TEXT("UI") })
	{
		Scene(FString(TEXT("profiles/")) + Profile, 1, FString::Printf(TEXT("A PhysicsActor, a Pawn and a Vehicle fall on scenery of the profile %s."), Profile), [Profile]
		{
			Hears(Block(TEXT("Cube"), V(0, 0, 0), V(200, 800, 50)))->SetCollisionProfileName(Profile);
			const auto Of = [](const TCHAR* Name, const TCHAR* Its, double Y)
			{
				ANotedBox* One = Falls(V(0, Y, 150), 1, [Its](ANotedBox& Is) { Is.Shape->SetCollisionProfileName(Its); });
				Watch(Name, One, TEXT("place Touches Parts bHit"));
			};
			Of(TEXT("object"), TEXT("PhysicsActor"), -250);
			Of(TEXT("pawn"), TEXT("Pawn"), 0);
			Of(TEXT("vehicle"), TEXT("Vehicle"), 250);
			Allow(TEXT("place"), 10, 3);
			Allow(TEXT("flag"), 1, 2);
			Allow(TEXT("count"), 1, 2);
		});
		Scene(FString(TEXT("profiles/body_")) + Profile, 1, FString::Printf(TEXT("A body of the profile %s falls on a floor, through a zone, and beside a body it would land on."), Profile), [Profile]
		{
			Hears(Floor());
			Watch(TEXT("body"), Falls(V(0, 0, 300), 1, [Profile](ANotedBox& Is) { Is.Shape->SetCollisionProfileName(Profile); }), TEXT("place Touches Parts bHit"));
			Watch(TEXT("zone"), Put<AZone>(V(0, 0, 150), [](AZone& Is) { Is.Number = 2; }), TEXT("Touches Parts Story"));
			Allow(TEXT("flag"), 1, 2);
			Allow(TEXT("place"), 10, 3);
			Allow(TEXT("count"), 1, 2);
			Allow(TEXT("word"), 1, 2);
		});
	}
	// Responses of a body's own: what's the weaker of the two holds
	const TPair<const TCHAR*, ECollisionResponse> Responses[] = { { TEXT("ignores"), ECR_Ignore }, { TEXT("overlaps"), ECR_Overlap }, { TEXT("blocks"), ECR_Block } };
	for (const auto& [Mine, Its] : Responses)
	{
		for (const auto& [Theirs, Other] : Responses)
		{
			Scene(FString::Printf(TEXT("responses/%s_%s"), Mine, Theirs), 1, FString::Printf(TEXT("A Projectile that %s WorldStatic falls on scenery that %s Projectiles."), Mine, Theirs), [Its, Other]
			{
				UStaticMeshComponent* Under = Hears(Block(TEXT("Cube"), V(0, 0, 0), V(200, 200, 50)));
				Under->SetCollisionResponseToChannel(ECC_GameTraceChannel1, Other);
				ANotedBox* One = Falls(V(0, 0, 150), 1, [Its](ANotedBox& Is)
				{
					Is.Shape->SetCollisionObjectType(ECC_GameTraceChannel1);
					Is.Shape->SetCollisionResponseToAllChannels(ECR_Block);
					Is.Shape->SetCollisionResponseToChannel(ECC_WorldStatic, Its);
				});
				Watch(TEXT("body"), One, TEXT("place Touches Parts bHit"));
				Allow(TEXT("place"), 10, 3);
				Allow(TEXT("flag"), 1, 2);
				Allow(TEXT("count"), 1, 2);
			});
		}
	}
	Scene(TEXT("responses/between_bodies"), 1.5, TEXT("Two bodies on a floor, one of which ignores the other's channel, go through each other, and two others don't."), []
	{
		Floor(Material(0, 0), 6000);
		for (const bool bIgnores : { false, true })
		{
			const double Y = bIgnores ? 300 : -300;
			Watch(bIgnores ? TEXT("ignores") : TEXT("blocks"), Falls(V(-300, Y, 31), 1, [=](ANotedBox& Is) { Is.Speed = V(600, 0, 0); Is.Shape->SetPhysMaterialOverride(Material(0, 0)); if (bIgnores) Is.Shape->SetCollisionResponseToChannel(ECC_PhysicsBody, ECR_Ignore); }), TEXT("place bHit"));
			Watch(bIgnores ? TEXT("ignored") : TEXT("blocked"), Falls(V(0, Y, 31), 2, [](ANotedBox& Is) { Is.Shape->SetPhysMaterialOverride(Material(0, 0)); }), TEXT("place bHit"));
		}
		Soft();
		Allow(TEXT("flag"), 1, 3);
	});

	// What code changes as they go
	const TPair<const TCHAR*, EChange> Changes[] =
	{
		{ TEXT("enabled_none"), EChange::EnabledNone }, { TEXT("enabled_query"), EChange::EnabledQuery }, { TEXT("enabled_physics"), EChange::EnabledPhysics }, { TEXT("enabled_all"), EChange::EnabledAll },
		{ TEXT("actor_off"), EChange::ActorOff }, { TEXT("actor_off_and_on"), EChange::ActorOffAndOn }, { TEXT("ignore_static"), EChange::IgnoreStatic }, { TEXT("overlap_static"), EChange::OverlapStatic },
		{ TEXT("ignore_all"), EChange::IgnoreAll }, { TEXT("become_pawn"), EChange::BecomePawn }, { TEXT("larger"), EChange::Larger }, { TEXT("smaller"), EChange::Smaller }, { TEXT("destroy"), EChange::Destroy }, { TEXT("away"), EChange::Away },
	};
	for (const auto& [Name, Change] : Changes)
	{
		Scene(FString(TEXT("changed/")) + Name, 2, FString::Printf(TEXT("A box falls on a floor in a zone, and at a tick code changes it: %s."), Name), [Change]
		{
			Hears(Floor(nullptr, 4000));
			Watch(TEXT("box"), Falls(V(0, 0, 180), 1, [Change](ANotedBox& Is) { Is.Change = Change; }), TEXT("place Touches Parts there"));
			Watch(TEXT("zone"), Put<AZone>(V(0, 0, 60), [](AZone& Is) { Is.Number = 2; }), TEXT("Touches Parts Story"));
			Allow(TEXT("place"), 25, 3);
			Allow(TEXT("count"), 1, 2);
			Allow(TEXT("word"), 1, 2);
		});
	}
	for (const float Becomes : { 15.0f, 60.0f })
	{
		Scene(FString::Printf(TEXT("changed/radius_%.0f"), Becomes), 2, TEXT("A ball that lies gets another radius."), [Becomes]
		{
			Floor();
			Watch(TEXT("ball"), Put<ANotedBall>(V(0, 0, 31), [Becomes](ANotedBall& Is) { Is.Becomes = Becomes; }), TEXT("place"));
			Soft();
		});
	}
	for (int32 How = 1; How < 4; How++)
	{
		Scene(FString::Printf(TEXT("changed/capsule_%d"), How), 2, TEXT("A capsule that stands gets another size, half height or radius."), [How]
		{
			Floor();
			Watch(TEXT("pill"), Put<ANotedPill>(V(0, 0, 61), [How](ANotedPill& Is) { Is.How = How; }), TEXT("place"));
			Allow(TEXT("place"), 12, 4);
		});
	}

	// Zones: who hears of whom, how often and in which order
	Scene(TEXT("zones/through"), 1.5, TEXT("A box falls through a zone."), []
	{
		Watch(TEXT("box"), Falls(V(0, 0, 300)), Notes);
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 0), [](AZone& Is) { Is.Number = 2; }), Notes);
	});
	Scene(TEXT("zones/starts_inside"), 1, TEXT("A box starts in a zone and falls out of it."), []
	{
		Watch(TEXT("box"), Falls(V(0, 0, 0)), Notes);
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 0), [](AZone& Is) { Is.Number = 2; }), Notes);
	});
	Scene(TEXT("zones/one_after_another"), 2, TEXT("A box falls through three zones, one of which begins in the one before."), []
	{
		Watch(TEXT("box"), Falls(V(0, 0, 300)), Notes);
		int32 Number = 2;
		for (const double Z : { 0, -90, -400 }) { Put<AZone>(V(0, 0, Z), [&](AZone& Is) { Is.Number = Number++; }); }
	});
	Scene(TEXT("zones/several_at_once"), 1.5, TEXT("Three boxes side by side fall into a zone in one tick."), []
	{
		for (int32 i = 0; i < 3; i++) Falls(V(0, -70 + 70 * i, 300), 3 - i);
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 0), [](AZone& Is) { Is.Number = 9; }), TEXT("Touches Parts"));
	});
	Scene(TEXT("zones/of_two_shapes"), 1.5, TEXT("A box falls through a zone of two shapes that overlap: one touch, and one parting."), []
	{
		Watch(TEXT("box"), Falls(V(0, 0, 300)), Notes);
		Watch(TEXT("zone"), Put<ATwoZones>(V(0, 0, 0), [](ATwoZones& Is) { Is.Number = 2; }), Notes);
	});
	Scene(TEXT("zones/a_hammer"), 1.5, TEXT("A body of three shapes falls through a zone: one touch, and one parting."), []
	{
		Watch(TEXT("hammer"), Put<AHammer>(V(0, 0, 300), [](AHammer& Is) { Is.Number = 1; }), TEXT("Touches Parts Story"));
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 0), [](AZone& Is) { Is.Number = 2; }), TEXT("Touches Parts Story"));
		Allow(TEXT("count"), 1, 2);
		Allow(TEXT("word"), 1, 2);
	});
	Scene(TEXT("zones/comes_to_it"), 1.5, TEXT("A zone that code moves comes over a box that lies on a floor, and goes on."), []
	{
		Floor(nullptr, 4000);
		Watch(TEXT("box"), Falls(V(0, 0, 30.5)), TEXT("Touches Parts"));
		Watch(TEXT("zone"), Put<AZone>(V(-300, 0, 60), [](AZone& Is) { Is.Number = 2; Is.Speed = V(500, 0, 0); }), Notes);
	});
	Scene(TEXT("zones/deaf"), 1.5, TEXT("A box falls through a zone whose Generate Overlap Events is off: nobody hears of it."), []
	{
		Watch(TEXT("box"), Falls(V(0, 0, 300)), Notes);
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 0), [](AZone& Is) { Is.Number = 2; Is.Shape->SetGenerateOverlapEvents(false); }), Notes);
	});
	Scene(TEXT("zones/falls_deaf"), 1.5, TEXT("A box whose own Generate Overlap Events is off falls through a zone."), []
	{
		Watch(TEXT("box"), Falls(V(0, 0, 300), 1, [](ANotedBox& Is) { Is.Shape->SetGenerateOverlapEvents(false); }), Notes);
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 0), [](AZone& Is) { Is.Number = 2; }), Notes);
	});
	Scene(TEXT("zones/over_scenery"), 1.5, TEXT("A zone that code moves comes over scenery."), []
	{
		Block(TEXT("Cube"), V(0, 0, 0), V(50, 50, 50));
		Watch(TEXT("zone"), Put<AZone>(V(-300, 0, 0), [](AZone& Is) { Is.Number = 2; Is.Speed = V(500, 0, 0); }), Notes);
	});
	Scene(TEXT("zones/two_of_them"), 1.5, TEXT("A zone that code moves comes over another."), []
	{
		Watch(TEXT("still"), Put<AZone>(V(0, 0, 0), [](AZone& Is) { Is.Number = 1; }), Notes);
		Watch(TEXT("goes"), Put<AZone>(V(-300, 0, 0), [](AZone& Is) { Is.Number = 2; Is.Speed = V(500, 0, 0); }), Notes);
	});
	Scene(TEXT("zones/is_destroyed"), 1.5, TEXT("A zone with a box in it is destroyed."), []
	{
		Hears(Floor());
		Watch(TEXT("box"), Falls(V(0, 0, 180)), TEXT("Touches Parts Story"));
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 60), [](AZone& Is) { Is.Number = 2; Is.GoneAt = 60; }), TEXT("there Touches"));
	});
	Scene(TEXT("zones/is_turned_off"), 1.5, TEXT("A zone with a box in it has its collision turned off."), []
	{
		Hears(Floor());
		Watch(TEXT("box"), Falls(V(0, 0, 180)), TEXT("Touches Parts Story"));
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 60), [](AZone& Is) { Is.Number = 2; Is.OffAt = 60; }), TEXT("Touches Parts Story"));
	});
	Scene(TEXT("zones/goes_deaf"), 1.5, TEXT("A box falls into a zone that code moves, which goes deaf with the box in it, and hears again."), []
	{
		Floor();
		Watch(TEXT("box"), Falls(V(0, 0, 180)), TEXT("Touches Parts Story"));
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 60), [](AZone& Is) { Is.Number = 2; Is.Speed = V(20, 0, 0); Is.DeafAt = 50; Is.HearsAt = 70; }), Notes);
	});
	Scene(TEXT("zones/hears_late"), 1.5, TEXT("A zone that is deaf as it's made hears from the 40th step on, with a box already in it."), []
	{
		Floor();
		Watch(TEXT("box"), Falls(V(0, 0, 30.5)), TEXT("Touches Parts Story"));
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 60), [](AZone& Is) { Is.Number = 2; Is.Speed = V(20, 0, 0); Is.Shape->SetGenerateOverlapEvents(false); Is.HearsAt = 40; }), Notes);
	});
	Scene(TEXT("zones/goes_deaf_still"), 1.5, TEXT("A zone that stands still goes deaf with a box at rest in it, and hears again."), []
	{
		Floor();
		Watch(TEXT("box"), Falls(V(0, 0, 180)), TEXT("Touches Parts Story"));
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 60), [](AZone& Is) { Is.Number = 2; Is.DeafAt = 60; Is.HearsAt = 75; }), Notes);
	});
	Scene(TEXT("zones/grows"), 1, TEXT("A zone grows over a box beside it."), []
	{
		Floor();
		Watch(TEXT("box"), Falls(V(200, 0, 30.5)), Notes);
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 60), [](AZone& Is) { Is.Number = 2; Is.GrowAt = 30; }), Notes);
	});
	Scene(TEXT("zones/too_fast"), 1, TEXT("A box flies through a thin zone at 60 m/s."), []
	{
		Watch(TEXT("box"), Falls(V(-1000, 0, 0), 1, [](ANotedBox& Is) { Is.Speed = V(6000, 0, 0); }), Notes);
		Watch(TEXT("zone"), Put<AZone>(V(0, 0, 0), [](AZone& Is) { Is.Number = 2; Is.Shape->SetBoxExtent(V(2, 200, 200)); }), Notes);
	});

	// Event Hit
	Scene(TEXT("hits/a_floor"), 1.5, TEXT("A box lands on a floor: who is hit, where and which way."), []
	{
		Floor();
		Watch(TEXT("box"), Falls(V(0, 0, 300)), TEXT("Touches Hits HitAt* HitWay"));
		Allow(TEXT("place"), 95, 2); // Which corner is said is the solver's
		Allow(TEXT("count"), 1, 2);
	});
	Scene(TEXT("hits/each_other"), 1, TEXT("A ball runs into a box in the air: both hear of it."), []
	{
		Watch(TEXT("ball"), Put<ANotedBall>(V(0, 0, 200), [](ANotedBall& Is) { Is.Number = 2; }), TEXT("Touches Hits HitWay Story"));
		Watch(TEXT("box"), Falls(V(0, 0, 0), 1, [](ANotedBox& Is) { Is.Speed = V(0, 0, 500); }), TEXT("Touches Hits HitWay Story"));
		Allow(TEXT("number"), 5, 2);
		Allow(TEXT("count"), 1, 2);
		Allow(TEXT("word"), 1, 2);
	});
	Scene(TEXT("hits/slides"), 1.5, TEXT("A box slides over a floor made of tiles, and catches on none."), []
	{
		for (int32 i = 0; i < 10; i++) Block(TEXT("Cube"), V(-400 + 200 * i, 0, -50), V(200, 400, 100), FRotator::ZeroRotator, Material(0.2f, 0));
		Watch(TEXT("box"), Falls(V(-400, 0, 30.5), 1, [](ANotedBox& Is) { Is.Speed = V(900, 0, 0); Is.Shape->SetPhysMaterialOverride(Material(0.2f, 0)); }), TEXT("place turn"));
		Soft();
	});
}
