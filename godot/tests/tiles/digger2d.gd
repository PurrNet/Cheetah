class_name Digger2D
extends SimulatedIdentity2D

# Changes the rig's layers a round at a time, and then says what's in them and what's solid of them, for play_tiles.gd to hold to
# what Godot has of the same layers

signal dug(cell: Vector2i, hardness: int, what: String)

const EACH := 20
const STEP := 13.0

@export var layers: Array[TileMapLayer]
@export var shaft: TileMapLayer
@export var chest: PackedScene

var ticks := 0
var turn := 0
var answers := 0
var solid: Array[int] = []
var used: Array[Vector2i] = []
var tiles: Array[Vector3i] = []
var rects: Array[Rect2i] = []
var depth := 0


#@simulate
func _step(_delta: float) -> void:
	ticks += 1
	if ticks % 30 == 0:
		turn += 1
		for i in layers.size():
			change(layers[i], i)
	if ticks % 30 == 10:
		ask()
	if ticks % 60 == 45 and depth < 4:
		dig()
	if ticks == 100:
		var one := chest.instantiate() as Chest2D
		one.position = Vector2(-6000, 0)
		get_parent().add_child(one)


func dig() -> void:
	var cell := Vector2i(0, depth)
	var data := shaft.get_cell_tile_data(cell)
	if data:
		dug.emit(cell, data.get_custom_data("hardness") + 1, data.get_custom_data("named"))
	shaft.erase_cell(cell)
	depth += 1


func change(layer: TileMapLayer, which: int) -> void:
	if turn == 6:
		layer.clear()
		return
	if turn == 5:   # A great many at once, over several chunks
		for y in range(-20, 24):
			for x in range(-20, 24):
				layer.set_cell(Vector2i(x, y), 3, Vector2i(posmod(x * 3 + y, 7), 0))
		return
	if turn == 8:
		layer.collision_enabled = false
	elif turn == 9:
		layer.collision_enabled = true
		layer.enabled = which % 2 == 0
	elif turn == 10:
		layer.enabled = true
	for i in 14:
		var cell := Vector2i((i * 7 + turn * 3) % 9 - 1, (i * 5 + turn) % 8 - 1)
		var kind := (i + turn) % 8
		if kind == 7:
			layer.erase_cell(cell)
		elif kind == 6 and which in [0, 4, 5]:   # Turned over, which only a square cell's tile can be
			layer.set_cell(cell, 3, Vector2i(1, 0), TileSetAtlasSource.TRANSFORM_FLIP_H if i % 2 == 0 else TileSetAtlasSource.TRANSFORM_FLIP_V | TileSetAtlasSource.TRANSFORM_TRANSPOSE)
		elif kind == 5:
			layer.set_cell(layer.get_neighbor_cell(cell, TileSet.CELL_NEIGHBOR_BOTTOM_RIGHT_CORNER if which == 1 else TileSet.CELL_NEIGHBOR_BOTTOM_SIDE), 3, Vector2i(1, 0), 1)
		elif kind == 4:
			var around := layer.get_surrounding_cells(cell)
			layer.set_cell(around[i % around.size()], layer.get_cell_source_id(cell), layer.get_cell_atlas_coords(cell), layer.get_cell_alternative_tile(cell))
		else:
			layer.set_cell(layer.local_to_map(layer.map_to_local(cell)), 3, Vector2i(kind * 2 % 7, 0))


func ask() -> void:
	solid.clear()
	used.clear()
	tiles.clear()
	rects.clear()
	var space := get_world_2d().direct_space_state
	for layer in layers:
		rects.append(layer.get_used_rect())
		for y in EACH:
			for x in EACH:
				var query := PhysicsShapeQueryParameters2D.new()
				var dot := CircleShape2D.new()
				dot.radius = 3.0   # Wider than what's left between two tiles that share only a part of a side
				query.shape = dot
				query.collision_mask = 3
				query.transform = Transform2D(0.0, layer.to_global(Vector2(x * STEP - 40.0, y * STEP - 40.0)))
				var hits := space.intersect_shape(query, 1)
				solid.append(1 if hits.size() > 0 else 0)
		for cell in layer.get_used_cells():
			if cell.x > -4 and cell.x < 12 and cell.y > -4 and cell.y < 12:
				used.append(cell)
				tiles.append(Vector3i(layer.get_cell_source_id(cell), layer.get_cell_atlas_coords(cell).x, layer.get_cell_alternative_tile(cell)))
	answers += 1
