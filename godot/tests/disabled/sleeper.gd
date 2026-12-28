class_name RigSleeper
extends SimulatedIdentity

# Test-only: its scene is saved disabled, so what code makes of it is off till code sets it on (sleeper.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
