class_name Guard
extends SimulatedRigidBody3D

# Its helpers, which another node calls for what they return

var hp := 3
var armor := 1


func is_alive() -> bool:
	return hp > 0


func strength(scale: float) -> float:
	return float(hp + armor) * scale


func height() -> float:
	return global_position.y


func wound(n: int) -> void:
	hp -= n


func shove() -> void:
	linear_velocity.y += 1.0
