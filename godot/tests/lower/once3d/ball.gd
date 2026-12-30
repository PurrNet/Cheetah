class_name Ball
extends SimulatedRigidBody3D

# A push that moves a body and turns it, the last of a list, and a place in a node's axes: each call in them runs once,
# from left to right

@export var friend: Ball
var pushes: Array[Vector3] = [Vector3(1, 0, 0), Vector3(2, 0, 0)]
var power := Vector3(1, 2, 3)
var calls := 0
var lives: int = [1, 2, 3][-1]   # (a first value has nothing before it)
var shields: int = [1, 2, 3].back()


func shortened() -> Array[Vector3]:
	calls += 1
	pushes.pop_back()
	return pushes


func next_push() -> Vector3:
	calls += 1
	power.x += 1.0
	return power


func the_other() -> Ball:
	calls += 1
	return friend


func add_all(more: Array[Vector3]) -> void:
	more.append(power)
	pushes = more


#@simulate
func _step(_delta: float) -> void:
	apply_impulse(pushes.pop_front(), Vector3.UP)
	apply_force(next_push(), next_push())
	apply_impulse(power, next_push())
	friend.apply_impulse(next_push(), Vector3.UP)
	the_other().apply_force(pushes.pick_random(), Vector3.UP)
	power = shortened().back()
	power += next_push() + shortened()[-1]
	if calls > 3 and shortened().back().x > 1.0:
		power = to_global(shortened().back())
	power += the_other().to_global(Vector3.UP)
	power += friend.to_global(shortened().back())
	friend.look_at(shortened().back())
	friend.add_all(shortened() + shortened())
