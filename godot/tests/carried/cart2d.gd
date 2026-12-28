class_name RigCart2D
extends SimulatedAnimatableBody2D

# Test-only: code makes it, and it drives off with the tray and the deck under it (cart2d.tscn)

var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	position += Vector2(100, 0) * delta
