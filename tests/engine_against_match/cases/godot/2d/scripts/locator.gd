class_name Locator
extends SimulatedIdentity2D

# Says where a point 100 px along itself is

var there := Vector2.ZERO


#@simulate
func _step(_delta: float) -> void:
	there = to_global(Vector2(100, 0))
