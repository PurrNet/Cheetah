class_name Mover
extends SimulatedIdentity

# Test-only: purr_godot_physics calls each of Node3D's methods that move and turn a node in the match's first ticks, and
# play_physics.gd calls the same ones on a Node3D of Godot's, for the two to be compared.

@export var only_looks := false

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks <= 5 and not only_looks:
		translate(Vector3(0.5, 0, -1))
		rotate_x(0.3)
		rotate_y(0.5)
		rotate_z(-0.2)
		translate_object_local(Vector3(0, 0.25, 0))
		global_translate(Vector3(0.1, 0, 0))
		rotate(Vector3(0.6, 0.8, 0), 0.4)
		rotate_object_local(Vector3.UP, 0.7)
	if ticks == 6 and position.y > 100.0:   # What it's under has moved as far as it will
		look_at(Vector3(0, 100, 0))
