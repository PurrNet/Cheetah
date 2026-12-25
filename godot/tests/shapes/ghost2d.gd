class_name RigGhost2D
extends SimulatedCharacterBody2D

# Test-only: walks into a wall, and through it once its one shape is off (rig2d.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 60:
		$Shape.set_deferred("disabled", true)
	velocity = Vector2(150, 0)
	move_and_slide()
