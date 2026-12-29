class_name Cat
extends Animal

var purrs: int = 0

# Its own tree, of a step the class above has
static var prowl: BehaviorTree = BehaviorTree.selector([func(c): return c.march()])


#@simulate
func _stalk(_delta: float) -> void:
	prowl.run(self)


func act() -> void:
	did = 2


func answer() -> BehaviorTree.Status:
	called = 2
	purrs += 1
	return BehaviorTree.Status.SUCCESS
