class_name Animal
extends SimulatedIdentity

# A tree of a class others are under: each step runs as the class of the node has it, and so does what a step calls
var marches: int = 0
var did: int = 0
var rested: int = 0
var called: int = 0

static var brain: BehaviorTree = BehaviorTree.sequence([
	func(a): return a.march(), func(a): return a.rest(), func(a): return a.answer()])


#@simulate
func _think(_delta: float) -> void:
	brain.run(self)


func march() -> BehaviorTree.Status:
	marches += 1
	act()
	return BehaviorTree.Status.SUCCESS


func act() -> void:
	did = 1


func rest() -> BehaviorTree.Status:
	rested = 1
	return BehaviorTree.Status.SUCCESS


func answer() -> BehaviorTree.Status:
	return BehaviorTree.Status.FAILURE
