class_name RigCart
extends SimulatedAnimatableBody3D

# Test-only: code makes it, and it drives off with the tray and the deck under it (cart.tscn)

var ticks := 0


#@simulate
func _step(delta: float) -> void:
	ticks += 1
	position += Vector3(2, 0, 0) * delta
