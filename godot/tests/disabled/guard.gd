class_name RigGuard
extends SimulatedIdentity

# Test-only: made under a node that is disabled, so it waits for that one (guard.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
