class_name Shover
extends SimulatedIdentity

# Each tick sets or changes a place or a turn of its own, or of `friend`, in the next way of `ways`, by what a function gives
# that moves or turns the same node first

@export var ways: Array[int] = []
@export var by: Array[Vector3] = []
@export var friend: Shover
var ticks := 0
var own := Vector3.ZERO
var angles := Vector3.ZERO
var its_own := Vector3.ZERO
var its_angles := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	if ticks < ways.size():
		var v := by[ticks]
		match ways[ticks]:
			0: position.y = shoved(v).x
			1: position.z += shoved(v).y
			2: position = shoved(v)
			3: position += shoved(v)
			4: position = position + shoved(v)
			5: global_position.x = shoved(v).z
			6: global_position.y -= shoved(v).z
			7: global_position += shoved(v)
			8: translate(shoved(v))
			9: translate_object_local(shoved(v))
			10: global_translate(shoved(v))
			11: rotation.y = turned(v).x
			12: rotation += turned(v)
			13: rotation_degrees.x += turned(v).z * 50.0
			14: rotate_y(turned(v).x)
			15: rotate_object_local(Vector3.UP, turned(v).x)
			16: friend.position.x = friend.shoved(v).z
			17: friend.position += friend.shoved(v)
			18: friend.global_position.y += friend.shoved(v).x
			19: friend.translate(friend.shoved(v))
			20: friend.rotation.y += friend.turned(v).x
			21: friend.rotate_y(friend.turned(v).x)
			22: position.y = shoved(v).x + position.x
		ticks += 1
	own = position
	angles = rotation
	if friend != null:
		its_own = friend.position
		its_angles = friend.rotation


func shoved(v: Vector3) -> Vector3:
	position += Vector3(0.3, 0.1, -0.2)
	return v


func turned(v: Vector3) -> Vector3:
	rotation.y += 0.3
	return v
