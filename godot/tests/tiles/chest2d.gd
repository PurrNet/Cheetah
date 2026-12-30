class_name Chest2D
extends SimulatedIdentity2D

# A scene that code makes, whose layer it changes

var ticks := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 20:
		$Lid.erase_cell(Vector2i(1, 0))
		$Lid.set_cell(Vector2i(1, 1), 3, Vector2i(2, 0))
