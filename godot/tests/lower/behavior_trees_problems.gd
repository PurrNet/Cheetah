class_name Scout
extends SimulatedIdentity

var steps: int = 0
var friend: Scout

static var legs: BehaviorTree = BehaviorTree.selector([func(s): return s.step()])
static var bare: BehaviorTree
static var counted: BehaviorTree = BehaviorTree.repeat(2.5, func(s): return s.step())
static var given: BehaviorTree = BehaviorTree.selector([func(s): return s.go(2)])


func _ready() -> void:
	Simulated.on(tick, _think)


func _think(_delta: float) -> void:
	legs.run(friend)
	legs.reset(steps)
	legs.stop(self)


func go(by: int) -> BehaviorTree.Status:
	steps += by
	return BehaviorTree.Status.SUCCESS


func step() -> BehaviorTree.Status:
	return go(1)
