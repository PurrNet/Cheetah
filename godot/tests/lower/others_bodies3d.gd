class_name Pad
extends SimulatedArea3D

# The speed of a body that isn't a class of the game's, or is one named by Godot's

@export var ball: RigidBody3D
var top := 0.0


#@on(body_entered)
func _entered(body: Node3D) -> void:
	if body is RigidBody3D:
		(body as RigidBody3D).linear_velocity = Vector3.UP * 5.0
		(body as RigidBody3D).linear_velocity.x += 1.0
		(body as RigidBody3D).angular_velocity = Vector3.ZERO
		top = maxf(top, (body as RigidBody3D).linear_velocity.length())
	elif body is CharacterBody3D:
		(body as CharacterBody3D).velocity += Vector3.UP


#@on(body_exited)
func _exited(body: Node3D) -> void:
	var it := body as RigidBody3D
	if it != null:
		it.linear_velocity *= 0.5


#@simulate
func _step(_delta: float) -> void:
	if ball != null and ball.linear_velocity.y > 9.0:
		ball.linear_velocity.y = 9.0
		ball.apply_central_impulse(Vector3.DOWN)
