class_name Hen
extends Animal


func rest() -> BehaviorTree.Status:
	rested = 4
	return BehaviorTree.Status.FAILURE


func answer() -> BehaviorTree.Status:
	called = 4
	return BehaviorTree.Status.SUCCESS
