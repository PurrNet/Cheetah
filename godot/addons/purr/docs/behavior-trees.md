<!-- Written by the framework's docs tool from its shared page behavior-trees.md: edit that page and write it again, not this file. -->

# Behavior trees

A behavior tree decides what an AI does each tick: try this, else that, in this order. You declare the tree once, as a
static field of the class, and run it for each entity in a tick. The steps (the tree's leaves) are your own methods,
with the entity's fields at hand. Each entity's place in the tree (the step still running, its waits and cooldowns) is
part of the match: rolled back and replayed with it, and checked every tick.

```gdscript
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

A step returns one of three answers: **success**, **failure**, or **running** (not done yet: ask me again next tick).
A step can read and write the entity's fields, find other entities and cast rays, as any simulated code does. A class
under the guard's can override a step, or a method a step calls: the same tree then runs the override for its entities.

## The nodes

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

## Important: `Selector` is stateful (`Running` vs `Success`)

When a step answers running, its selector and sequence **go straight back to that step on the next tick**, without
asking the steps before it again. That is what a wind-up or an attack that lasts several ticks needs.

A priority list is different: being stunned must interrupt a chase, and a chase a patrol, on any tick. There, return
success from the steps that run every tick (moving one tick along the patrol is a success), so the tree starts from
the top on the next tick. To cancel a running step at once, when the guard is stunned for example, reset the entity's
place in the tree:

```gdscript
brain.reset(self)
```

Given another guard, it starts that one over.
