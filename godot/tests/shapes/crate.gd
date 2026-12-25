class_name RigCrate
extends SimulatedRigidBody3D

# Test-only: a crate that stands on a leg, which it loses 80 ticks after it's made (crate.tscn, which code makes)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 80:
		$Leg.disabled = true
