class_name Vane
extends SimulatedIdentity

# A 3D node's angles, Godot's `rotation`: its own in its parent and in the world, another node's, in radians and degrees

var target: Vane
var seen := Vector3.ZERO
var heading := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	rotation = Vector3(0, delta, 0)
	self.rotation += Vector3(delta, 0, 0)
	rotation.y += delta * 2.0
	rotation_degrees = Vector3(0, 90, 0)
	rotation_degrees.x = 45
	global_rotation = seen
	global_rotation_degrees.z -= 1.0
	seen = rotation
	heading = rotation.y + rotation_degrees.y + global_rotation.y + global_rotation_degrees.y
	if target != null:
		target.rotation = rotation
		target.rotation.y -= delta
		target.rotation_degrees += Vector3(0, 1, 0)
		heading = target.rotation.y + target.rotation_degrees.x
