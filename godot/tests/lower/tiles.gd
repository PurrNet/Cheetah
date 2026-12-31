class_name Digger
extends SimulatedCharacterBody2D

# The tiles of a TileMapLayer, read and changed in the match: one under this node, one the Inspector sets, a list of them, and
# what a body met.

signal broke(cell: Vector2i, source: int)

const WALL := 0
const DIRT := Vector2i(1, 0)

@export var ground: TileMapLayer
@export var floors: Array[TileMapLayer]
@onready var plants: TileMapLayer = $Plants

var dug := 0
var last := Vector2i.ZERO


#@on(spawned)
func _spawned() -> void:
	ground.clear()
	ground.set_cell(Vector2i(2, 3), WALL, DIRT, 1)
	ground.set_cell(Vector2i(2, 4), WALL, DIRT)
	ground.set_cell(Vector2i(2, 5))
	ground.set_cell(last, WALL, DIRT, TileSetAtlasSource.TRANSFORM_FLIP_H | TileSetAtlasSource.TRANSFORM_TRANSPOSE)
	for floor in floors:
		floor.erase_cell(Vector2i.ZERO)
		floor.enabled = false


#@simulate
func _step(_delta: float) -> void:
	var cell := ground.local_to_map(ground.to_local(global_position + Vector2(0, 20)))
	var tile := ground.get_cell_tile_data(cell)
	if tile and tile.get_collision_polygons_count(0) > 0:
		broke.emit(cell, ground.get_cell_source_id(cell))
		ground.erase_cell(cell)
		dug += 1
	if ground.get_cell_source_id(cell) == -1 and ground.get_cell_atlas_coords(cell) == Vector2i(-1, -1):
		last = ground.get_neighbor_cell(cell, TileSet.CELL_NEIGHBOR_BOTTOM_SIDE)
	for near in ground.get_surrounding_cells(cell):
		if ground.get_cell_alternative_tile(near) != 0 or ground.is_cell_flipped_h(near):
			plants.set_cell(near, 1, Vector2i(0, 2))
	velocity = Vector2(plants.get_used_cells().size() + plants.get_used_cells_by_id(1).size(), plants.tile_set.tile_size.y)
	global_position = ground.to_global(ground.map_to_local(ground.get_used_rect().position))
	ground.collision_enabled = not ground.collision_enabled
	if move_and_slide():
		for i in get_slide_collision_count():
			var hit := get_slide_collision(i)
			var layer := hit.get_collider() as TileMapLayer
			if layer:
				layer.erase_cell(layer.local_to_map(layer.to_local(hit.get_position() - hit.get_normal())))


# A layer that code picks, told what more code works out
#@on(Simulated.player_joined)
func _opened(_player: int) -> void:
	floors[next()].enabled = next() > 0


func next() -> int:
	dug += 1
	return dug % 2
