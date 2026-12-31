class_name BladeArm
extends Arm

enum Edge { DULL, SHARP }

@export var edge := Edge.SHARP
@export var length := 2


func hit(level: int) -> int:
	return damage + length * level


func cut() -> int:
	return length if edge == Edge.SHARP else 0
