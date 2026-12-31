class_name Turner
extends SimulatedIdentity2D

# Each tick sets its angle, or turns or moves itself, in the next way of `ways`, by the next of `by`, and says its angle

@export var ways: Array[int] = []
@export var by: Array[float] = []
var ticks := 0
var angle := 0.0


#@simulate
func _step(_delta: float) -> void:
	if ticks >= ways.size():
		return
	var v := by[ticks]
	match ways[ticks]:
		0: rotation = v
		1: rotation += v
		2: rotation -= v
		3: rotation_degrees += v * 50.0
		4: rotation_degrees = v * 50.0
		5: rotate(v)
		6: look_at(global_position + Vector2.from_angle(v))
		7: global_rotation = v
		8: global_rotation += v
		9: position.x += v
		10: global_position.y += v
		11: translate(Vector2(v, 0))
		12: rotate(0.0)
		13: rotation = wrapf(rotation, -PI, PI)
		14: rotation = lerp_angle(rotation, v, 0.5)
		15: scale = Vector2.ONE * (1.5 + v * 0.1)
		16: rotation *= 0.5
	ticks += 1
	angle = rotation
