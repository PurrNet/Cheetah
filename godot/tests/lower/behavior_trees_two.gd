class_name Sentry
extends SimulatedIdentity

# Two trees of one class, both run each tick: each goes on from where it was, whatever the other does
const REST := 3

var steps: int = 0
var shouts: int = 0
var startled: bool = false

static var legs: BehaviorTree = BehaviorTree.sequence([
	BehaviorTree.wait(REST), func(s): return s.step()])

static var voice: BehaviorTree = BehaviorTree.selector([
	BehaviorTree.cooldown(5, func(s): return s.shout())])


func _ready() -> void:
	Simulated.on(tick, _think)


func _think(_delta: float) -> void:
	legs.run(self)
	voice.run(self)
	if startled:
		startled = false
		legs.reset(self)


func step() -> BehaviorTree.Status:
	steps += 1
	return BehaviorTree.Status.SUCCESS


func shout() -> BehaviorTree.Status:
	shouts += 1
	return BehaviorTree.Status.SUCCESS
