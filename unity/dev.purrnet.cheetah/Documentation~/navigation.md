<!-- Written by the framework's docs tool from its shared page navigation.md: edit that page and write it again, not this file. -->

# Navigation

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

The ground is the navigation mesh you bake in your editor, or, for a level made in code,
[triangles your code gives](#a-navigation-mesh-made-in-code).

## The ground you bake

Bake it as for Unity's own agents: a **NavMesh Surface** (the AI Navigation package) with **Bake** pressed, or the older
Navigation window's **Bake**, and the scene saved. Then ask from any simulated code. There is nothing to add to the scene.

```csharp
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

```csharp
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

A search costs far more than a step. With many walkers, keep the corners in a field, and ask again when the goal has moved.

What it doesn't do yet:

- **The ground is as it was baked.** An obstacle or a new wall doesn't cut into it while the match plays.
- **Links aren't walked**: a jump, a ladder or a door between two pieces of ground.
- **Nothing walks by itself or steers round others.** Your code follows the corners.

## A navigation mesh made in code

A level made in code gives its walkable triangles itself, to a `Navigation.NavMesh`. Up is +Y, and the triangles face up.
Build one from a mesh (see [Procedural geometry](geometry.md)), keep it in a field, and query it each tick.

The first corner is the start projected onto the mesh. On open ground a direct path usually
has just two corners, the start and the goal. A turn can lie on a tile edge, and adjacent corners
can coincide. Skip points already within reach. If none remain, stay put. On a partial path the
last point is reachable even though the goal is beyond it.

```csharp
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

Unity's own `NavMeshAgent`, and the rest of `UnityEngine.AI`, stay outside simulated code.

## What it answers

| Call | Gives |
|---|---|
| `Navigation.NavMesh.FromMesh(mesh)` | A navigation mesh built from a `Geometry.Mesh`, ready to ask |
| `nav.FindPath(from, to, corners)` | The path's corners in `corners`, and `Navigation.PathStatus`: `Complete`; `Partial`, as near as it gets; or `Invalid` |
| `nav.Nearest(point, out onSurface)` | The nearest walkable triangle's index (`-1` if none), and the nearest walkable point |
| `nav.Raycast(from, to, out hit)` | `true` when the walk leaves the walkable surface, and `hit`, where it leaves |
| `nav.TriangleCount()` | How many triangles it has |
| `nav.Build()` | Builds it again after you change its lists (`true` when the triangles are valid) |

A path starts and ends at the walkable points nearest to the two you give.

## A grid with blocked cells

A floor of open cells and walls, as in a maze or a tile game: put a tile in each open cell and leave the blocked ones
out. A navigation mesh needs no weld: it joins triangles where their corners meet, so paths cross from tile to tile
and go around the gaps.

```csharp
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

## Areas and costs

Each triangle has an area, `0` to `31`, and each area a cost (at least `1`). A path prefers cheap ground: a road at
cost `1` beside mud at cost `4`. Set the navigation mesh's `areas` (one a triangle) and `costs` (one an area), then
build it again.

Every call above also takes a **mask** of the areas it may use, `1 << area` for each:

```csharp
int roadsOnly = 1 << 0;
nav.FindPath(from, to, roadsOnly, corners);
```

The mask goes before the corners, or before the `out` point.

A goal inside an area the mask leaves out is moved to the nearest allowed triangle, and the path is `Complete` to
that border. A path is `Partial` when the goal is on allowed ground that can't be reached: two rooms of area `0` with a
locked doorway of another area between them.
