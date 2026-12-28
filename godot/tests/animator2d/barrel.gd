class_name Barrel2D
extends SimulatedIdentity2D

# Test-only: under a node on a bone, moved there by its own code, with a body on it
var ticks := 0


func _ready() -> void:
	Simulated.on(tick, _slide)


func _slide(_delta: float) -> void:
	ticks += 1
	if ticks == 30:
		position = Vector2(10, 0)
