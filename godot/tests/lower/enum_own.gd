# The match's own enums are ints too, as they are to Godot: what a path comes to, and a behavior tree
class_name EnumOwn
extends SimulatedIdentity

var way: Navigation.PathStatus = Navigation.PathStatus.INVALID
var last := BehaviorStatus.RUNNING
var ways: Array[int] = []
var score := 0
var said := ""

static var tree: BehaviorTree = BehaviorTree.sequence([func(g): return g.look()])


#@simulate
func _tick(_delta: float) -> void:
	last = tree.run(self)
	score += int(last)
	score += int(way) + int(tree.run(self))
	var level: int = way
	ways.append(way)
	if way == 1 or last > BehaviorTree.Status.RUNNING or level == Navigation.PathStatus.COMPLETE:
		score = way
	match way:
		Navigation.PathStatus.PARTIAL, 2:
			way = Navigation.PathStatus.COMPLETE
	said = "%d %s %s" % [way, last, float(way) * 0.5]
	said += Navigation.PathStatus.find_key(way) + Navigation.PathStatus.keys()[last]


func look() -> BehaviorTree.Status:
	return BehaviorStatus.SUCCESS if score > Navigation.PathStatus.size() else BehaviorTree.Status.FAILURE
