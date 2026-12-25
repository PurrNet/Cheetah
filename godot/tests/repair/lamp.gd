class_name RepairLamp
extends SimulatedIdentity

# Test-only: a simulated node under another, with a plain one between them.

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
