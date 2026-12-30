class_name Coin
extends SimulatedRigidBody2D

# ...and a 2D body's push, which moves it and turns it

@export var friend: Coin
var pushes: Array[Vector2] = [Vector2(1, 0), Vector2(2, 0)]
var power := Vector2(1, 2)


func next_push() -> Vector2:
	power.x += 1.0
	return power


#@simulate
func _step(_delta: float) -> void:
	apply_impulse(pushes.pop_front(), Vector2(0, 1))
	apply_force(next_push(), next_push())
	apply_impulse(power, next_push())
	apply_impulse(power, Vector2(0, 1))
	apply_impulse(power * 2.0, next_push())
	apply_force(pushes[0], pushes.pop_front())
	friend.apply_impulse(next_push(), Vector2(0, 1))
	look_at(pushes.pick_random())
