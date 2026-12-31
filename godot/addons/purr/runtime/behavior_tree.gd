## Behavior trees for AI in simulated code.
##   static var tree: BehaviorTree = BehaviorTree.selector([
##       BehaviorTree.sequence([func(g): return g.see(), func(g): return g.attack()]),
##       func(g): return g.patrol(),
##   ])
##   func _step(_delta: float) -> void:
##       tree.run(self)
## A leaf that returns `BehaviorStatus.RUNNING` resumes on the next tick, without checking earlier siblings again.
## To check priorities every tick, return `BehaviorStatus.SUCCESS` from movement leaves or call `tree.reset(self)`.
class_name BehaviorTree
extends RefCounted

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")

## What a step of a tree returns.
enum Status {
	## Not done yet. The tree comes straight back to this step on the next tick.
	RUNNING,
	## It worked.
	SUCCESS,
	## It didn't work, or doesn't apply now.
	FAILURE,
}


## Tries the children in order until one succeeds or is running. Fails if they all do. It goes straight back to a
## running child on the next tick. Return `SUCCESS` from a step that something earlier in the list may interrupt.
static func selector(_children: Array) -> BehaviorTree:
	return new()


## Runs the children in order until one fails or is running. Succeeds if they all do.
static func sequence(_children: Array) -> BehaviorTree:
	return new()


## Turns the child's success into failure, and its failure into success.
static func inverter(_child) -> BehaviorTree:
	return new()


## Succeeds whether the child succeeds or fails.
static func succeeder(_child) -> BehaviorTree:
	return new()


## Runs the child this many times, at most once a tick, and fails the first time the child does. 0 repeats forever.
static func repeat(_times: int, _child) -> BehaviorTree:
	return new()


## Runs the child. Once it finishes, fails without running it again for this many ticks.
static func cooldown(_ticks: int, _child) -> BehaviorTree:
	return new()


## Is running for this many ticks, then succeeds.
static func wait(_ticks: int) -> BehaviorTree:
	return new()


## A step that is a function. The other methods also take a function as it is.
static func leaf(_fn: Callable) -> BehaviorTree:
	return new()


## Runs the tree for this tick, from where the agent is in it. Simulated code only.
func run(_agent: Object = null) -> Status:
	_Only.say("BehaviorTree.run")
	return Status.FAILURE


## Starts the tree from the top for this agent, for example to interrupt a running step. Simulated code only.
func reset(_agent: Object = null) -> void:
	_Only.say("BehaviorTree.reset")
