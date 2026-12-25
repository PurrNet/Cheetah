extends Node2D

# Draws the TileMapLayer's cells as plain rectangles, because the demo's TileSet has no texture.

@export var layer: TileMapLayer
@export var color := Color(0.36, 0.4, 0.45)


func _ready() -> void:
	queue_redraw()


func _draw() -> void:
	if layer == null:
		return
	var size := Vector2(layer.tile_set.tile_size)
	for cell in layer.get_used_cells():
		var at := layer.position + Vector2(cell) * size
		draw_rect(Rect2(at, size), color)
		draw_rect(Rect2(at, size), color.darkened(0.25), false, 2.0)
