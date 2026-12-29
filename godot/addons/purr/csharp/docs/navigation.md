<!-- Written by the framework's docs tool from its shared page navigation.md: edit that page and write it again, not this file. -->

# Navigation

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

The ground is the navigation mesh you bake in your editor, or, for a level made in code,
[triangles your code gives](#a-navigation-mesh-made-in-code).

## The ground you bake

Bake it as for Godot's own agents: a **NavigationRegion3D** with **Bake NavigationMesh** pressed, and the scene saved. Then
ask from any simulated code. There is nothing to add to the scene.

```csharp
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

Godot's own `NavigationAgent3D` and `NavigationServer3D` stay outside simulated code.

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

## Areas and costs

Each triangle has an area, `0` to `31`, and each area a cost (at least `1`). A path prefers cheap ground: a road at
cost `1` beside mud at cost `4`. Set the navigation mesh's `areas` (one a triangle) and `costs` (one an area), then
build it again.

Every call above also takes a **mask** of the areas it may use, `1 << area` for each:

```csharp
int roadsOnly = 1 << 0;
Nav.FindPath(from, to, roadsOnly, corners);
```

The mask goes before the corners, or before the `out` point.

A goal inside an area the mask leaves out is moved to the nearest allowed triangle, and the path is `Complete` to
that border. A path is `Partial` when the goal is on allowed ground that can't be reached: two rooms of area `0` with a
locked doorway of another area between them.
