extends Node

func show_ball(ball: SimulatedRigidBody2D, native: RigidBody2D) -> void:
	print(ball.linear_velocity)
	print(ball.angular_velocity)
	print(native.linear_velocity)
	print("ball.linear_velocity")
	# print(ball.angular_velocity)

func show_player(player: Walker) -> void:
	print(player.is_on_floor())
	print(player.grounded)
	print((get_node("Player") as Walker).is_on_floor())
	var other := get_node("Other") as Walker
	print(other.velocity)
