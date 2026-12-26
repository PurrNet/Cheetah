class_name RigLift2D
extends SimulatedAnimatableBody2D

# Test-only: rises and turns by itself as what it's under takes it along (rig2d.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	ticks += 1
	position.y -= 50.0 * delta
	rotation += 0.5 * delta
