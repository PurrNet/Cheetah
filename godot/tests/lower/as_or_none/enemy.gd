class_name Enemy
extends SimulatedCharacterBody3D

var hp := 10


func hurt(by: int) -> void:
	hp -= by
