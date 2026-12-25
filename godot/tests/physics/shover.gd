class_name Shover
extends SimulatedIdentity

# Test-only: moves and turns another node by Node3D's methods, and takes places to and from it. play_physics.gd does the
# same with nodes of Godot's, for the two to be compared

@export var target: Shover
var ticks := 0
var seen: Array[Vector3] = []


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if target == null:
		return
	if ticks > 1 and ticks <= 5:
		target.translate(Vector3(0.5, 0, -1))
		target.rotate_x(0.3)
		target.rotate_y(0.5)
		target.rotate_z(-0.2)
		target.translate_object_local(Vector3(0, 0.25, 0))
		target.global_translate(Vector3(0.1, 0, 0))
		target.rotate(Vector3(0.6, 0.8, 0), 0.4)
		target.rotate_object_local(Vector3.UP, 0.7)
	if ticks == 6:
		seen = [to_local(Vector3(1, 2, 3)), to_global(Vector3(1, 2, 3)), target.to_local(Vector3(1, 2, 3)), target.to_global(Vector3(1, 2, 3)), to_local(target.global_position)]
		target.look_at(Vector3(0, 100, 0))
