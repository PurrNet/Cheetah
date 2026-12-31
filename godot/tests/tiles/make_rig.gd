## How rig2d.tscn, chest2d.tscn and the TileSets (*2d.tres) were made. Run again in a project with the addon and this folder at
## res://tests/tiles, and commit what it writes:
##   godot --headless --path <project> --script res://tests/tiles/make_rig.gd
## (without the unique_id that a newer Godot gives each node)
extends SceneTree

const HERE := "res://tests/tiles/"
const SHAPES := {"square": [TileSet.TILE_SHAPE_SQUARE, 0, 0, Vector2i(32, 32)], "iso": [TileSet.TILE_SHAPE_ISOMETRIC, TileSet.TILE_LAYOUT_DIAMOND_DOWN, 0, Vector2i(64, 32)],
	"hex": [TileSet.TILE_SHAPE_HEXAGON, TileSet.TILE_LAYOUT_STACKED, 0, Vector2i(32, 32)], "half": [TileSet.TILE_SHAPE_HALF_OFFSET_SQUARE, TileSet.TILE_LAYOUT_STACKED_OFFSET, 1, Vector2i(32, 32)]}

var _root: Node


func _initialize() -> void:
	for name: String in SHAPES:
		_tiles(name)
	_chest()
	_rig()
	quit()


# What tiles there are, by their x in the atlas: 0 full, 1 a slope, 2 a frame with a hole in it, 3 solid from above alone, 4 full on
# the second physics layer, 5 nothing to collide with, 6 a slope that lies in the middle of its cell. 1 has an alternative, 1, that's its lower half
func _tiles(name: String) -> void:
	var set := TileSet.new()
	set.tile_shape = SHAPES[name][0]
	set.tile_layout = SHAPES[name][1]
	set.tile_offset_axis = SHAPES[name][2]
	set.tile_size = SHAPES[name][3]
	set.add_physics_layer()
	set.set_physics_layer_collision_layer(0, 1)
	set.add_physics_layer()
	set.set_physics_layer_collision_layer(1, 2)
	for each: Array in [["hardness", TYPE_INT], ["named", TYPE_STRING]]:
		set.add_custom_data_layer()
		set.set_custom_data_layer_name(set.get_custom_data_layers_count() - 1, each[0])
		set.set_custom_data_layer_type(set.get_custom_data_layers_count() - 1, each[1])
	var source := TileSetAtlasSource.new()
	source.texture = load("res://addons/purrnet/icons/purricon.png")
	source.texture_region_size = Vector2i(16, 16)
	set.add_source(source, 3)
	var h := Vector2(set.tile_size) / 2.0
	var full := [Vector2(-h.x, -h.y), Vector2(h.x, -h.y), Vector2(h.x, h.y), Vector2(-h.x, h.y)]
	if name == "iso":
		full = [Vector2(0, -h.y), Vector2(h.x, 0), Vector2(0, h.y), Vector2(-h.x, 0)]
	elif name == "hex":
		full = [Vector2(0, -h.y), Vector2(h.x, -h.y / 2), Vector2(h.x, h.y / 2), Vector2(0, h.y), Vector2(-h.x, h.y / 2), Vector2(-h.x, -h.y / 2)]
	var i := h / 2.0
	var tiles := [[full], [[Vector2(-h.x, h.y), Vector2(h.x, -h.y), Vector2(h.x, h.y)]],
		[[Vector2(-h.x, -h.y), Vector2(h.x, -h.y), Vector2(h.x, -i.y), Vector2(-h.x, -i.y)], [Vector2(-h.x, i.y), Vector2(h.x, i.y), Vector2(h.x, h.y), Vector2(-h.x, h.y)],
			[Vector2(-h.x, -h.y), Vector2(-i.x, -h.y), Vector2(-i.x, h.y), Vector2(-h.x, h.y)], [Vector2(i.x, -h.y), Vector2(h.x, -h.y), Vector2(h.x, h.y), Vector2(i.x, h.y)]],
		[], [], [], [[Vector2(-i.x, i.y), Vector2(i.x, -i.y), Vector2(i.x, i.y)]]]
	for x in tiles.size():
		source.create_tile(Vector2i(x, 0))
		var data := source.get_tile_data(Vector2i(x, 0), 0)
		for outline: Array in tiles[x]:
			_solid(data, 0, outline)
		data.set_custom_data("hardness", x * 10)
		data.set_custom_data("named", ["dirt", "slope", "frame", "ledge", "glass", "grass", "wedge"][x])
	_solid(source.get_tile_data(Vector2i(3, 0), 0), 0, [Vector2(-h.x, -h.y), Vector2(h.x, -h.y), Vector2(h.x, -i.y), Vector2(-h.x, -i.y)], true)
	_solid(source.get_tile_data(Vector2i(4, 0), 0), 1, full)
	source.create_alternative_tile(Vector2i(1, 0), 1)
	_solid(source.get_tile_data(Vector2i(1, 0), 1), 0, [Vector2(-h.x, 0), Vector2(h.x, 0), Vector2(h.x, h.y), Vector2(-h.x, h.y)])
	ResourceSaver.save(set, HERE + name + "2d.tres")


