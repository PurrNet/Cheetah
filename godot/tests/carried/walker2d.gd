class_name RigWalker2D
extends SimulatedCharacterBody2D

# Test-only: walks past what its reach, an area under it, meets (rig2d.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	velocity = Vector2(150, 0)
	move_and_slide()
