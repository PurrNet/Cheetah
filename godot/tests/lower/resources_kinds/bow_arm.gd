class_name BowArm
extends Arm

@export var length := 9  # (a column of its own)


func hit(_level: int) -> int:
	return length
