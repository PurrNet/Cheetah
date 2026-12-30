class_name Pad
extends SimulatedArea2D

# others_bodies3d.gd's in 2D

@export var ball: RigidBody2D


#@on(body_entered)
func _entered(body: Node2D) -> void:
	if body is RigidBody2D:
		(body as RigidBody2D).linear_velocity = Vector2.UP * 500.0
		(body as RigidBody2D).angular_velocity = 0.0
	elif body is CharacterBody2D:
		(body as CharacterBody2D).velocity.y = -300.0
	var it := body as RigidBody2D
	if it != null:
		it.linear_velocity *= 0.5


#@simulate
func _push(_delta: float) -> void:
	if ball == null:
		return
	ball.apply_impulse(Vector2(1, 0), Vector2(0, 8))
	ball.apply_impulse(ball.linear_velocity)
	ball.apply_central_force(Vector2(200, 0))
	ball.apply_force(Vector2(5, 0), ball.position - position)
	ball.apply_torque(3.0)
	ball.apply_torque_impulse(2.0)
