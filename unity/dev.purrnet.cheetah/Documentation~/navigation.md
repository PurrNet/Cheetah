<!-- Written by the framework's docs tool from its shared page navigation.md: edit that page and write it again, not this file. -->

# Navigation

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

The ground is the navigation mesh you bake in your editor, or [what your code gives](#ground-your-code-gives). An
[agent](#an-agent) walks it for you.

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

A search costs far more than a step. With many walkers, use agents, which search only when they have to.

## An agent

A **PurrNavMeshAgent** walks its object to where you send it, as Unity's `NavMeshAgent` does, with the same names and defaults.
Right-click a `NavMeshAgent` in the Inspector and choose **Make Simulated** to swap it, or use **Add Component**. On a
prefab, its variants and the ones placed in your scenes keep the settings they changed.

```csharp
public class Chaser : SimulatedIdentity
{
    public Transform target;
    public int bites;

    [Simulate]
    void Chase(PurrNavMeshAgent agent)
    {
        if (target == null) return;
        agent.SetDestination(target.position);
        if (agent.remainingDistance < 1.5f) bites++;
    }
}
```

- **The path is there in the tick you ask**, so what the agent says of it is right at once. `corners` is the whole path.
- **It moves the object itself.** On an object with a dynamic body, make the body kinematic, or turn `updatePosition` off
  and move the object by the agent's `desiredVelocity`.

- **Agent Type** is whose NavMesh it walks, by its name in the Navigation window.
- **Agents go around each other.** `agent.avoidancePriority = enraged ? 0 : 50;` sends an angry boss straight through the
  crowd: 0 matters most, and others step aside for it. It's **Priority** in the Inspector. **Quality**
  (`obstacleAvoidanceType`) is how many others an agent minds at once, and with **None** it goes straight on.
- **One you just made can be sent at once**: `wolf.GetComponent<PurrNavMeshAgent>().SetDestination(den);` works on the line
  after `var wolf = Instantiate(wolfPrefab);`, and so does everything else of the agent.

- **It crosses [links](#jumps-and-ladders)**: a jump, a ladder or a drop between two pieces of ground.
- **A HUD or an animation reads it** on any machine as simulated code does. To send it somewhere from there, send a
  [command](commands.md).
- **A crowd sent to one spot doesn't settle there.** It pushes and circles, so send each agent to a place of its own.

### Doors and crates

A **NavMesh Obstacle** is in the way of the match's agents, as it is of Unity's. Add Unity's own to a door or a crate, also to
one that's only scenery, and tick **Carve**. Paths then lead around it, or up to it where it shuts the only way. Turned off,
it lets them through:

```csharp
using PurrNet;
using PurrNet.Cheetah;
using UnityEngine;
using UnityEngine.AI;

public class Door : SimulatedIdentity
{
    [SerializeField] NavMeshObstacle blocks;
    public bool open;

    [Command]
    public void Push([Sender] PlayerID sender = default)
    {
        open = !open;
        blocks.enabled = !open;
    }
}
```

- **Leave Carve off for what keeps moving**, such as a cart. Agents steer around it as they do around each other.
- **Agents find a new path by themselves** as a door shuts or opens. With **Auto Repath** off, your code says when:
  `if (agent.isPathStale) agent.SetDestination(goal);`.
- **What code makes** can have one too:
  `Navigation.SetObstacle(this, new Navigation.Obstacle { size = new Vector3(2, 2, 1), carving = true });`. It has the names
  and defaults of Unity's, and `Navigation.RemoveObstacle(this);` takes it away.
- **Somebody who falls can lie in the way.** Give them an obstacle that's off, and turn it on once the agent is off:
  `agent.enabled = false; body.enabled = true;`.

### Jumps and ladders

A **NavMesh Link** takes the match's agents from one piece of ground to another: over a gap, up a ladder, down from a roof.
Add Unity's own to any object, also to one that's only scenery. Agents go over it by themselves, in a straight line at their
own speed, one at a time.

For a crossing of your own, untick the agent's **Auto Traverse Off Mesh Link**. It then stops where a link begins, and your
code takes it over, here in a leap:

```csharp
using PurrNet.Cheetah;
using UnityEngine;

public class Leaper : SimulatedIdentity
{
    public Transform goal;
    PurrNavMeshAgent agent;
    Vector3 from;
    float t;

    [On<Events.Spawned>]
    void Setup()
    {
        agent = GetComponent<PurrNavMeshAgent>();
        agent.SetDestination(goal.position);
    }

    [Simulate]
    void Leap()
    {
        if (!agent.isOnOffMeshLink) { t = 0; from = transform.position; return; }
        t = Mathf.Min(1, t + Match.deltaTime / 0.5f);
        var to = agent.currentOffMeshLinkData.endPos + Vector3.up * agent.baseOffset;
        transform.localPosition = Vector3.Lerp(from, to, t) + Vector3.up * (8f * (t - t * t));
        if (t >= 1) agent.CompleteOffMeshLink();
    }
}
```

- **Your code opens and closes a link**: `bridge.activated = lowered;`, with `bridge` a `NavMeshLink` field (before Unity 6,
  it's `bridge.enabled`). Who's on their way to a closed one finds another way, or stops as near as they get. Who's on it
  already still gets over.
- **The links a bake makes** work too: tick **Generate Links** on the NavMesh Surface, and give the agent type a **Drop
  Height** or a **Jump Distance** in the Navigation window.
- **What code makes** can have links: `Navigation.SetLinks(this, links);`, with `links` a list of `Navigation.Link`. Each has
  the names and defaults of Unity's, and an empty list takes them away.
- **An older scene's Off Mesh Link** works as it is.

## Ground your code gives

A level made in code, a raft or a lift gives its own ground to walk. Agents walk it, and `Navigation.FindPath` finds paths
over it. It moves and turns with its object, and goes when that is destroyed.

```csharp
public class Raft : SimulatedIdentity
{
    [On<Events.Spawned>]
    void Build()
    {
        var floor = new Geometry.Mesh();
        floor.AddGrid(Vector3.zero, new Vector2(10f, 4f), Vector2Int.one);
        Navigation.SetGround(this, Navigation.NavMesh.FromMesh(floor));
    }
}
```

Its points are the object's own, so the mesh above lies round the raft wherever that is. Give it another mesh to change it, and
an empty one to take it away. For what a mesh is made of, see [Procedural geometry](geometry.md).

## A navigation mesh of your own

To ask one mesh and no other ground, keep a `Navigation.NavMesh` in a field and query that. Up is +Y, and the triangles face
up.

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

Unity's own `NavMeshAgent`, and the rest of `UnityEngine.AI`, move only this machine's copy of an object.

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
