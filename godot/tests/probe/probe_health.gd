class_name ProbeHealth
extends SimulatedComponent

# Test-only: attached as a child of Probe in purr_godot_demo's copy of the arena (run.cmake), verifying
# SimulatedComponent composition and child-node field sync.

@export var hp := 50
var ticks_seen := 0


signal health_lost(amount: int)


func _ready() -> void:
	Simulated.changed("hp", _hurt)


func _hurt(before: int, after: int) -> void:
	if before > after:
		health_lost.emit(before - after)
