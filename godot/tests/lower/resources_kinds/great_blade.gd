class_name GreatBlade
extends "res://resources_kinds/blade_arm.gd"

@export var weight := 3.5


func hit(level: int) -> int:
	return super(level) + BASE


func reach() -> float:
	return super.reach() + weight + length


func land(on: ArmHolder, times := 2) -> void:
	super(on, times)
	on.hurt += 1