func _solid(data: TileData, layer: int, outline: Array, one_way := false) -> void:
	var i := data.get_collision_polygons_count(layer)
	data.add_collision_polygon(layer)
	data.set_collision_polygon_points(layer, i, PackedVector2Array(outline))
	data.set_collision_polygon_one_way(layer, i, one_way)


func _add(node: Node, name: String, under: Node, at := Vector2.ZERO) -> Node:
	node.name = name
	under.add_child(node)
	node.owner = _root
	if node is Node2D:
		node.position = at
	return node


func _layer(name: String, set: String, under: Node, at: Vector2, cells: Dictionary) -> TileMapLayer:
	var layer := _add(TileMapLayer.new(), name, under, at) as TileMapLayer
	layer.tile_set = load(HERE + set + "2d.tres")
	for cell: Vector2i in cells:
		layer.set_cell(cell, 3, Vector2i(cells[cell], 0))
	return layer


func _shape(under: Node, shape: Shape2D) -> void:
	(_add(CollisionShape2D.new(), "Shape", under) as CollisionShape2D).shape = shape


func _rect(size: Vector2) -> RectangleShape2D:
	var shape := RectangleShape2D.new()
	shape.size = size
	return shape


func _scripted(node: Node, script: String) -> Node:
	node.set_script(load(HERE + script + "2d.gd"))
	return node


# A scene that code makes, with a layer in it
func _chest() -> void:
	_root = _scripted(Node2D.new(), "chest")
	_root.name = "Chest"
	_layer("Lid", "square", _root, Vector2(0, -40), {Vector2i(0, 0): 0, Vector2i(1, 0): 2, Vector2i(2, 0): 0})
	var packed := PackedScene.new()
	packed.pack(_root)
	ResourceSaver.save(packed, HERE + "chest2d.tscn")
	_root.free()


func _rig() -> void:
	_root = Node2D.new()
	_root.name = "Rig2D"
	var layers: Array[TileMapLayer] = []
	var some := {}
	for i in 30:
		some[Vector2i((i * 7) % 8 - 1, (i * 5) % 9 - 1)] = i % 7
	for name: String in SHAPES:
		layers.append(_layer(name.capitalize(), name, _root, Vector2(5000 * layers.size(), 0), some))
	var turned := _layer("Turned", "square", _root, Vector2(20000, 0), some)
	turned.rotation = 0.5
	turned.scale = Vector2(1.5, -1)
	layers.append(turned)
	# One on a body that moves, whose own shape is on a layer that nothing asks for
	var raft := _add(_scripted(AnimatableBody2D.new(), "raft"), "Raft", _root, Vector2(25000, 0)) as AnimatableBody2D
	raft.collision_layer = 8
	_shape(raft, _rect(Vector2(10, 10)))
	layers.append(_layer("Deck", "square", raft, Vector2(-100, 20), some))
	var digger := _add(_scripted(Node2D.new(), "digger"), "Digger", _root)
	digger.set("layers", layers)
	digger.set("chest", load(HERE + "chest2d.tscn"))
	# A crate on a column of tiles that are dug one by one
	var column := {}
	for y in 6:
		column[Vector2i(0, y)] = 0
	digger.set("shaft", _layer("Shaft", "square", _root, Vector2(-1000, 0), column))
	_shape(_add(RigidBody2D.new(), "Crate", _root, Vector2(-984, -20)), _rect(Vector2(20, 20)))
	# A character that tunnels through what it meets, on a floor of its own
	var wall := {}
	for x in 12:
		wall[Vector2i(x, 2)] = 0
	for y in 2:
		for x in range(4, 12):
			wall[Vector2i(x, y)] = 5 if x == 9 else 0
	_layer("Wall", "square", _root, Vector2(-2000, 0), wall)
	_shape(_add(_scripted(CharacterBody2D.new(), "hero"), "Hero", _root, Vector2(-1970, 40)), _rect(Vector2(20, 40)))
	# What stands on a ledge that's solid from above alone, and what a mask lets through to the second physics layer
	var ledges := {}
	for x in 4:
		ledges[Vector2i(x, 0)] = 3
		ledges[Vector2i(x, 3)] = 4
	_layer("Ledges", "square", _root, Vector2(-3000, 0), ledges)
	_shape(_add(RigidBody2D.new(), "Stands", _root, Vector2(-2970, -20)), _rect(Vector2(20, 20)))
	var passes := _add(RigidBody2D.new(), "Passes", _root, Vector2(-2910, -20)) as RigidBody2D
	passes.collision_mask = 2
	_shape(passes, _rect(Vector2(20, 20)))
	var packed := PackedScene.new()
	packed.pack(_root)
	ResourceSaver.save(packed, HERE + "rig2d.tscn")
	_root.free()
