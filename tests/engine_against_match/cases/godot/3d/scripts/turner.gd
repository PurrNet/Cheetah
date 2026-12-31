class_name Turner
extends SimulatedIdentity

# Each tick sets its angles, or turns or moves itself, in the next way of `ways`, by the next of `by`, and says its angles

@export var ways: Array[int] = []
@export var by: Array[Vector3] = []
var ticks := 0
var angles := Vector3.ZERO


#@simulate
func _step(_delta: float) -> void:
	if ticks >= ways.size():
		return
	var v := by[ticks]
	match ways[ticks]:
		0: rotation = v
		1: rotation += v
		2: rotation.x += v.x
		3: rotation.y -= v.y
		4: rotation_degrees.z += v.z * 50.0
		5: rotation_degrees = v * 50.0
		6: rotation.x = v.x
		7: quaternion = Quaternion.from_euler(v)
		8: quaternion = quaternion
		9: rotate_x(v.x)
		10: rotate_object_local(Vector3.UP, v.y)
		11: rotate_y(0.0)
		12: global_rotation = v
		13: global_rotation.y += v.y
		14: look_at(global_position + v)
		15: position += v
		16: global_position += v
		17: translate(v)
		18: global_translate(v)
		19: scale = Vector3.ONE * (1.5 + v.x * 0.1)
		20:
			var turned := rotation
			turned.y += v.y
			rotation = turned
		21: rotation = Vector3(rotation.x + v.x, rotation.y, 0.3)
		22: rotation.y = wrapf(rotation.y, -PI, PI)
		23: rotation *= 0.5
	ticks += 1
	angles = rotation
