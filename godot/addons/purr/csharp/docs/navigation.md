<!-- Written by the framework's docs tool from its shared page navigation.md: edit that page and write it again, not this file. -->

# Navigation

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

The ground is the navigation mesh you bake in your editor, or [what your code gives](#ground-your-code-gives). An
[agent](#an-agent) walks it for you.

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

A search costs far more than a step. With many walkers, use agents, which search only when they have to.

## An agent

A **PurrNavigationAgent3D** tells its node the way, as Godot's `NavigationAgent3D` does, with the same names: you give it a
target, it gives the next point, and your code moves the body there.

Add a `Node` right under a simulated node, and attach `addons/purr/csharp/PurrNavigationAgent3D.cs` to it. (The
**PurrNavigationAgent3D** in the Add Child Node dialog is GDScript's, which C# can't use.)

```csharp
public partial class Chaser : SimulatedCharacterBody3D
{
    [Export] public Node3D Target;
    [Export] public float Speed = 4f;
    public int Bites;

    PurrNavigationAgent3D agent;

    public override void _Ready() => agent = GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D");

    [Simulate]
    void Chase()
    {
        if (Target == null) return;
        agent.TargetPosition = Target.Position;
        if (agent.IsNavigationFinished()) return;
        Velocity = Position.DirectionTo(agent.GetNextPathPosition()) * Speed;
        MoveAndSlide();
    }

    [On<Events.TargetReached>]
    void Bite() => Bites++;
}
```

- **The path is there in the tick you set the target.** `NavigationLayers` are the regions it walks.
- **Its signals** are events: `Events.TargetReached`, `Events.NavigationFinished`, `Events.PathChanged`,
  `Events.WaypointReached` and `Events.LinkReached` ([a leap](#jumps-and-ladders)), and `Events.VelocityComputed`, by which
  agents [go around each other](#going-around-each-other).

- **It crosses [links](#jumps-and-ladders)**: a jump, a ladder or a drop between two pieces of ground.
- **A HUD or an animation reads it** on any machine as simulated code does. To send it somewhere from there, send a
  [command](commands.md).
- **A crowd sent to one spot doesn't settle there.** It pushes and circles, so send each agent to a place of its own.

### Going around each other

Tick **Avoidance Enabled** on the agents, as on Godot's own. It's off at first. Your code sets the velocity each wants, gets
back one that takes it around the others, and moves the body by that:

```csharp
public partial class Guest : SimulatedCharacterBody3D
{
    [Export] public Vector3 Seat = new Vector3(8f, 0f, 8f);
    [Export] public float Speed = 3f;

    PurrNavigationAgent3D agent;

    public override void _Ready() => agent = GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D");

    [Simulate]
    void Walk()
    {
        agent.TargetPosition = Seat;
        agent.Velocity = Position.DirectionTo(agent.GetNextPathPosition()) * Speed;
    }

    [On<Events.VelocityComputed>]
    void Safe(Events.VelocityComputed e)
    {
        Velocity = e.SafeVelocity;
        MoveAndSlide();
    }
}
```

- **The second method runs in the same tick**, and can do all that a `[Simulate]` one can. With Avoidance Enabled off it runs
  too, with the velocity you set, so ticking it or not changes no code.
- **`AvoidancePriority`**, from 0 to 1, is how much one matters. It goes around those that matter as much or more, and
  straight on past the others.
- **Use 3D Avoidance** is for what flies. Agents with it and agents without it don't mind each other.
- **Where other code moves a node** (a knockback, a dash), `agent.SetVelocityForced(velocity)` tells the other agents how it
  goes.

### Doors and crates

Agents go around Godot's own **NavigationObstacle3D**. Put one under a crate, a door or a truck, and give it a **Radius** or
**Vertices**. It goes where that node goes, also under one your code spawns.

- **What stands** cuts a hole in the ground, and every path goes round that: tick **Affect Navigation Mesh**.
- **What moves about** is gone around as agents come near: leave **Avoidance Enabled** on, and set the obstacle's velocity as
  you move it. The agents need Avoidance Enabled too.

A door:

```csharp
public partial class Door : SimulatedIdentity
{
    public bool Open;

    [Command]
    public void Toggle([Sender] PlayerID sender = default) => Open = !Open;

    [Simulate]
    void Shut() => GetNode<NavigationObstacle3D>("NavigationObstacle3D").AffectNavigationMesh = !Open;
}
```

- **While it's shut**, an agent takes another way, or waits at the door if there is none. It goes on by itself as it opens.
- **Bake the region with Affect Navigation Mesh off.** A hole that was baked stays there when the door opens.
- **Holes keep agents off** by the radius the region was baked for. **Carve Navigation Mesh** cuts just the obstacle's outline.
- **`TimeHorizonObstacles`** is how many seconds before an agent would touch an obstacle it starts to go around it: 0, as Godot
  has it, is only as it touches. Try 1.
- **Your code can give anything one**, with the same settings:
  `Navigation.SetObstacle(this, new Navigation.Obstacle { Radius = 1f });`. `Navigation.RemoveObstacle(this);` takes it away.
- **A bridge or a gate can be a region of its own**: `Gate.Enabled = false;` on its NavigationRegion3D shuts it.
- **An obstacle on an agent's own node** is only for the others, while Godot's own agents are pushed by theirs. Leave its Affect
  Navigation Mesh off, as the hole would be under the agent too.

### Jumps and ladders

A **NavigationLink3D** leads from one piece of ground to another: a ladder, a jump, a drop, a plank. Put one in the scene as
for Godot's own agents, both ends on the ground. Paths go over it, and an agent that walks to each next corner crosses it
like any other stretch. To have it leap instead:

```csharp
public partial class Jumper : SimulatedCharacterBody3D
{
    [Export] public Vector3 Goal = new Vector3(8f, 0f, 8f);
    [Export] public float Speed = 4f;

    public bool Leaping;

    PurrNavigationAgent3D agent;

    public override void _Ready() => agent = GetNode<PurrNavigationAgent3D>("PurrNavigationAgent3D");

    [Simulate]
    void Run()
    {
        agent.TargetPosition = Goal;
        if (Leaping) Velocity += GetGravity() * Match.DeltaTime;
        else if (agent.IsNavigationFinished()) return;
        else Velocity = Position.DirectionTo(agent.GetNextPathPosition()) * Speed;
        MoveAndSlide();
        Leaping = Leaping && !IsOnFloor();
    }

    [On<Events.LinkReached>]
    void Leap(Events.LinkReached e)
    {
        Velocity = (e.LinkExitPosition - Position) / 0.8f - GetGravity() * 0.4f;     // there in 0.8 seconds
        Leaping = true;
    }
}
```

- **`LinkReached` comes once**, where the agent gets to the link, and the leap starts in the next tick.
- **`e.Owner`** is the NavigationLink3D. Compare it to tell a ladder from a jump:
  `e.Owner == GetNode<NavigationLink3D>("../Ladder")`, or by its `NavigationLayers`.
- **Bidirectional off** makes it a drop, which nobody comes back up.
- **`Bridge.Enabled = false;`** shuts one. Who's on it goes on, and the others take another way, or wait where theirs ends.
- **Each end joins the nearest ground** within a meter, the project's **Default Link Connection Radius**. The Output panel says
  where one joins none.
- **To keep some off it**, give it Navigation Layers of its own. A **Travel Cost** of 3 makes a meter of it cost as much as 3 on
  the ground.
- **Your code can give anything a list of them**, with the same settings:
  `Navigation.SetLinks(this, new List<Navigation.Link> { new() { EndPosition = new Vector3(0, 3, 1) } });`. A new list takes the
  place of the last one, and an empty one takes them away.

## Ground your code gives

A level made in code, a raft or a lift gives its own ground to walk. Agents walk it, and `Navigation.FindPath` finds paths
over it. It moves and turns with its object, and goes when that is destroyed.

```csharp
public partial class Raft : SimulatedIdentity
{
    [On<Events.Spawned>]
    void Build()
    {
        var floor = new Geometry.Mesh();
        floor.AddGrid(Vector3.Zero, new Vector2(10f, 4f), Vector2I.One);
        Navigation.SetGround(this, Navigation.NavMesh.FromMesh(floor));
    }
}
```

Its points are the object's own, so the mesh above lies round the raft wherever that is. Give it another mesh to change it, and
an empty one to take it away. For what a mesh is made of, see [Procedural geometry](geometry.md).

Holes that [obstacles](#doors-and-crates) cut keep agents half a metre off. For wider ones say their radius as you give the
ground: `Navigation.SetGround(this, nav, 1f);`.

## A navigation mesh of your own

To ask one mesh and no other ground, keep a `Navigation.NavMesh` in a field and query that. Up is +Y, and the triangles face
up.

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
