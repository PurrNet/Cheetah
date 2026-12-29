## A body the rig's second spawner makes
class_name RigCart
extends SimulatedRigidBody3D

var steps := 0


#@simulate
func _step(_delta: float) -> void:
	steps += 1
