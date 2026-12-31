---
title: Navigation
features: []
---

Simulated code finds paths over walkable ground: the shortest path between two points, the nearest walkable point, and
whether a straight walk along the ground is blocked. Every machine gets the same path, to the bit.

:::unity godot godot-csharp unreal
The ground is the navigation mesh you bake in your editor, or [what your code gives](#ground-your-code-gives). An
[agent](#an-agent) walks it for you.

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
A search costs far more than a step. With many walkers, use agents, which search only when they have to.
:::

## An agent

:::unity
A **PurrNavMeshAgent** walks its object to where you send it, as Unity's `NavMeshAgent` does, with the same names and defaults.
Right-click a `NavMeshAgent` in the Inspector and choose **Make Simulated** to swap it, or use **Add Component**. On a
prefab, its variants and the ones placed in your scenes keep the settings they changed.
:::

:::godot godot-csharp
A **PurrNavigationAgent3D** tells its node the way, as Godot's `NavigationAgent3D` does, with the same names: you give it a
target, it gives the next point, and your code moves the body there.
:::

:::godot
Add one right under a simulated node.
:::

:::godot-csharp
Add a `Node` right under a simulated node, and attach `addons/purr/csharp/PurrNavigationAgent3D.cs` to it. (The
**PurrNavigationAgent3D** in the Add Child Node dialog is GDScript's, which C# can't use.)
:::

:::unreal
A **Purr Path Following** component walks its Actor to where you send it, with the names of an AI Controller's moves. It walks
the Actor's **Purr Character Movement**, so add both.
:::

:::web
A `PurrNavMeshAgent` walks its entity to where you send it, over [ground your code gives](#ground-your-code-gives):
:::

```csharp unity project=agent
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

```gdscript godot project=agent file=chaser.gd
class_name Chaser
extends SimulatedCharacterBody3D

@export var target: Node3D
@export var speed := 4.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var bites := 0


#@simulate
func _chase(_delta: float) -> void:
	if target == null:
		return
	agent.target_position = target.position
	if agent.is_navigation_finished():
		return
	velocity = position.direction_to(agent.get_next_path_position()) * speed
	move_and_slide()


#@on(agent.target_reached)
func _bite() -> void:
	bites += 1
```

```csharp godot-csharp project=agent file=Chaser.cs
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

```ts web project=agent file=chaser.ts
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

```cpp unreal project=agent file=Chaser.h
#pragma once

#include "CoreMinimal.h"
#include "Components/CapsuleComponent.h"
#include "PurrPathFollowing.h"
#include "Chaser.generated.h"

UCLASS()
class AChaser : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(EditAnywhere) TObjectPtr<AChaser> Target;
	UPROPERTY() int32 Bites = 0;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrPathFollowing> Path;

	AChaser()
	{
		RootComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
		Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
		Path = CreateDefaultSubobject<UPurrPathFollowing>(TEXT("Path"));
	}

	SIMULATE() void Chase()
	{
		if (Target) Path->MoveToActor(Target, 150);
	}

	ON(MoveCompleted) void Arrived(const FMoveCompleted& Move)
	{
		if (Move.Result == EMoveResult::Success) Bites++;
	}
};
```

:::unity web
- **The path is there in the tick you ask**, so what the agent says of it is right at once. `corners` is the whole path.
- **It moves the object itself.** On an object with a dynamic body, make the body kinematic, or turn `updatePosition` off
  and move the object by the agent's `desiredVelocity`.
:::

:::unity
- **Agent Type** is whose NavMesh it walks, by its name in the Navigation window.
- **Agents go around each other.** `agent.avoidancePriority = enraged ? 0 : 50;` sends an angry boss straight through the
  crowd: 0 matters most, and others step aside for it. It's **Priority** in the Inspector. **Quality**
  (`obstacleAvoidanceType`) is how many others an agent minds at once, and with **None** it goes straight on.
- **One you just made can be sent at once**: `wolf.GetComponent<PurrNavMeshAgent>().SetDestination(den);` works on the line
  after `var wolf = Instantiate(wolfPrefab);`, and so does everything else of the agent.
:::

:::web
- **One you spawn can be sent as it comes**: `WolfEntity.spawn({ agent: { speed: 6, destination: this.den } })`. What that
  returns has its `agent` at once too: `wolf.agent.setDestination(this.den);`.
- **They go around each other.** The one with the lower `avoidancePriority` goes first and the others step aside. It's 50
  unless you set it, from 0 to 99: `agent.avoidancePriority = this.enraged ? 0 : 50;`. How well one does it is its
  `obstacleAvoidanceType`: `ObstacleAvoidanceType.HighQualityObstacleAvoidance` unless you set a lower one.
:::

:::godot
- **The path is there in the tick you set the target.** `navigation_layers` are the regions it walks.
- **Its signals** are handled with `#@on(agent.target_reached)`, and as well `navigation_finished`, `path_changed`,
  `waypoint_reached` and `link_reached`, whose handlers take `details` ([a leap](#jumps-and-ladders)), and `velocity_computed`,
  by which agents [go around each other](#going-around-each-other).
:::

:::godot-csharp
- **The path is there in the tick you set the target.** `NavigationLayers` are the regions it walks.
- **Its signals** are events: `Events.TargetReached`, `Events.NavigationFinished`, `Events.PathChanged`,
  `Events.WaypointReached` and `Events.LinkReached` ([a leap](#jumps-and-ladders)), and `Events.VelocityComputed`, by which
  agents [go around each other](#going-around-each-other).
:::

:::unreal
- **Asking for the same goal each tick goes on with the move**, so a chase asks every tick. `MoveToLocation` goes to a place,
  and `StopMovement`, `PauseMove` and `ResumeMove` do as an AI Controller's do.
- **The path is there in the tick you ask.** It walks the ground of the agent its capsule fits, as Unreal's AI does, or of
  the one you name in `Agent`.
- **In a Blueprint** its calls are nodes of the component, and Move Completed is an event of the Actor.
:::

- **It crosses [links](#jumps-and-ladders)**: a jump, a ladder or a drop between two pieces of ground.
- **A HUD or an animation reads it** on any machine as simulated code does. To send it somewhere from there, send a
  [command](commands.md).
- **A crowd sent to one spot doesn't settle there.** It pushes and circles, so send each agent to a place of its own.

:::unity
### Doors and crates

A **NavMesh Obstacle** is in the way of the match's agents, as it is of Unity's. Add Unity's own to a door or a crate, also to
one that's only scenery, and tick **Carve**. Paths then lead around it, or up to it where it shuts the only way. Turned off,
it lets them through:

```csharp unity project=door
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

```csharp unity project=leap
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
:::

:::unreal
### Doors and crates

A box, sphere or capsule component with **Dynamic Obstacle** on is in the way of the match's agents, as it is of Unreal's AI,
wherever it moves. Paths lead around it, or up to it where it shuts the only way. Turned off, it lets them through:

```cpp unreal project=door file=Door.h
#pragma once

#include "CoreMinimal.h"
#include "Components/BoxComponent.h"
#include "NavAreas/NavArea_Null.h"
#include "Simulated.h"
#include "Door.generated.h"

UCLASS()
class ADoor : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> Box;

	ADoor()
	{
		RootComponent = Box = CreateDefaultSubobject<UBoxComponent>(TEXT("Box"));
		Box->SetBoxExtent(FVector(100, 10, 100));
		Box->bDynamicObstacle = true;
		Box->SetAreaClassOverride(UNavArea_Null::StaticClass());
	}

	COMMAND(WithSender) void Push(FPlayerID Sender) { Box->bDynamicObstacle = !Box->bDynamicObstacle; }
};
```

- **Let the ground change first.** Select the level's RecastNavMesh, set its **Runtime Generation** to **Dynamic Modifiers
  Only**, and build paths again. With **Static**, as it is at first, nothing changes the ground. With **Dynamic**, all that
  blocks and can move does, with no setting of its own.
- **`NavArea_Null` is a hole.** Without it the area is `NavArea_Obstacle`: agents go around while there's another way, and
  straight through where there's none.
- **For a crate or any other mesh**, add a **Nav Modifier** component. Its area is `NavArea_Null` at first, and `SetAreaClass`
  changes it.
- **What code makes** can block too: `FMatchNavObstacle Wall; Wall.BoxExtent = FVector(200, 20, 100);` and
  `FMatchNavigation::SetObstacle(this, Wall);`. `FMatchNavigation::RemoveObstacle(this);` takes it away. Both are nodes in a
  Blueprint, and so are Set Area Class and Set Navigation Relevancy of a Nav Modifier.
:::

:::unreal
### Jumps and ladders

Unreal's own **Nav Link Proxy** joins two pieces of ground, and the match's agents go over it. A **simple link** needs no code:
who comes to it walks straight on, and falls where the ground ends. So it's a way down.

For a gap or a way up, tick **Smart Link Is Relevant** and put both ends of its Smart Link on the ground. The Actor that comes
to it hears so, and your code takes it across:

```cpp unreal project=links file=Raider.h
#pragma once

#include "CoreMinimal.h"
#include "Components/CapsuleComponent.h"
#include "Kismet/GameplayStatics.h"
#include "PurrPathFollowing.h"
#include "Raider.generated.h"

UCLASS()
class ARaider : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrPathFollowing> Path;

	ARaider()
	{
		RootComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
		Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
		Path = CreateDefaultSubobject<UPurrPathFollowing>(TEXT("Path"));
	}

	ON(SmartLinkReached) void Jump(const FSmartLinkReached& Link)
	{
		FVector Speed;
		if (UGameplayStatics::SuggestProjectileVelocity_CustomArc(this, Speed, GetActorLocation(), Link.Destination))
		{
			Movement->Launch(Speed, true, true);
		}
	}
};
```

- **It goes on by itself** once it's across. `Link.Link` is the Nav Link Proxy, and `Link.Destination` is where the Actor's own
  location is at the other end.
- **Code switches a smart link**: `Gate->SetSmartLinkEnabled(false);`, where `Gate` is a `TObjectPtr<ANavLinkProxy>` of yours.
  Who's on the way there takes another way, or stops as near as it gets. Simple links stay as they were when paths were built.
- **A one-way link goes the way its arrow points**, a Right To Left one too. (Unreal 5.8's own AI crosses that one the other way
  round.)
- **What code makes** can have links too, such as a plank:
  `FMatchNavigation::SetLinks(this, { FNavigationLink(FVector(-200, 0, 0), FVector(200, 0, 0)) });`. They go where the Actor
  goes, and an empty list takes them away.
- **In a Blueprint** the event is On Smart Link Reached (Simulated), of the Actor that walks. The calls above are nodes.
:::

:::unreal
### Going around each other

Tick **Use RVOAvoidance** on the Purr Character Movement of each, as on Unreal's own. It's off at first. Two that meet each
make half the way, and one with an **Avoidance Weight** of 1 goes straight on while the others go around it: a player's.

```cpp unreal project=crowd file=Zombie.h
#pragma once

#include "CoreMinimal.h"
#include "Components/CapsuleComponent.h"
#include "PurrCharacterMovement.h"
#include "Zombie.generated.h"

UCLASS()
class AZombie : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPurrCharacterMovement> Movement;
	UPROPERTY() bool bCharges = false;

	AZombie()
	{
		RootComponent = CreateDefaultSubobject<UCapsuleComponent>(TEXT("Capsule"));
		Movement = CreateDefaultSubobject<UPurrCharacterMovement>(TEXT("Movement"));
		Movement->bUseRVOAvoidance = true;
		Movement->AvoidanceConsiderationRadius = 250;
	}

	SIMULATE() void Walk()
	{
		Movement->SetAvoidanceEnabled(!bCharges);
		Movement->AddMovementInput(GetActorForwardVector());
	}
};
```

- **It needs no Purr Path Following.** With one, they stay on the walkable ground as they go around.
- **It steers on the ground alone**, and never one that stands still: the others go around it.
- **Groups say who goes around whom**: Avoidance Group, Groups To Avoid and Groups To Ignore, under Advanced.
- **In a Blueprint** the settings are variables of the component, and Set Avoidance Enabled is a node.
:::

:::godot godot-csharp
### Going around each other

Tick **Avoidance Enabled** on the agents, as on Godot's own. It's off at first. Your code sets the velocity each wants, gets
back one that takes it around the others, and moves the body by that:
:::

:::godot
```gdscript godot project=crowd file=guest.gd
class_name Guest
extends SimulatedCharacterBody3D

@export var seat := Vector3(8.0, 0.0, 8.0)
@export var speed := 3.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D


#@simulate
func _walk(_delta: float) -> void:
	agent.target_position = seat
	agent.velocity = position.direction_to(agent.get_next_path_position()) * speed


#@on(agent.velocity_computed)
func _on_velocity_computed(safe_velocity: Vector3) -> void:
	velocity = safe_velocity
	move_and_slide()
```

- **The second function runs in the same tick**, and can do all that a `#@simulate` one can. With Avoidance Enabled off it runs
  too, with the velocity you set, so ticking it or not changes no code.
- **`avoidance_priority`**, from 0 to 1, is how much one matters. It goes around those that matter as much or more, and
  straight on past the others.
- **Use 3D Avoidance** is for what flies. Agents with it and agents without it don't mind each other.
- **Where other code moves a node** (a knockback, a dash), `agent.set_velocity_forced(velocity)` tells the other agents how it
  goes.
:::

:::godot-csharp
```csharp godot-csharp project=crowd file=Guest.cs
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
:::

:::godot godot-csharp
### Doors and crates

Agents go around Godot's own **NavigationObstacle3D**. Put one under a crate, a door or a truck, and give it a **Radius** or
**Vertices**. It goes where that node goes, also under one your code spawns.

- **What stands** cuts a hole in the ground, and every path goes round that: tick **Affect Navigation Mesh**.
- **What moves about** is gone around as agents come near: leave **Avoidance Enabled** on, and set the obstacle's velocity as
  you move it. The agents need Avoidance Enabled too.

A door:
:::

:::godot
```gdscript godot project=agent file=door.gd
class_name Door
extends SimulatedIdentity

var open := false

@onready var block: NavigationObstacle3D = $NavigationObstacle3D


#@command @sender
func toggle(_sender: int) -> void:
	open = not open


#@simulate
func _shut(_delta: float) -> void:
	block.affect_navigation_mesh = not open
```

- **While it's shut**, an agent takes another way, or waits at the door if there is none. It goes on by itself as it opens.
- **Bake the region with Affect Navigation Mesh off.** A hole that was baked stays there when the door opens.
- **Holes keep agents off** by the radius the region was baked for. **Carve Navigation Mesh** cuts just the obstacle's outline.
- **`time_horizon_obstacles`** is how many seconds before an agent would touch an obstacle it starts to go around it: 0, as
  Godot has it, is only as it touches. Try 1.
- **Your code can give anything one**, with the same settings:
  `var shape := Navigation.Obstacle.new()`, `shape.radius = 1.0`, then `Navigation.set_obstacle(self, shape)`.
  `Navigation.remove_obstacle(self)` takes it away.
- **A bridge or a gate can be a region of its own**: `gate.enabled = false` on its NavigationRegion3D shuts it.
- **An obstacle on an agent's own node** is only for the others, while Godot's own agents are pushed by theirs. Leave its Affect
  Navigation Mesh off, as the hole would be under the agent too.
:::

:::godot-csharp
```csharp godot-csharp project=agent file=Door.cs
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
:::

:::godot godot-csharp
### Jumps and ladders

A **NavigationLink3D** leads from one piece of ground to another: a ladder, a jump, a drop, a plank. Put one in the scene as
for Godot's own agents, both ends on the ground. Paths go over it, and an agent that walks to each next corner crosses it
like any other stretch. To have it leap instead:
:::

:::godot
```gdscript godot project=jumps file=jumper.gd
class_name Jumper
extends SimulatedCharacterBody3D

@export var goal := Vector3(8.0, 0.0, 8.0)
@export var speed := 4.0

var leaping := false

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D


#@simulate
func _run(delta: float) -> void:
	agent.target_position = goal
	if leaping:
		velocity += get_gravity() * delta
	elif agent.is_navigation_finished():
		return
	else:
		velocity = position.direction_to(agent.get_next_path_position()) * speed
	move_and_slide()
	leaping = leaping and not is_on_floor()


#@on(agent.link_reached)
func _leap(details: Dictionary) -> void:
	velocity = (details.link_exit_position - position) / 0.8 - get_gravity() * 0.4     # there in 0.8 seconds
	leaping = true
```

- **`link_reached` comes once**, where the agent gets to the link, and the leap starts in the next tick.
- **`details.owner`** is the NavigationLink3D. Compare it to tell a ladder from a jump: `details.owner == $"../Ladder"`, or by its
  `navigation_layers`.
- **Bidirectional off** makes it a drop, which nobody comes back up.
- **`$Bridge.enabled = false`** shuts one. Who's on it goes on, and the others take another way, or wait where theirs ends.
- **Each end joins the nearest ground** within a meter, the project's **Default Link Connection Radius**. The Output panel says
  where one joins none.
- **To keep some off it**, give it Navigation Layers of its own. A **Travel Cost** of 3 makes a meter of it cost as much as 3 on
  the ground.
- **Your code can give anything a list of them**, with the same settings: `var up := Navigation.Link.new()`,
  `up.end_position = Vector3(0, 3, 1)`, then `Navigation.set_links(self, [up])`. A new list takes the place of the last one, and
  an empty one takes them away.
:::

:::godot-csharp
```csharp godot-csharp project=jumps file=Jumper.cs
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
:::

:::web
### Doors and crates

Agents go around a `PurrNavMeshObstacle`. With `carving` it cuts a hole in the ground, just where it is, and every path goes
around that. A door:

```ts web project=agent file=door.ts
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
:::

:::web
### Jumps and ladders

A `PurrNavMeshLink` leads from one piece of ground to another: a ladder, a jump, a drop, a plank. Paths go over it, and agents
cross it by themselves, at their own `speed`. A bridge that breaks:

```ts web project=agent file=bridge.ts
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
:::

## Ground your code gives

A level made in code, a raft or a lift gives its own ground to walk. Agents walk it, and {{navigation-find-path}} finds paths
over it. It moves and turns with its object, and goes when that is destroyed.

```csharp unity project=agent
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

```gdscript godot project=agent file=raft.gd
class_name Raft
extends SimulatedIdentity


#@on(spawned)
func _build() -> void:
	var floor := Geometry.MeshData.new()
	floor.add_grid(Vector3.ZERO, Vector2(10.0, 4.0), Vector2i.ONE)
	Navigation.set_ground(self, Navigation.NavMesh.from_mesh(floor))
```

```csharp godot-csharp project=agent file=Raft.cs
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

```ts web project=agent file=raft.ts
import { Events, Geometry, Navigation, on, Simulated, Vec2, Vec3 } from "@purrnet/cheetah";

export class Raft extends Simulated {
    @on(Events.Spawned) build() {
        const floor = new Geometry.Mesh();
        floor.addGrid(Vec3.zero, new Vec2(10, 4), 1, 1);
        Navigation.setGround(this, Navigation.NavMesh.fromMesh(floor));
    }
}
```

```cpp unreal project=agent file=Raft.h
UCLASS()
class ARaft : public ASimulatedActor
{
	GENERATED_BODY()
public:
	ON(Spawned) void Build()
	{
		FMatchMesh Floor;
		Floor.AddGrid(FVector::ZeroVector, FVector2D(1000, 400), FIntPoint(1, 1));
		FMatchNavigation::SetGround(this, FMatchNavMesh::FromMesh(Floor));
	}
};
```

Its points are the object's own, so the mesh above lies round the raft wherever that is. Give it another mesh to change it, and
an empty one to take it away. For what a mesh is made of, see [Procedural geometry](geometry.md).

:::unreal
[Obstacles](#doors-and-crates) keep agents half a meter off, the radius of who walks. For wider ones say it as you give the
ground: `FMatchNavigation::SetGround(this, Ground, 100);`.
:::

:::web
`Navigation.findPath(from, to)`, `Navigation.nearest(point)` and `Navigation.raycast(from, to)` ask all the ground your code
has given, and answer as [a mesh's own calls](#what-it-answers) do.

[Obstacles](#doors-and-crates) that carve keep agents half a metre off, the radius of who walks. For wider ones say it as
you give the ground: `Navigation.setGround(this, nav, 1)`.
:::

:::godot
Holes that [obstacles](#doors-and-crates) cut keep agents half a metre off. For wider ones say their radius as you give the
ground: `Navigation.set_ground(self, nav, 1.0)`.
:::

:::godot-csharp
Holes that [obstacles](#doors-and-crates) cut keep agents half a metre off. For wider ones say their radius as you give the
ground: `Navigation.SetGround(this, nav, 1f);`.
:::

## A navigation mesh of your own

To ask one mesh and no other ground, keep a `Navigation.NavMesh` in a field and query that. Up is +Y, and the triangles face
up.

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
Unity's own `NavMeshAgent`, and the rest of `UnityEngine.AI`, move only this machine's copy of an object.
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
