class_name RigGhost
extends SimulatedCharacterBody3D

# Test-only: walks into a wall, and through it once its one shape is off (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 60:
		$Shape.disabled = true
	if ticks == 120:
		$Shape.disabled = false
	velocity = Vector3(3, 0, 0)
	move_and_slide()
