class_name Dancer
extends SimulatedIdentity

# Node3D's own methods that move and turn a node

var turns := 1


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	translate(Vector3(0, 0, -delta))
	translate_object_local(Vector3.UP * delta)
	global_translate(Vector3(delta, 0, 0))
	rotate_x(turns)
	rotate_y(delta * 2.0)
	self.rotate_z(0.1)
	rotate(Vector3.UP, delta)
	rotate_object_local(Vector3(1, 0, 0), delta)
	if turns > 3:
		look_at(Vector3(1, 2, 3))
		look_at(global_position + Vector3.FORWARD, Vector3.UP)
