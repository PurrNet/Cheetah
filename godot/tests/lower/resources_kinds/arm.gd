@abstract
class_name Arm
extends Resource
## Resources whose classes extend one another: one type in the match, whose rows say which class each is of

const BASE := 2

@export var damage := 1
@export var next: Arm


@abstract func hit(level: int) -> int


func reach() -> float:
	return 1.0


func land(on: ArmHolder, times := 1) -> void:
	on.hurt += damage * times


func twice(level: int) -> int:
	return hit(level) * BASE
