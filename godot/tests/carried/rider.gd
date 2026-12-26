class_name RigRider
extends SimulatedCharacterBody3D

# Test-only: stands on the deck under a cart, and rides it (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	ticks += 1
	velocity.x = 0.0
	velocity.y -= 9.8 * delta
	move_and_slide()
