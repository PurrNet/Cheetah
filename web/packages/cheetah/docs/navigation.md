<!-- Written by the framework's docs tool from its shared page navigation.md: edit that page and write it again, not this file. -->

# Navigation

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

## An agent

A `PurrNavMeshAgent` walks its entity to where you send it, over [ground your code gives](#ground-your-code-gives):

```ts
import { defineEntity, PurrNavMeshAgent, Simulated, simulate, Vec3, type i32 } from "@purrnet/cheetah";

export class Chaser extends Simulated {
    goal = new Vec3(8, 0, 8);
    bites: i32 = 0;

    @simulate chase(agent: PurrNavMeshAgent) {
        agent.setDestination(this.goal);
        if (agent.remainingDistance < 1.5) this.bites++;
    }
}

export const ChaserEntity = defineEntity({
    chaser: Chaser,
    agent: new PurrNavMeshAgent({ speed: 3.5 }),
});
```

- **The path is there in the tick you ask**, so what the agent says of it is right at once. `corners` is the whole path.
- **It moves the object itself.** On an object with a dynamic body, make the body kinematic, or turn `updatePosition` off
  and move the object by the agent's `desiredVelocity`.

- **One you spawn can be sent as it comes**: `WolfEntity.spawn({ agent: { speed: 6, destination: this.den } })`. What that
  returns has its `agent` at once too: `wolf.agent.setDestination(this.den);`.
- **They go around each other.** The one with the lower `avoidancePriority` goes first and the others step aside. It's 50
  unless you set it, from 0 to 99: `agent.avoidancePriority = this.enraged ? 0 : 50;`. How well one does it is its
  `obstacleAvoidanceType`: `ObstacleAvoidanceType.HighQualityObstacleAvoidance` unless you set a lower one.

- **It crosses [links](#jumps-and-ladders)**: a jump, a ladder or a drop between two pieces of ground.
- **A HUD or an animation reads it** on any machine as simulated code does. To send it somewhere from there, send a
  [command](commands.md).
- **A crowd sent to one spot doesn't settle there.** It pushes and circles, so send each agent to a place of its own.

### Doors and crates

Agents go around a `PurrNavMeshObstacle`. With `carving` it cuts a hole in the ground, just where it is, and every path goes
around that. A door:

```ts
import { command, defineEntity, PurrNavMeshObstacle, Simulated, simulate, Vec3, type Sender } from "@purrnet/cheetah";

export class Door extends Simulated {
    open = false;

    @command toggle(sender: Sender) { this.open = !this.open; }
    @simulate block(obstacle: PurrNavMeshObstacle) { obstacle.enabled = !this.open; }
}

export const DoorEntity = defineEntity({
    door: Door,
    obstacle: new PurrNavMeshObstacle({ size: new Vec3(2, 2, 0.3), carving: true }),
});
```

- **While it's shut**, an agent takes another way, or waits at the door if there is none. It goes on by itself as it opens.
- **With a `radius` it's round, with a `size` it's a box**: `new PurrNavMeshObstacle({ radius: 0.5, carving: true })`.
- **Carve what stands**: a door, a crate, a wall. What moves about does without: agents go around it as they come near. A
  carved crate that's pushed has no hole as it moves, and has it again half a second after (`carvingTimeToStationary`).
- **Your code can give anything one**: `Navigation.setObstacle(this, { radius: 1, carving: true });`, and
  `Navigation.removeObstacle(this);` takes it away.
- **An agent that stops to block the way** has both, with one on at a time: spawn it with the obstacle's `enabled: false`, and
  when it stands, `agent.enabled = false; obstacle.enabled = true;`.

### Jumps and ladders

A `PurrNavMeshLink` leads from one piece of ground to another: a ladder, a jump, a drop, a plank. Paths go over it, and agents
cross it by themselves, at their own `speed`. A bridge that breaks:

```ts
import { command, defineEntity, PurrNavMeshLink, Simulated, simulate, Vec3, type Sender } from "@purrnet/cheetah";

export class Bridge extends Simulated {
    broken = false;

    @command cut(sender: Sender) { this.broken = true; }
    @simulate check(link: PurrNavMeshLink) { link.activated = !this.broken; }
}

export const BridgeEntity = defineEntity({
    bridge: Bridge,
    link: new PurrNavMeshLink({ startPoint: new Vec3(0, 0, -3), endPoint: new Vec3(0, 0, 3), width: 2 }),
});
```

- **Its two ends are in its entity's own space** and move with it. Put both on the ground: the console says where one isn't.
  `startTransform` and `endTransform` take the place of another entity instead, like a raft's.
- **`bidirectional: false`** makes it a drop, which nobody comes back up.
- **Switched off**, nobody goes into it. Who's on it goes on, and the others take another way, or wait where theirs ends.
- **Any number cross at once**, side by side over one with a `width`. `link.occupied` says whether anyone is on it.
- **For a leap of your own**, give the agent `autoTraverseOffMeshLink: false`. While `agent.isOnOffMeshLink`, move it to
  `agent.currentOffMeshLinkData.endPos`, and there call `agent.completeOffMeshLink()`.
- **To keep some off it**, give it an `area`, and leave that out of their `areaMask`. A `costModifier` of 3 makes a meter of it
  cost as much as 3 on the ground.
- **Your code can give anything a list of them**: `Navigation.setLinks(this, [{ endPoint: new Vec3(0, 3, 1) }]);`. A new list
  takes the place of the last one, and an empty one takes them away.

## Ground your code gives

A level made in code, a raft or a lift gives its own ground to walk. Agents walk it, and `Navigation.findPath` finds paths
over it. It moves and turns with its object, and goes when that is destroyed.

```ts
import { Events, Geometry, Navigation, on, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class Raft extends Simulated {
    @on(Events.Spawned) build() {
        const floor = new Geometry.Mesh();
        floor.addGrid(Vec3.zero, new Vec2(10, 4), 1, 1);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(floor));
    }
}
```

Its points are the object's own, so the mesh above lies round the raft wherever that is. Give it another mesh to change it, and
an empty one to take it away. For what a mesh is made of, see [Procedural geometry](geometry.md).

`Navigation.findPath(from, to)`, `Navigation.nearest(point)` and `Navigation.raycast(from, to)` ask all the ground your code
has given, and answer as [a mesh's own calls](#what-it-answers) do.

[Obstacles](#doors-and-crates) that carve keep agents half a metre off, the radius of who walks. For wider ones say it as
you give the ground: `Navigation.setGround(this, nav, 1)`.

## A navigation mesh of your own

To ask one mesh and no other ground, keep a `Navigation.NavMesh` in a field and query that. Up is +Y, and the triangles face
up.

The first corner is the start projected onto the mesh. On open ground a direct path usually
has just two corners, the start and the goal. A turn can lie on a tile edge, and adjacent corners
can coincide. Skip points already within reach. If none remain, stay put. On a partial path the
last point is reachable even though the goal is beyond it.

```ts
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

## What it answers

| Call | Gives |
|---|---|
| `Navigation.NavMesh.fromMesh(mesh)` | A navigation mesh built from a `Geometry.Mesh`, ready to ask |
| `nav.findPath(from, to)` | `status` (`PathStatus.Complete`; `Partial`, as near as it gets; or `Invalid`) and `corners` |
| `nav.nearest(point)` | `found`, `triangle` (`-1` if none), and `point`, the nearest walkable one |
| `nav.raycast(from, to)` | `hit`, true when the walk leaves the walkable surface, and `point`, where it stops |
| `nav.triangleCount()` | How many triangles it has |
| `nav.build()` | Builds it again after you change its lists (`true` when the triangles are valid) |

A path starts and ends at the walkable points nearest to the two you give.

## A grid with blocked cells

A floor of open cells and walls, as in a maze or a tile game: put a tile in each open cell and leave the blocked ones
out. A navigation mesh needs no weld: it joins triangles where their corners meet, so paths cross from tile to tile
and go around the gaps.

```ts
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

## Areas and costs

Each triangle has an area, `0` to `31`, and each area a cost (at least `1`). A path prefers cheap ground: a road at
cost `1` beside mud at cost `4`. Set the navigation mesh's `areas` (one a triangle) and `costs` (one an area), then
build it again.

Every call above also takes a **mask** of the areas it may use, `1 << area` for each:

```ts
const roadsOnly = 1 << 0;
this.nav.findPath(from, to, roadsOnly);
```

The mask comes last.

A goal inside an area the mask leaves out is moved to the nearest allowed triangle, and the path is `Complete` to
that border. A path is `Partial` when the goal is on allowed ground that can't be reached: two rooms of area `0` with a
locked doorway of another area between them.
