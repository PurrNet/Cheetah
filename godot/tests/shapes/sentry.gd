class_name RigSentry
extends SimulatedCharacterBody3D

# Test-only: a wall on layer 2 stops it only once its mask has that layer (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 60:
		set_collision_mask_value(2, true)
	velocity = Vector3(3, 0, 0)
	move_and_slide()
