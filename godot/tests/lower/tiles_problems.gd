extends SimulatedIdentity2D

# What of a TileMapLayer isn't in the match, each with what to write instead

@onready var ground: TileMapLayer = $Ground

var seen := 0
var at := Vector2.ZERO


#@simulate
func _step(_delta: float) -> void:
	ground.visible = false
	ground.modulate = Color.RED
	ground.tile_set = null
	ground.set_pattern(Vector2i.ZERO, ground.get_pattern([]))
	ground.update_internals()
	ground.fix_invalid_tiles()
	ground.set_cells_terrain_connect([Vector2i.ZERO], 0, 0)
	seen = ground.get_coords_for_body_rid(RID()).x
	ground.set_cell(at, 0)
	ground.set_cell(global_position, 0)
	ground.set_cell("a", 0)
	ground.set_cell()
	ground.get_cell_source_id(Vector2i.ZERO, true)
	ground.enabled = 1
	seen = ground.tile_set.get_source_count()
	var data := ground.get_cell_tile_data(Vector2i.ZERO)
	data.terrain = 2
	data.modulate = Color.RED
	seen = data.z_index
	seen = data.get_collision_polygon_points(0, 0).size()
