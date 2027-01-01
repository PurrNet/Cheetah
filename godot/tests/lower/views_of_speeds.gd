class_name Puck
extends SimulatedRigidBody3D

# What a view says of how fast a body goes is the match's, its own and another's: this machine's node has none

@export var next: Puck


#@simulate
func _step(_delta: float) -> void:
	linear_velocity.x = 2
	Simulated.view(func(): print(linear_velocity, next.linear_velocity, next.collision_layer))


