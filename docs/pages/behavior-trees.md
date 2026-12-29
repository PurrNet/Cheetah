---
title: Behavior trees
features: [behavior-trees]
---

A behavior tree decides what an AI does each tick: try this, else that, in this order. You declare the tree once, as a
static field of the class, and run it for each entity in a tick. The steps (the tree's leaves) are your own methods,
with the entity's fields at hand. Each entity's place in the tree (the step still running, its waits and cooldowns) is
part of the match: rolled back and replayed with it, and checked every tick.

```csharp unity
public class Guard : SimulatedIdentity
{
    public float stunTimer;
    public bool seesPlayer;
    public int alertLevel;

    static readonly BehaviorTree<Guard> Brain = BehaviorTree<Guard>.Selector(
        g => g.HandleStunned(),
        BehaviorTree<Guard>.Sequence(g => g.See(), g => g.Chase()),
        BehaviorTree<Guard>.Cooldown(10, g => g.Patrol())
    );

    [Simulate]
    void Think()
    {
        Brain.Run(this);
    }

    BehaviorStatus HandleStunned()
    {
        if (stunTimer <= 0f) return BehaviorStatus.Failure;
        stunTimer -= Match.deltaTime;
        return BehaviorStatus.Success;
    }

    BehaviorStatus See() => seesPlayer ? BehaviorStatus.Success : BehaviorStatus.Failure;

    BehaviorStatus Chase()
    {
        alertLevel++;
        return BehaviorStatus.Success;
    }

    BehaviorStatus Patrol()
    {
        // walk along the waypoints...
        return BehaviorStatus.Success;
    }
}
```

```gdscript godot file=guard.gd
class_name Guard
extends SimulatedIdentity

var stun_timer := 0.0
var sees_player := false
var alert_level := 0

static var brain: BehaviorTree = BehaviorTree.selector([
	func(g): return g.handle_stunned(),
	BehaviorTree.sequence([func(g): return g.see(), func(g): return g.chase()]),
	BehaviorTree.cooldown(10, func(g): return g.patrol()),
])


#@simulate
func _think(_delta: float) -> void:
	brain.run(self)


func handle_stunned() -> BehaviorTree.Status:
	if stun_timer <= 0.0:
		return BehaviorTree.Status.FAILURE
	stun_timer -= Match.delta_time
	return BehaviorTree.Status.SUCCESS


func see() -> BehaviorTree.Status:
	return BehaviorTree.Status.SUCCESS if sees_player else BehaviorTree.Status.FAILURE


func chase() -> BehaviorTree.Status:
	alert_level += 1
	return BehaviorTree.Status.SUCCESS


func patrol() -> BehaviorTree.Status:
	# walk along the waypoints...
	return BehaviorTree.Status.SUCCESS
```

```csharp godot-csharp file=Guard.cs
public partial class Guard : SimulatedIdentity
{
    public float StunTimer;
    public bool SeesPlayer;
    public int AlertLevel;

    static readonly BehaviorTree<Guard> Brain = BehaviorTree<Guard>.Selector(
        g => g.HandleStunned(),
        BehaviorTree<Guard>.Sequence(g => g.See(), g => g.Chase()),
        BehaviorTree<Guard>.Cooldown(10, g => g.Patrol())
    );

    [Simulate]
    void Think()
    {
        Brain.Run(this);
    }

    BehaviorStatus HandleStunned()
    {
        if (StunTimer <= 0f) return BehaviorStatus.Failure;
        StunTimer -= Match.DeltaTime;
        return BehaviorStatus.Success;
    }

    BehaviorStatus See() => SeesPlayer ? BehaviorStatus.Success : BehaviorStatus.Failure;

    BehaviorStatus Chase()
    {
        AlertLevel++;
        return BehaviorStatus.Success;
    }

    BehaviorStatus Patrol()
    {
        // walk along the waypoints...
        return BehaviorStatus.Success;
    }
}
```

```ts web
import { BehaviorStatus, BehaviorTree, Match, Simulated, simulate, type i32 } from "@purrnet/cheetah";

export class Guard extends Simulated {
    stunTimer = 0;
    seesPlayer = false;
    alertLevel: i32 = 0;

    static readonly brain: BehaviorTree<Guard> = BehaviorTree.selector<Guard>(
        g => g.handleStunned(),
        BehaviorTree.sequence<Guard>(g => g.see(), g => g.chase()),
        BehaviorTree.cooldown<Guard>(10, g => g.patrol()),
    );

    @simulate think() {
        Guard.brain.run(this);
    }

    handleStunned(): BehaviorStatus {
        if (this.stunTimer <= 0) return BehaviorStatus.Failure;
        this.stunTimer -= Match.deltaTime;
        return BehaviorStatus.Success;
    }

    see(): BehaviorStatus {
        return this.seesPlayer ? BehaviorStatus.Success : BehaviorStatus.Failure;
    }

    chase(): BehaviorStatus {
        this.alertLevel += 1;
        return BehaviorStatus.Success;
    }

    patrol(): BehaviorStatus {
        // walk along the waypoints...
        return BehaviorStatus.Success;
    }
}
```

```cpp unreal
UCLASS()
class AGuard : public ASimulatedActor
{
	GENERATED_BODY()
public:
	UPROPERTY() float StunTimer = 0;
	UPROPERTY() bool bSeesPlayer = false;
	UPROPERTY() int32 AlertLevel = 0;

	SIMULATE() void Think() { Brain.Run(this); }

	EBehaviorStatus HandleStunned()
	{
		if (StunTimer <= 0) return EBehaviorStatus::Failure;
		StunTimer -= Match::DeltaTime();
		return EBehaviorStatus::Success;
	}

	EBehaviorStatus See() { return bSeesPlayer ? EBehaviorStatus::Success : EBehaviorStatus::Failure; }

	EBehaviorStatus Chase()
	{
		AlertLevel++;
		return EBehaviorStatus::Success;
	}

	EBehaviorStatus Patrol()
	{
		// walk along the waypoints...
		return EBehaviorStatus::Success;
	}

	static inline const TBehaviorTree<AGuard> Brain = TBehaviorTree<AGuard>::Selector(
		&AGuard::HandleStunned,
		TBehaviorTree<AGuard>::Sequence(&AGuard::See, &AGuard::Chase),
		TBehaviorTree<AGuard>::Cooldown(10, &AGuard::Patrol));
};
```

A step returns one of three answers: **success**, **failure**, or **running** (not done yet: ask me again next tick).
A step can read and write the entity's fields, find other entities and cast rays, as any simulated code does. A class
under the guard's can override a step, or a method a step calls: the same tree then runs the override for its entities.

## The nodes

:::unity godot-csharp
| Node | What it does |
|---|---|
| `Selector(children...)` | Tries the children in order until one succeeds or is running |
| `Sequence(children...)` | Runs the children in order until one fails or is running |
| `Inverter(child)` | Turns the child's success into failure and failure into success |
| `Succeeder(child)` | Succeeds whatever the child answered (running stays running) |
| `Repeat(count, child)` | Runs the child `count` times, once a tick at most (`0`: for ever), and fails at its first failure |
| `Cooldown(ticks, child)` | Runs the child; once it has finished, fails without running it for `ticks` ticks |
| `Wait(ticks)` | Is running for `ticks` ticks, then succeeds |
| `g => g.Method()` | A step: an instance method with no parameters that returns `BehaviorStatus` |
| `BehaviorTree<T>.Leaf(Method)` | A step that is a static method: `static BehaviorStatus Method(T agent)` |

They are static methods of `BehaviorTree<T>`. `Repeat`, `Cooldown` and `Wait` take whole numbers written as constants.
:::

:::godot
| Node | What it does |
|---|---|
| `BehaviorTree.selector([children])` | Tries the children in order until one succeeds or is running |
| `BehaviorTree.sequence([children])` | Runs the children in order until one fails or is running |
| `BehaviorTree.inverter(child)` | Turns the child's success into failure and failure into success |
| `BehaviorTree.succeeder(child)` | Succeeds whatever the child answered (running stays running) |
| `BehaviorTree.repeat(count, child)` | Runs the child `count` times, once a tick at most (`0`: for ever), and fails at its first failure |
| `BehaviorTree.cooldown(ticks, child)` | Runs the child; once it has finished, fails without running it for `ticks` ticks |
| `BehaviorTree.wait(ticks)` | Is running for `ticks` ticks, then succeeds |
| `func(g): return g.method()` | A step: a function of the script with no parameters that returns `BehaviorTree.Status` |
| `BehaviorTree.leaf(fn)` | A step that is a static function taking the agent |

A step answers `BehaviorTree.Status.SUCCESS`, `FAILURE` or `RUNNING` (or `BehaviorStatus.SUCCESS`, the same values).
`repeat`, `cooldown` and `wait` take whole numbers written as constants.
:::

:::web
| Node | What it does |
|---|---|
| `BehaviorTree.selector<T>(...children)` | Tries the children in order until one succeeds or is running |
| `BehaviorTree.sequence<T>(...children)` | Runs the children in order until one fails or is running |
| `BehaviorTree.inverter<T>(child)` | Turns the child's success into failure and failure into success |
| `BehaviorTree.succeeder<T>(child)` | Succeeds whatever the child answered (running stays running) |
| `BehaviorTree.repeat<T>(count, child)` | Runs the child `count` times, once a tick at most (`0`: for ever), and fails at its first failure |
| `BehaviorTree.cooldown<T>(ticks, child)` | Runs the child; once it has finished, fails without running it for `ticks` ticks |
| `BehaviorTree.wait<T>(ticks)` | Is running for `ticks` ticks, then succeeds |
| `g => g.method()` | A step: a method with no parameters that returns `BehaviorStatus` |
| `BehaviorTree.leaf<T>(fn)` | A step that is a static function: `(agent: T) => BehaviorStatus` |

Declare the tree as a `static readonly` field of the class. `repeat`, `cooldown` and `wait` take whole numbers written
as constants.
:::

:::unreal
| Node | What it does |
|---|---|
| `Selector(Children...)` | Tries the children in order until one succeeds or is running |
| `Sequence(Children...)` | Runs the children in order until one fails or is running |
| `Inverter(Child)` | Turns the child's success into failure and failure into success |
| `Succeeder(Child)` | Succeeds whatever the child answered (running stays running) |
| `Repeat(Count, Child)` | Runs the child `Count` times, once a tick at most (`0`: for ever), and fails at its first failure |
| `Cooldown(Ticks, Child)` | Runs the child; once it has finished, fails without running it for `Ticks` ticks |
| `Wait(Ticks)` | Is running for `Ticks` ticks, then succeeds |
| `&AGuard::Method` | A step: a method of the class with no parameters that returns `EBehaviorStatus` |

They are static methods of `TBehaviorTree<AGuard>`. Declare the tree as a `static inline const` of the class, below the methods it
names. `Repeat`, `Cooldown` and `Wait` take whole numbers written as constants. Unreal's own Behavior Tree asset runs on this machine
alone, and isn't the match's.
:::

## Important: `Selector` is stateful (`Running` vs `Success`)

When a step answers running, its selector and sequence **go straight back to that step on the next tick**, without
asking the steps before it again. That is what a wind-up or an attack that lasts several ticks needs.

A priority list is different: being stunned must interrupt a chase, and a chase a patrol, on any tick. There, return
success from the steps that run every tick (moving one tick along the patrol is a success), so the tree starts from
the top on the next tick. To cancel a running step at once, when the guard is stunned for example, reset the entity's
place in the tree:

```csharp unity fragment
Brain.Reset(this);
```

```gdscript godot fragment
brain.reset(self)
```

```csharp godot-csharp fragment
Brain.Reset(this);
```

```ts web fragment
Guard.brain.reset(this);
```

```cpp unreal fragment
Brain.Reset(this);
```

Given another guard, it starts that one over.
