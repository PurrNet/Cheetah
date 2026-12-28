class_name RigDozer
extends SimulatedIdentity

# Test-only: disables its own node, and goes on when another sets it back (rig.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		process_mode = Node.PROCESS_MODE_DISABLED
