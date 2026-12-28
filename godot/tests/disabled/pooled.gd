class_name RigPooled
extends SimulatedIdentity

# Test-only: made disabled by the code that makes it, as a pool's are (pooled.tscn)

var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
