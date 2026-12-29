class_name Kitten
extends Cat


func rest() -> BehaviorTree.Status:
	super()
	rested += 2
	return BehaviorTree.Status.SUCCESS
