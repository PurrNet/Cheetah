class_name RigPooled
extends SimulatedIdentity

# Test-only: made disabled by the code that makes it, as a pool's are (pooled.tscn)

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
