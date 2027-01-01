class_name Painter
extends SimulatedIdentity2D

# Has the tiles of a layer, and puts another in the place of each after so many ticks

@export var tiles: TileMapLayer
@export var at := 0
@export var to := 0
var ticks := 0
var there := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	there = tiles.get_cell_source_id(Vector2i(0, 0))
	if ticks == at:
		for x in range(-10, 12):
			tiles.set_cell(Vector2i(x, 0), 0, Vector2i(to, 0))
