class_name Guard
extends SimulatedIdentity

var alert: bool = false
var attacks: int = 0
var patrols: int = 0
var partner: Guard

static var tree: BehaviorTree = BehaviorTree.selector([
	BehaviorTree.sequence([func(g): return g.see(), func(g): return g.attack()]),
	BehaviorTree.cooldown(10, func(g): return g.patrol()),
])


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	tree.run(self)
	if alert and partner != null:
		tree.reset(partner)   # The one it calls starts over too


func see() -> BehaviorTree.Status:
	if alert:
		return BehaviorTree.Status.SUCCESS
	return BehaviorTree.Status.FAILURE


func attack() -> BehaviorTree.Status:
	attacks += 1
	return BehaviorTree.Status.SUCCESS


func patrol() -> BehaviorTree.Status:
	patrols += 1
	return BehaviorTree.Status.RUNNING
