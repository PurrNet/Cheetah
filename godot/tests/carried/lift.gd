class_name RigLift
extends SimulatedAnimatableBody3D

# Test-only: rises and turns by itself as what it's under takes it along (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	ticks += 1
	position.y += delta
	rotation.y += 0.5 * delta
