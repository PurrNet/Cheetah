class_name Ball
extends SimulatedRigidBody3D

# A push that moves a body and turns it, the last of a list, and a place in a node's axes: each call in them runs once,
# from left to right

@export var friend: Ball
var pushes: Array[Vector3] = [Vector3(1, 0, 0), Vector3(2, 0, 0)]
var power := Vector3(1, 2, 3)
var friends: Array[Ball] = []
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


func which() -> int:
	calls += 1
	return 0


func add_all(more: Array[Vector3]) -> void:
	more.append(power)
	pushes = more


#@simulate
func _step(_delta: float) -> void:
	apply_impulse(pushes.pop_front(), Vector3.UP)
	apply_force(next_push(), next_push())
	apply_impulse(power, next_push())
	apply_impulse(power * 2.0, next_push())
	apply_force(pushes[0], pushes.pop_front())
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
	friends.pop_front().translate(Vector3.UP)
	the_other().rotate_y(0.5)
	friends.pop_front().position.x = 3.0
	(friends.pop_front() as Ball).position += Vector3.UP
	power = friends[which()].pushes.back()
	power = friends.pop_front().pushes.pop_back()
	calls = grown(friends.pop_front().pushes)
	power = friends.pop_front().global_transform * next_push()
	power += friends.pop_front().transform * power
	power += friends.pop_front().transform.basis * power
	power *= framed()
	turned()
	slid()


func grown(more: Array[Vector3]) -> int:
	more.append(power)
	return more.size()


# An object's field may be named as a node's place is. Its object is worked out once too
class Frame:
	var basis := 2.0
	var transform := 3


var frames: Array[Frame] = []


func next_frame() -> Frame:
	calls += 1
	return frames[0]


func framed() -> float:
	return next_frame().basis * 2.0 + frames.pop_front().transform * 2


# The right side of a node's `basis` is worked out once too, and what's no node's keeps its own `*`
func turned() -> void:
	power = friends.pop_front().basis * pushes.pop_back()
	power = next_friend().transform * friends.pop_front().pushes.pop_back()


func next_friend() -> Ball:
	calls += 1
	return friend


# One axis of a place, and the place in a `transform`: all of it is read before what's put in it, which may move the body
func slid() -> void:
	global_position.y = shoved().x
	position.z += shoved().y
	transform.origin += shoved()
	transform.origin = shoved()
	friend.global_position.x = friend.shoved().z
	linear_velocity.y = shoved().x
	angular_velocity.x -= shoved().x
	global_position.y = 2.0
	transform.origin += Vector3.UP


func shoved() -> Vector3:
	position += Vector3.RIGHT
	linear_velocity += Vector3.RIGHT
	return power
