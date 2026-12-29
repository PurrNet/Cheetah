---
title: Navigation
features: []
---

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

:::unity godot godot-csharp unreal
The ground is the navigation mesh you bake in your editor, or, for a level made in code,
[triangles your code gives](#a-navigation-mesh-made-in-code).

## The ground you bake
:::

:::unity
Bake it as for Unity's own agents: a **NavMesh Surface** (the AI Navigation package) with **Bake** pressed, or the older
Navigation window's **Bake**, and the scene saved. Then ask from any simulated code. There is nothing to add to the scene.

```csharp unity project=baked
using System.Collections.Generic;

public class Guard : SimulatedIdentity
{
    public Vector3 goal = new Vector3(8f, 0f, 8f);
    public float speed = 3f;
    public bool cutOff;

    [Simulate]
    void Walk()
    {
        var corners = new List<Vector3>();
        cutOff = Navigation.FindPath(transform.position, goal, corners) != Navigation.PathStatus.Complete;
        foreach (var corner in corners)
        {
            if (Vector3.Distance(transform.position, corner) < 0.05f) continue;     // it stands there already
            transform.localPosition = Vector3.MoveTowards(transform.position, corner, speed * Match.deltaTime);
            break;
        }
    }
}
```

| Call | Gives |
|---|---|
| `Navigation.FindPath(from, to, corners)` | The path's corners in `corners`, and `Navigation.PathStatus`: `Complete`; `Partial`, as near as it gets; or `Invalid`, with no ground to walk |
| `Navigation.Nearest(point, out onGround)` | The nearest walkable point, and `false` with no ground |
| `Navigation.Raycast(from, to, out stop)` | `true` when the walk leaves the ground, and `stop`, where it does |
| `Navigation.For("Large").FindPath(...)` | The same three, over the NavMesh baked for another agent type, by its name in the Navigation window |

Each takes an area mask before its last argument, to walk some areas alone: `1 << 3` is the area with the number 3 in the
Navigation window. An area's cost counts as it does for Unity's agents.

```csharp unity project=baked
using System.Collections.Generic;

public class Cart : SimulatedIdentity
{
    const int Roads = 1 << 3;     // the Navigation window's area 3

    public Vector3 depot;
    public List<Vector3> road = new List<Vector3>();
    public List<Vector3> wayForATruck = new List<Vector3>();

    [On<Events.Spawned>]
    void Plan()
    {
        Navigation.FindPath(transform.position, depot, Roads, road);
        Navigation.For("Large").FindPath(transform.position, depot, wayForATruck);
    }
}
```

A NavMesh Surface on a simulated object, or under one, moves and turns with it.
:::

:::godot godot-csharp
Bake it as for Godot's own agents: a **NavigationRegion3D** with **Bake NavigationMesh** pressed, and the scene saved. Then
ask from any simulated code. There is nothing to add to the scene.
:::

:::godot
```gdscript godot project=baked file=guard.gd
class_name Guard
extends SimulatedIdentity

var goal := Vector3(8.0, 0.0, 8.0)
var speed := 3.0
var cut_off := false


#@simulate
func _walk(delta: float) -> void:
	var corners: Array[Vector3] = []
	cut_off = Navigation.find_path(position, goal, corners) != Navigation.PathStatus.COMPLETE
	for corner in corners:
		if position.distance_to(corner) < 0.05:     # it stands there already
			continue
		position = position.move_toward(corner, speed * delta)
		break
```

| Call | Gives |
|---|---|
| `Navigation.find_path(from, to, corners)` | The path's corners in `corners`, and `Navigation.PathStatus`: `COMPLETE`; `PARTIAL`, as near as it gets; or `INVALID`, with no ground to walk |
| `Navigation.nearest(point)` | `found`, `false` with no ground, and `point`, the nearest walkable one |
| `Navigation.raycast(from, to)` | `hit`, true when the walk leaves the ground, and `point`, where it does |

Each takes a mask of navigation layers last, to walk only the regions on them: `1 << 1` is layer 2. Travel and enter costs
count as they do for Godot's agents. For a larger agent, bake a region with its radius on a layer of its own.
:::

:::godot-csharp
```csharp godot-csharp project=baked file=Guard.cs
using System.Collections.Generic;

public partial class Guard : SimulatedIdentity
{
    public Vector3 Goal = new Vector3(8f, 0f, 8f);
    public float Speed = 3f;
    public bool CutOff;

    [Simulate]
    void Walk()
    {
        var corners = new List<Vector3>();
        CutOff = Navigation.FindPath(Position, Goal, corners) != Navigation.PathStatus.Complete;
        foreach (var corner in corners)
        {
            if (Position.DistanceTo(corner) < 0.05f) continue;     // it stands there already
            Position = Position.MoveToward(corner, Speed * Match.DeltaTime);
            break;
        }
    }
}
```

| Call | Gives |
|---|---|
| `Navigation.FindPath(from, to, corners)` | The path's corners in `corners`, and `Navigation.PathStatus`: `Complete`; `Partial`, as near as it gets; or `Invalid`, with no ground to walk |
| `Navigation.Nearest(point, out onGround)` | The nearest walkable point, and `false` with no ground |
| `Navigation.Raycast(from, to, out stop)` | `true` when the walk leaves the ground, and `stop`, where it does |

Each takes a mask of navigation layers before its last argument, to walk only the regions on them: `1 << 1` is layer 2.
Travel and enter costs count as they do for Godot's agents. For a larger agent, bake a region with its radius on a layer of
its own.
:::

:::unreal
Make it as for Unreal's own AI: a **Nav Mesh Bounds Volume** round the level's ground, **Build > Build Paths**, and the level
saved. Then ask from any simulated code. There is nothing to add to the level.

```cpp unreal project=baked file=Guard.h
UCLASS()
class AGuard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FVector Goal = FVector(800, 800, 0);
	UPROPERTY(EditAnywhere) float Speed = 300;
	UPROPERTY() bool bCutOff = false;

	SIMULATE() void Walk()
	{
		TArray<FVector> Corners;
		bCutOff = FMatchNavigation::FindPath(GetActorLocation(), Goal, Corners) != EPathStatus::Complete;
		for (const FVector& Corner : Corners)
		{
			if (FVector::Dist(GetActorLocation(), Corner) < 5) continue;     // it stands there already
			SetActorLocation(FMath::VInterpConstantTo(GetActorLocation(), Corner, Match::DeltaTime(), Speed));
			break;
		}
	}
};
```

| Call | Gives |
|---|---|
| `FMatchNavigation::FindPath(From, To, Corners)` | The path's corners in `Corners`, and an `EPathStatus`: `Complete`; `Partial`, as near as it gets; or `Invalid`, with no ground to walk |
| `FMatchNavigation::Nearest(Point, OnGround)` | The nearest walkable point, and `false` with no ground |
| `FMatchNavigation::Raycast(From, To, Stop)` | `true` when the walk leaves the ground, and `Stop`, where it does |
| `FMatchNavigation::For(TEXT("Large")).FindPath(...)` | The same three, over the ground of another agent, by its name in Project Settings > Navigation System |
| `FMatchNavigation::MaskOf(UNavArea_Road::StaticClass())` | The bit of an area in an area mask |

Each of the three takes an area mask last, to walk some areas alone: `MaskOf(...)` for that one, and `~MaskOf(...)` for all the
others. An area's cost counts as it does for Unreal's AI. C++ that names an area's class needs `"NavigationSystem"` in the
project's `.Build.cs`.

```cpp unreal project=baked file=Cart.h
#pragma once

#include "CoreMinimal.h"
#include "NavAreas/NavArea_Obstacle.h"
#include "Simulated.h"
#include "Cart.generated.h"

UCLASS()
class ACart : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) FVector Depot = FVector::ZeroVector;
	UPROPERTY() TArray<FVector> Round;
	UPROPERTY() TArray<FVector> WayForATruck;

	ON(Spawned) void Plan()
	{
		const int32 Obstacles = FMatchNavigation::MaskOf(UNavArea_Obstacle::StaticClass());
		FMatchNavigation::FindPath(GetActorLocation(), Depot, Round, ~Obstacles);
		FMatchNavigation::For(TEXT("Large")).FindPath(GetActorLocation(), Depot, WayForATruck);
	}
};
```

In a Blueprint they are nodes under Cheetah > Match > Navigation, with the agent and the area mask as pins. World Partition's
levels and sublevels have their ground in the match whole.
:::

:::unity godot godot-csharp unreal
A search costs far more than a step. With many walkers, keep the corners in a field, and ask again when the goal has moved.

What it doesn't do yet:

- **The ground is as it was baked.** An obstacle or a new wall doesn't cut into it while the match plays.
- **Links aren't walked**: a jump, a ladder or a door between two pieces of ground.
- **Nothing walks by itself or steers round others.** Your code follows the corners.
:::

:::unity godot godot-csharp unreal
## A navigation mesh made in code
:::

A level made in code gives its walkable triangles itself, to a `Navigation.NavMesh`. Up is +Y, and the triangles face up.
Build one from a mesh (see [Procedural geometry](geometry.md)), keep it in a field, and query it each tick.

:::unreal
In Unreal it is `FMatchNavMesh`, over an `FMatchMesh`, with Z up and lengths in centimeters. Only triangles that face up are
walked on, so a box is its top.
:::

The first corner is the start projected onto the mesh. On open ground a direct path usually
has just two corners, the start and the goal. A turn can lie on a tile edge, and adjacent corners
can coincide. Skip points already within reach. If none remain, stay put. On a partial path the
last point is reachable even though the goal is beyond it.

```csharp unity
using System.Collections.Generic;

public class Walker : SimulatedIdentity
{
    public Navigation.NavMesh nav;
    public Vector3 goal = new Vector3(8f, 0f, 8f);
    public Vector3 nextCorner;
    public bool blocked;

    [On<Events.EarlySpawned>]
    void BuildNav()
    {
        var ground = new Geometry.Mesh();
        ground.AddGrid(Vector3.zero, new Vector2(20f, 20f), new Vector2Int(8, 8));
        nav = Navigation.NavMesh.FromMesh(ground);     // built and ready
    }

    [Simulate]
    void Walk()
    {
        var corners = new List<Vector3>();
        var status = nav.FindPath(transform.position, goal, corners);
        nextCorner = transform.position;
        if (status != Navigation.PathStatus.Invalid)
        {
            for (int i = 0; i < corners.Count; i++)
            {
                if (Vector3.Distance(transform.position, corners[i]) <= 0.01f) continue;
                nextCorner = corners[i];
                break;
            }
        }

        blocked = nav.Raycast(transform.position, goal, out Vector3 stop);
        if (nav.Nearest(goal, out Vector3 onGround) >= 0)
            goal = onGround;
    }
}
```

```gdscript godot file=walker.gd
class_name Walker
extends SimulatedIdentity

var nav: Navigation.NavMesh
var goal := Vector3(8.0, 0.0, 8.0)
var next_corner := Vector3.ZERO
var blocked := false


#@on(early_spawned)
func _build_nav() -> void:
	var ground := Geometry.MeshData.new()
	ground.add_grid(Vector3.ZERO, Vector2(20.0, 20.0), Vector2i(8, 8))
	nav = Navigation.NavMesh.from_mesh(ground)          # built and ready


#@simulate
func _walk(_delta: float) -> void:
	var corners: Array[Vector3] = []
	var status := nav.find_path(position, goal, corners)
	next_corner = position
	if status != Navigation.PathStatus.INVALID:
		for i in range(corners.size()):
			if position.distance_to(corners[i]) <= 0.01:
				continue
			next_corner = corners[i]
			break

	blocked = nav.raycast(position, goal).hit
	var near := nav.nearest(goal)
	if near.found:
		goal = near.point
```

```csharp godot-csharp file=Walker.cs
using System.Collections.Generic;

public partial class Walker : SimulatedIdentity
{
    public Navigation.NavMesh Nav;
    public Vector3 Goal = new Vector3(8f, 0f, 8f);
    public Vector3 NextCorner;
    public bool Blocked;

    [On<Events.EarlySpawned>]
    void BuildNav()
    {
        var ground = new Geometry.Mesh();
        ground.AddGrid(Vector3.Zero, new Vector2(20f, 20f), new Vector2I(8, 8));
        Nav = Navigation.NavMesh.FromMesh(ground);     // built and ready
    }

    [Simulate]
    void Walk()
    {
        var corners = new List<Vector3>();
        var status = Nav.FindPath(Position, Goal, corners);
        NextCorner = Position;
        if (status != Navigation.PathStatus.Invalid)
        {
            for (int i = 0; i < corners.Count; i++)
            {
                if (Position.DistanceTo(corners[i]) <= 0.01f) continue;
                NextCorner = corners[i];
                break;
            }
        }

        Blocked = Nav.Raycast(Position, Goal, out Vector3 stop);
        if (Nav.Nearest(Goal, out Vector3 onGround) >= 0)
            Goal = onGround;
    }
}
```

```ts web
import { Events, Geometry, Navigation, on, PathStatus, Simulated, simulate, Vec2, Vec3 } from "@purrnet/cheetah";

export class Walker extends Simulated {
    nav = new Navigation.NavMesh();
    goal = new Vec3(8, 0, 8);
    nextCorner = Vec3.zero;
    blocked = false;

    @on(Events.EarlySpawned)
    buildNav() {
        const ground = new Geometry.Mesh();
        ground.addGrid(Vec3.zero, new Vec2(20, 20), 8, 8);
        this.nav = Navigation.NavMesh.fromMesh(ground);    // built and ready
    }

    @simulate walk() {
        const path = this.nav.findPath(this.position, this.goal);
        this.nextCorner = this.position;
        if (path.status !== PathStatus.Invalid) {
            for (let i = 0; i < path.corners.length; i++) {
                if (this.position.distance(path.corners[i]) <= 0.01) continue;
                this.nextCorner = path.corners[i];
                break;
            }
        }

        this.blocked = this.nav.raycast(this.position, this.goal).hit;
        const near = this.nav.nearest(this.goal);
        if (near.found) this.goal = near.point;
    }
}
```

```cpp unreal
UCLASS()
class AWalker : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FMatchNavMesh Nav;
	UPROPERTY() FVector Goal = FVector(800, 800, 0);
	UPROPERTY() FVector NextCorner = FVector::ZeroVector;
	UPROPERTY() bool bBlocked = false;

	ON(EarlySpawned) void BuildNav()
	{
		FMatchMesh Ground;
		Ground.AddGrid(FVector::ZeroVector, FVector2D(2000, 2000), FIntPoint(8, 8));
		Nav = FMatchNavMesh::FromMesh(Ground);                   // built and ready
	}

	SIMULATE() void Walk()
	{
		TArray<FVector> Corners;
		const EPathStatus Status = Nav.FindPath(GetActorLocation(), Goal, Corners);
		NextCorner = GetActorLocation();
		if (Status != EPathStatus::Invalid)
		{
			for (const FVector& Corner : Corners)
			{
				if (FVector::Dist(GetActorLocation(), Corner) <= 1) continue;
				NextCorner = Corner;
				break;
			}
		}

		FVector Stop, OnGround;
		bBlocked = Nav.Raycast(GetActorLocation(), Goal, Stop);
		if (Nav.Nearest(Goal, OnGround) >= 0) Goal = OnGround;
	}
};
```

:::unity
Unity's own `NavMeshAgent`, and the rest of `UnityEngine.AI`, stay outside simulated code.
:::

:::godot godot-csharp
Godot's own `NavigationAgent3D` and `NavigationServer3D` stay outside simulated code.
:::

:::unreal
Unreal's own navigation system and an AI Controller's Move To stay this machine's.
:::

## What it answers

:::unity godot-csharp
| Call | Gives |
|---|---|
| `Navigation.NavMesh.FromMesh(mesh)` | A navigation mesh built from a `Geometry.Mesh`, ready to ask |
| `nav.FindPath(from, to, corners)` | The path's corners in `corners`, and `Navigation.PathStatus`: `Complete`; `Partial`, as near as it gets; or `Invalid` |
| `nav.Nearest(point, out onSurface)` | The nearest walkable triangle's index (`-1` if none), and the nearest walkable point |
| `nav.Raycast(from, to, out hit)` | `true` when the walk leaves the walkable surface, and `hit`, where it leaves |
| `nav.TriangleCount()` | How many triangles it has |
| `nav.Build()` | Builds it again after you change its lists (`true` when the triangles are valid) |
:::

:::godot
| Call | Gives |
|---|---|
| `Navigation.NavMesh.from_mesh(mesh)` | A navigation mesh built from a `Geometry.MeshData`, ready to ask |
| `nav.find_path(from, to, corners)` | The path's corners in `corners`, and `Navigation.PathStatus`: `COMPLETE`; `PARTIAL`, as near as it gets; or `INVALID` |
| `nav.nearest(point)` | `found`, `triangle` (`-1` if none), and `point`, the nearest walkable one |
| `nav.raycast(from, to)` | `hit`, true when the walk leaves the walkable surface, and `point`, where it stops |
| `nav.triangle_count()` | How many triangles it has |
| `nav.build()` | Builds it again after you change its lists (`true` when the triangles are valid) |
:::

:::web
| Call | Gives |
|---|---|
| `Navigation.NavMesh.fromMesh(mesh)` | A navigation mesh built from a `Geometry.Mesh`, ready to ask |
| `nav.findPath(from, to)` | `status` (`PathStatus.Complete`; `Partial`, as near as it gets; or `Invalid`) and `corners` |
| `nav.nearest(point)` | `found`, `triangle` (`-1` if none), and `point`, the nearest walkable one |
| `nav.raycast(from, to)` | `hit`, true when the walk leaves the walkable surface, and `point`, where it stops |
| `nav.triangleCount()` | How many triangles it has |
| `nav.build()` | Builds it again after you change its lists (`true` when the triangles are valid) |
:::

:::unreal
| Call | Gives |
|---|---|
| `FMatchNavMesh::FromMesh(Mesh)` | A navigation mesh built from an `FMatchMesh`, ready to ask |
| `Nav.FindPath(From, To, Corners)` | The path's corners in `Corners`, and an `EPathStatus`: `Complete`; `Partial`, as near as it gets; or `Invalid` |
| `Nav.Nearest(Point, OnSurface)` | The nearest walkable triangle's index (`-1` if none), and the nearest walkable point |
| `Nav.Raycast(From, To, Hit)` | `true` when the walk leaves the walkable surface, and `Hit`, where it leaves |
| `Nav.TriangleCount()` | How many triangles it has |

In a Blueprint they are nodes under Cheetah > Match > Navigation.
:::

A path starts and ends at the walkable points nearest to the two you give.

## A grid with blocked cells

A floor of open cells and walls, as in a maze or a tile game: put a tile in each open cell and leave the blocked ones
out. A navigation mesh needs no weld: it joins triangles where their corners meet, so paths cross from tile to tile
and go around the gaps.

```csharp unity
using System.Collections.Generic;

public class MazeNav : SimulatedIdentity
{
    public Navigation.NavMesh nav;
    public bool reached;
    public int turns;

    [On<Events.EarlySpawned>]
    void BuildNav()
    {
        var floor = new Geometry.Mesh();
        for (int z = 0; z < 5; z++)
            for (int x = 0; x < 5; x++)
                if (x != 2 || z == 4)   // a wall along x = 2, with a gap at the far end
                    floor.AddGrid(new Vector3(x + 0.5f, 0f, z + 0.5f), Vector2.one, Vector2Int.one);   // a 1 by 1 tile
        nav = Navigation.NavMesh.FromMesh(floor);
    }

    // From one side of the wall to the other: Complete, around the wall through the gap
    [Simulate]
    void Plan()
    {
        var corners = new List<Vector3>();
        reached = nav.FindPath(new Vector3(0.5f, 0f, 0.5f), new Vector3(4.5f, 0f, 0.5f), corners) == Navigation.PathStatus.Complete;
        turns = corners.Count;
    }
}
```

```gdscript godot file=maze_nav.gd
class_name MazeNav
extends SimulatedIdentity

var nav: Navigation.NavMesh
var reached := false
var turns := 0


#@on(early_spawned)
func _build_nav() -> void:
	var floor := Geometry.MeshData.new()
	for z in 5:
		for x in 5:
			if x != 2 or z == 4:   # a wall along x = 2, with a gap at the far end
				floor.add_grid(Vector3(x + 0.5, 0.0, z + 0.5), Vector2.ONE, Vector2i.ONE)   # a 1 by 1 tile
	nav = Navigation.NavMesh.from_mesh(floor)


# From one side of the wall to the other: COMPLETE, around the wall through the gap
#@simulate
func _plan(_delta: float) -> void:
	var corners: Array[Vector3] = []
	reached = nav.find_path(Vector3(0.5, 0.0, 0.5), Vector3(4.5, 0.0, 0.5), corners) == Navigation.PathStatus.COMPLETE
	turns = corners.size()
```

```csharp godot-csharp file=MazeNav.cs
using System.Collections.Generic;

public partial class MazeNav : SimulatedIdentity
{
    public Navigation.NavMesh Nav;
    public bool Reached;
    public int Turns;

    [On<Events.EarlySpawned>]
    void BuildNav()
    {
        var floor = new Geometry.Mesh();
        for (int z = 0; z < 5; z++)
            for (int x = 0; x < 5; x++)
                if (x != 2 || z == 4)   // a wall along x = 2, with a gap at the far end
                    floor.AddGrid(new Vector3(x + 0.5f, 0f, z + 0.5f), Vector2.One, Vector2I.One);   // a 1 by 1 tile
        Nav = Navigation.NavMesh.FromMesh(floor);
    }

    // From one side of the wall to the other: Complete, around the wall through the gap
    [Simulate]
    void Plan()
    {
        var corners = new List<Vector3>();
        Reached = Nav.FindPath(new Vector3(0.5f, 0f, 0.5f), new Vector3(4.5f, 0f, 0.5f), corners) == Navigation.PathStatus.Complete;
        Turns = corners.Count;
    }
}
```

```ts web file=maze-nav.ts
import { Events, Geometry, Navigation, on, PathStatus, Simulated, simulate, Vec2, Vec3, type i32 } from "@purrnet/cheetah";

export class MazeNav extends Simulated {
    nav = new Navigation.NavMesh();
    reached = false;
    turns: i32 = 0;

    @on(Events.EarlySpawned)
    buildNav() {
        const floor = new Geometry.Mesh();
        for (let z = 0; z < 5; z++)
            for (let x = 0; x < 5; x++)
                if (x !== 2 || z === 4)   // a wall along x = 2, with a gap at the far end
                    floor.addGrid(new Vec3(x + 0.5, 0, z + 0.5), new Vec2(1, 1), 1, 1);   // a 1 by 1 tile
        this.nav = Navigation.NavMesh.fromMesh(floor);
    }

    // From one side of the wall to the other: Complete, around the wall through the gap
    @simulate plan() {
        const path = this.nav.findPath(new Vec3(0.5, 0, 0.5), new Vec3(4.5, 0, 0.5));
        this.reached = path.status === PathStatus.Complete;
        this.turns = path.corners.length;
    }
}
```

```cpp unreal
UCLASS()
class AMazeNav : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() FMatchNavMesh Nav;
	UPROPERTY() bool bReached = false;
	UPROPERTY() int32 Turns = 0;

	ON(EarlySpawned) void BuildNav()
	{
		FMatchMesh Floor;
		for (int32 Y = 0; Y < 5; Y++)
		{
			for (int32 X = 0; X < 5; X++)
			{
				if (X == 2 && Y != 4) continue;                  // a wall along X = 2, with a gap at the far end
				Floor.AddGrid(FVector(X * 100 + 50, Y * 100 + 50, 0), FVector2D(100, 100), FIntPoint(1, 1));   // a tile of a meter
			}
		}
		Nav = FMatchNavMesh::FromMesh(Floor);
	}

	// From one side of the wall to the other: Complete, around the wall through the gap
	SIMULATE() void Plan()
	{
		TArray<FVector> Corners;
		bReached = Nav.FindPath(FVector(50, 50, 0), FVector(450, 50, 0), Corners) == EPathStatus::Complete;
		Turns = Corners.Num();
	}
};
```

## Areas and costs

Each triangle has an area, `0` to `31`, and each area a cost (at least `1`). A path prefers cheap ground: a road at
cost `1` beside mud at cost `4`. Set the navigation mesh's `areas` (one a triangle) and `costs` (one an area), then
build it again.

Every call above also takes a **mask** of the areas it may use, `1 << area` for each:

```csharp unity fragment
int roadsOnly = 1 << 0;
nav.FindPath(from, to, roadsOnly, corners);
```

```gdscript godot fragment
var roads_only := 1 << 0
nav.find_path(from, to, corners, roads_only)
```

```csharp godot-csharp fragment
int roadsOnly = 1 << 0;
Nav.FindPath(from, to, roadsOnly, corners);
```

```ts web fragment
const roadsOnly = 1 << 0;
this.nav.findPath(from, to, roadsOnly);
```

```cpp unreal fragment
const int32 RoadsOnly = 1 << 0;
Nav.FindPath(From, To, Corners, RoadsOnly);
```

:::unity godot-csharp
The mask goes before the corners, or before the `out` point.
:::

:::godot web unreal
The mask comes last.
:::

A goal inside an area the mask leaves out is moved to the nearest allowed triangle, and the path is `Complete` to
that border. A path is `Partial` when the goal is on allowed ground that can't be reached: two rooms of area `0` with a
locked doorway of another area between them.
