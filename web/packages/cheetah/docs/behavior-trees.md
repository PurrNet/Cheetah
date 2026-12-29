<!-- Written by the framework's docs tool from its shared page behavior-trees.md: edit that page and write it again, not this file. -->

# Behavior trees

A behavior tree decides what an AI does each tick: try this, else that, in this order. You declare the tree once, as a
static field of the class, and run it for each entity in a tick. The steps (the tree's leaves) are your own methods,
with the entity's fields at hand. Each entity's place in the tree (the step still running, its waits and cooldowns) is
part of the match: rolled back and replayed with it, and checked every tick.

```ts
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

A step returns one of three answers: **success**, **failure**, or **running** (not done yet: ask me again next tick).
A step can read and write the entity's fields, find other entities and cast rays, as any simulated code does. A class
under the guard's can override a step, or a method a step calls: the same tree then runs the override for its entities.

## The nodes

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

## Important: `Selector` is stateful (`Running` vs `Success`)

When a step answers running, its selector and sequence **go straight back to that step on the next tick**, without
asking the steps before it again. That is what a wind-up or an attack that lasts several ticks needs.

A priority list is different: being stunned must interrupt a chase, and a chase a patrol, on any tick. There, return
success from the steps that run every tick (moving one tick along the patrol is a success), so the tree starts from
the top on the next tick. To cancel a running step at once, when the guard is stunned for example, reset the entity's
place in the tree:

```ts
Guard.brain.reset(this);
```

Given another guard, it starts that one over.
