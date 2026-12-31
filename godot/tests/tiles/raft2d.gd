extends SimulatedAnimatableBody2D

# Goes to and fro with a layer on it

var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	position.x += delta * (60.0 if ticks % 120 < 60 else -60.0)
