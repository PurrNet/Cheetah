## The TileMapLayers of a match whose code reads or changes their tiles, as the build reads them of a scene and the lowering
## writes them (PurrBuildTiles, PurrLowerTiles): each case a scene made here of Godot's nodes and checked as shapes_cases.gd's
## are. What they do when played is tests/tiles. Run by purr_godot_lower.
extends "res://tests/shapes_cases.gd"

const DIGS := "extends SimulatedIdentity2D\n\n@onready var ground: TileMapLayer = $Ground" + TICKS + "\tground.erase_cell(Vector2i.ZERO)\n"
const FULL: Array[Vector2] = [Vector2(-32, -32), Vector2(32, -32), Vector2(32, 32), Vector2(-32, 32)]
const TOP: Array[Vector2] = [Vector2(-32, -32), Vector2(32, -32), Vector2(32, -16), Vector2(-32, -16)]

var sets := []   # The TileSets of the case, which the project has


func _initialize() -> void:
	out = OS.get_cmdline_user_args()[0]
	DirAccess.make_dir_recursive_absolute(out)
	_named()
	_fields()
	_not_of_code()
	_with_no_tiles()
	_shown_alone()
	_with_none_to_hit()
	_flipped()
	_layered()
	_carry()
	_joined()
	_data()
	_data_refused()
	_shaped()
	_turned()
	_carried()
	_made()
	_lost()
	_with_no_set()
	_missing()
	print("%d of %d scenes of tiles as they should be" % [cases - failed, cases])
	quit(1 if failed > 0 else 0)


func _lower(root: Node, scripts: Array) -> PurrLower:
	var scene := []
	var build := PurrBuild.new()
	var simulated := {}
	for s in scripts:
		simulated[s.path] = true
	build._walk(root, root, simulated, scene)
	var lower := PurrLower.new()
	lower.tile_sets_finder = func() -> Array: return sets
	lower.scene_reader = func(path: String) -> Dictionary: return build._scene_root(path, simulated)
	lower.lower(scripts, scene, {}, "Test")
	root.free()
	lower.errors.append_array(lower.tiles.problems)
	return lower


# A TileSet with an atlas, source 0, of so many tiles in a row, each with these outlines on its first physics layer
func _tiles_of(tiles: Array, size := Vector2i(64, 64)) -> TileSet:
	var set := TileSet.new()
	set.tile_size = size
	set.add_physics_layer()
	set.set_physics_layer_collision_layer(0, 1)
	var source := TileSetAtlasSource.new()
	source.texture = load("res://addons/purrnet/icons/purricon.png")
	source.texture_region_size = Vector2i(16, 16)
	set.add_source(source, 0)
	for x in tiles.size():
		source.create_tile(Vector2i(x, 0))
		for outline: Array in tiles[x]:
			_solid(_tile(set, x), outline)
	sets = [set]
	return set


func _tile(set: TileSet, x: int, alternative := 0) -> TileData:
	return (set.get_source(0) as TileSetAtlasSource).get_tile_data(Vector2i(x, 0), alternative)


func _solid(data: TileData, outline: Array, layer := 0, one_way := false) -> void:
	var i := data.get_collision_polygons_count(layer)
	data.add_collision_polygon(layer)
	data.set_collision_polygon_points(layer, i, PackedVector2Array(outline))
	data.set_collision_polygon_one_way(layer, i, one_way)


# `cells`: where the atlas's tiles are, by their numbers in it
func _layer(name: String, set: TileSet, cells: Dictionary) -> TileMapLayer:
	var layer := TileMapLayer.new()
	layer.name = name
	layer.tile_set = set
	for cell: Vector2i in cells:
		layer.set_cell(cell, 0, Vector2i(cells[cell], 0))
	return layer


# `ground.erase_cell(...)` of `$Ground`: its cells and its colliders are the match's
func _named() -> void:
	var set := _tiles_of([[FULL], []])
	var s := _script(DIGS)
	var ground := _layer("Ground", set, {Vector2i(0, 0): 0, Vector2i(1, 0): 0, Vector2i(-1, 20): 1})
	ground.position = Vector2(10, 20)
	_case("a layer that code names by its path has its cells, its body and what its tiles collide as",
		_lower(_root([_node(Node2D.new(), "Digger", s, [ground])], true), [s]), [
			"Box2D.Body { type = Box2D.BodyType.Static, position = float2(10.0, 20.0) }, Box2D.Pieces { friction = 1.0 }, Tiles.TileColliders { all = [Tiles.TileSource { layer = 0 }], join = Tiles.TileJoin.Solid, margin = 2.56 }, Tiles.Tilemap { layout = Tiles.Layout.Cells0, baked = Tiles.Cells.Map1, least = int3(-1, 0, 0), most = int3(2, 21, 1) }, Godot.TileMapLayer { tile_set = Godot.TileSet.Set0 }",
			"{ ground = node_1 }", "Godot.EraseCell(world,", "chunks = [int3(0, 0, 0), int3(-1, 1, 0)]", "cells = [1,1,0,",
			"data Tiles.Tile Set0_0_0_0_0 { source = 0, atlas = int2(0, 0), collider = Tiles.TileCollider.Shape, shape = Tiles.Shape.Shape0 }", "data Tiles.Tile Set0_0_1_0_0 { source = 0, atlas = int2(1, 0) }"],
		[], ["Box2D.Chain", "Box2D.Box "])


# Fields the Inspector sets, one or a list, in code that only reads
func _fields() -> void:
	var set := _tiles_of([[FULL], []])
	var s := _script("extends SimulatedIdentity2D\n\n@export var ground: TileMapLayer\n@export var more: Array[TileMapLayer]\nvar at := Vector2i.ZERO" + TICKS + "\tif ground.get_cell_source_id(at) == -1:\n\t\tat = more[0].get_used_rect().size\n")
	var digger := _node(Node2D.new(), "Digger", s, [])
	var layers := [_layer("Ground", set, {Vector2i(0, 0): 0}), _layer("Back", set, {Vector2i(0, 0): 1}), _layer("Front", set, {Vector2i(3, 0): 0})]
	digger.set("ground", layers[0])
	digger.set("more", [layers[1], layers[2]] as Array[TileMapLayer])
	_case("layers of fields, one and a list", _lower(_root([digger] + layers, true), [s]), ["Tiles.Cells.Map3", "ground = node_1", "[node_2, node_3]"], [], ["Tiles.Cells.Map4"])


# Another layer that collides is the match's too, so that a hit on it can be told; one of a game that asks for none is scenery
func _not_of_code() -> void:
	var set := _tiles_of([[FULL], []])
	var s := _script(DIGS)
	_case("another layer that collides is one of the match's", _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", set, {})]), _layer("Walls", set, {Vector2i(0, 0): 0})], true), [s]),
		["Box2D.Body { type = Box2D.BodyType.Static, position = float2(0.0, 0.0) }, Box2D.Pieces { friction = 1.0 }, Tiles.TileColliders { all = [Tiles.TileSource { layer = 0 }], join = Tiles.TileJoin.Solid, margin = 2.56 }, Tiles.Tilemap { layout = Tiles.Layout.Cells0, baked = Tiles.Cells.Map1"], [], ["Box2D.Chain"])
	var idle := _script("extends SimulatedIdentity2D\n\nvar ticks := 0" + TICKS + "\tticks += 1\n")
	_case("...and scenery where code uses none", _lower(_root([_node(Node2D.new(), "Idle", idle, []), _layer("Walls", set, {Vector2i(0, 0): 0})], true), [idle]), ["Box2D.Chain"], [], ["Tiles."])


# One with no tiles yet has a body for those code puts there, in a game whose code may
func _with_no_tiles() -> void:
	var set := _tiles_of([[FULL], []])
	var builds := _script(DIGS.replace("erase_cell(Vector2i.ZERO)", "set_cell(Vector2i.ZERO, 0, Vector2i.ZERO)"))
	_case("an empty layer that code fills", _lower(_root([_node(Node2D.new(), "Digger", builds, [_layer("Ground", set, {})])], true), [builds]),
		["Box2D.Pieces { friction = 1.0 }", "Tiles.Tilemap { layout = Tiles.Layout.Cells0 }"], [], ["Tiles.Cells"])
	var met := _script("extends SimulatedCharacterBody2D" + TICKS + "\tmove_and_slide()\n\tfor i in get_slide_collision_count():\n\t\tvar layer := get_slide_collision(i).get_collider() as TileMapLayer\n\t\tif layer:\n\t\t\tlayer.clear()\n")
	_case("...and one that code knows by what it met", _lower(_root([_node(CharacterBody2D.new(), "Hero", met, [_shape2d("Shape", CircleShape2D.new())]), _layer("Ground", set, {})], true), [met]),
		["Tiles.Tilemap { layout = Tiles.Layout.Cells0 }", "world.Has<Godot.TileMapLayer>(e)"])
	var idle := _script("extends SimulatedIdentity2D\n\nvar ticks := 0" + TICKS + "\tticks += 1\n")
	_case("...and none where no code could", _lower(_root([_node(Node2D.new(), "Idle", idle, []), _layer("Ground", set, {})], true), [idle]), [], [], ["Tiles.", "Box2D.Body {"])


# One whose tiles collide with nothing has its cells alone
func _with_none_to_hit() -> void:
	var set := _tiles_of([[], []])
	var s := _script(DIGS)
	_case("a layer with nothing to collide with", _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", set, {Vector2i(0, 0): 0})])], true), [s]),
		["Tiles.Tilemap { layout = Tiles.Layout.Cells0, baked = Tiles.Cells.Map1", "Godot.TileMapLayer { tile_set = Godot.TileSet.Set0 }"], [], ["Tiles.TileColliders", "Box2D.Pieces"])
	# ...and asks where they are, in a game with no 2D body to say it's one
	var asks := _script("extends SimulatedIdentity2D\n\n@onready var ground: TileMapLayer = $Ground\nvar at := Vector2.ZERO" + TICKS + "\tat = ground.to_global(ground.map_to_local(ground.local_to_map(ground.to_local(at))))\n")
	_case("...where a place in it is", _lower(_root([_node(Node2D.new(), "Asks", asks, [_layer("Ground", set, {Vector2i(0, 0): 0})])], true), [asks]), ["Godot.OutOfLayer(", "Godot.IntoLayer("])
	# ...and one with a script of its own stays for that one, where another's text happens to have its name
	var grows := _script("extends SimulatedIdentity2D\n\nvar ticks := 0" + TICKS + "\tticks += 1\n")
	var digs := _script(DIGS.replace("Ground", "Dirt") + "\t# (not the Ground)\n")
	var ground := _layer("Ground", set, {Vector2i(0, 0): 0})
	ground.set_script(load(grows.path))
	_case("...one with a script of its own", _lower(_root([_node(Node2D.new(), "Digger", digs, [_layer("Dirt", set, {Vector2i(0, 0): 0})]), ground], true), [digs, grows]), ["Tiles.Cells.Map1", "Tiles.Cells.Map2"])


# One that is off, or only its colliders are
func _shown_alone() -> void:
	var set := _tiles_of([[FULL]])
	var s := _script("extends SimulatedIdentity2D\n\n@onready var a: TileMapLayer = $A" + TICKS + "\ta.enabled = not a.enabled\n\t$B.collision_enabled = a.is_enabled()\n\t$B.set_collision_enabled(false)\n")
	var off := _layer("A", set, {Vector2i(0, 0): 0})
	off.enabled = false
	var bare := _layer("B", set, {Vector2i(0, 0): 0})
	bare.collision_enabled = false
	_case("a layer that starts off, and one whose colliders do", _lower(_root([_node(Node2D.new(), "Switch", s, [off, bare])], true), [s]), [
		"Box2D.Pieces { friction = 1.0, off = true }", "Godot.TileMapLayer { enabled = false, tile_set", "Godot.TileMapLayer { collision_enabled = false, tile_set", "edited.enabled = ", "edited.collision_enabled = "])


func _flipped() -> void:
	var set := _tiles_of([[[Vector2(-32, 32), Vector2(32, -32), Vector2(32, 32)]]])
	(set.get_source(0) as TileSetAtlasSource).create_alternative_tile(Vector2i.ZERO, 3)
	var ground := _layer("Ground", set, {Vector2i(0, 0): 0})
	ground.set_cell(Vector2i(1, 0), 0, Vector2i.ZERO, 3)
	ground.set_cell(Vector2i(2, 0), 0, Vector2i.ZERO, TileSetAtlasSource.TRANSFORM_FLIP_H)
	ground.set_cell(Vector2i(3, 0), 0, Vector2i.ZERO, 3 | TileSetAtlasSource.TRANSFORM_FLIP_V | TileSetAtlasSource.TRANSFORM_TRANSPOSE)
	var s := _script(DIGS)
	_case("cells that turn their tile over, and an alternative", _lower(_root([_node(Node2D.new(), "Digger", s, [ground])], true), [s]), [
		"Tiles.CellKind { tile = Tiles.Tile.Set0_0_0_0_0 }, Tiles.CellKind { tile = Tiles.Tile.Set0_0_0_0_3 }",
		"Tiles.CellKind { tile = Tiles.Tile.Set0_0_0_0_0, own = int(Tiles.Looks.Turn) | int(Tiles.Looks.Flags), turn = float4(-1, 0, 0, 1), flags = 4096 }",
		"Tiles.CellKind { tile = Tiles.Tile.Set0_0_0_0_3, own = int(Tiles.Looks.Turn) | int(Tiles.Looks.Flags), turn = float4(0, -1, 1, 0), flags = 24576 }", "alternative = 3", "cells = [1,2,3,4,0,"])


# A TileSet's further physics layers are parts of the body with a filter of their own, as is what's solid from above alone
func _layered() -> void:
	var set := _tiles_of([[FULL], []])
	set.add_physics_layer()
	set.set_physics_layer_collision_layer(1, 4)
	set.set_physics_layer_collision_mask(1, 2)
	var ice := PhysicsMaterial.new()
	ice.friction = 0.1
	ice.bounce = 0.5
	ice.absorbent = true
	set.set_physics_layer_physics_material(1, ice)
	_solid(_tile(set, 1), FULL, 1)
	_solid(_tile(set, 1), TOP, 0, true)
	var s := _script(DIGS)
	_case("two physics layers and a one-way tile", _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", set, {Vector2i(0, 0): 0})])], true), [s]), [
		"Spawn(Box2D.Part { of = body_1 }, Box2D.Pieces { friction = 1.0 }, Tiles.TileColliders { all = [Tiles.TileSource { layer = 1, map = body_1 }], join = Tiles.TileJoin.Rows, margin = 2.56 }, Box2D.OneWay {",
		"Spawn(Box2D.Part { of = body_1 }, Box2D.Pieces { friction = 0.1, bounce = 0.5 }, Tiles.TileColliders { all = [Tiles.TileSource { layer = 2, map = body_1 }], join = Tiles.TileJoin.Solid, margin = 2.56 }, Box2D.Mixing { bounce = Box2D.Mix.Taken }, Box2D.CollisionFilter {"], [], ["@@"])


# Tiles with a Linear Velocity are a part of the body for each speed, in a match that has the tiles and in one where they're scenery
func _carry() -> void:
	var set := _tiles_of([[FULL], [FULL], [FULL], [TOP]])
	for each: Array in [[1, Vector2(50, 0)], [2, Vector2(-20, 0)], [3, Vector2(50, 0)]]:
		_tile(set, each[0]).set_constant_linear_velocity(0, each[1])
	var cells := {Vector2i(0, 0): 0, Vector2i(1, 0): 1, Vector2i(2, 0): 1, Vector2i(3, 0): 2, Vector2i(4, 0): 3}
	var s := _script(DIGS)
	_case("tiles that carry what's on them", _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", set, cells)])], true), [s]), [
		"Box2D.Pieces { friction = 1.0 }, Tiles.TileColliders { all = [Tiles.TileSource { layer = 0 }], join = Tiles.TileJoin.Solid, margin = 2.56 }, ",
		"Tiles.TileColliders { all = [Tiles.TileSource { layer = 0, speed = 1, map = body_1 }], join = Tiles.TileJoin.Solid, margin = 2.56 }, Box2D.Belt { velocity = float2(50.0, 0.0), spin = 0.0 }",
		"Tiles.TileColliders { all = [Tiles.TileSource { layer = 0, speed = 2, map = body_1 }], join = Tiles.TileJoin.Solid, margin = 2.56 }, Box2D.Belt { velocity = float2(-20.0, 0.0), spin = 0.0 }"], [], ["speed = 3", "@@"])
	var plain := _script("extends SimulatedIdentity2D\n\nvar seen := 0" + TICKS + "\tseen += 1\n")
	var painted := _lower(_root([_node(Node2D.new(), "Digger", plain, [_layer("Ground", set, cells)])], true), [plain])
	_case("painted tiles that do", painted, ["Box2D.Belt { velocity = float2(50.0, 0.0), spin = 0.0 }", "Box2D.Belt { velocity = float2(-20.0, 0.0), spin = 0.0 }", "Box2D.Chain { points = "], [], ["Tiles.TileColliders", "@@"])
	var all := _tiles_of([[FULL]])
	_tile(all, 0).set_constant_linear_velocity(0, Vector2(0, -50))
	_case("...and where every tile does", _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", all, {Vector2i(0, 0): 0})])], true), [s]), [
		"Tiles.TileColliders { all = [Tiles.TileSource { layer = 0, speed = 1, map = body_1 }], join = Tiles.TileJoin.Solid, margin = 2.56 }, Box2D.Belt { velocity = float2(0.0, -50.0), spin = 0.0 }"])
	_case("...painted", _lower(_root([_node(Node2D.new(), "Digger", plain, [_layer("Ground", all, {Vector2i(0, 0): 0})])], true), [plain]), ["Box2D.Belt { velocity = float2(0.0, -50.0), spin = 0.0 }"])


# Outlines that touch are one, with a hole where they leave one
func _joined() -> void:
	var sides := [[Vector2(-32, -32), Vector2(32, -32), Vector2(32, -16), Vector2(-32, -16)], [Vector2(-32, 16), Vector2(32, 16), Vector2(32, 32), Vector2(-32, 32)],
		[Vector2(-32, -32), Vector2(-16, -32), Vector2(-16, 32), Vector2(-32, 32)], [Vector2(16, -32), Vector2(32, -32), Vector2(32, 32), Vector2(16, 32)]]
	var set := _tiles_of([sides, [FULL, [Vector2(-16, -16), Vector2(16, -16), Vector2(0, 16)]]])
	var s := _script(DIGS)
	_case("a tile of several outlines", _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", set, {Vector2i(0, 0): 0})])], true), [s]), [
		"rings = [Tiles.Ring { from = 0, count = 4, layer = 0 }, Tiles.Ring { from = 4, count = 4, layer = 0 }], pieces = [Tiles.Ring { from = 8, count = 4, layer = 0 }, Tiles.Ring { from = 12,",
		"rings = [Tiles.Ring { from = 0, count = 4, layer = 0 }], pieces = [Tiles.Ring { from = 4, count = 4, layer = 0 }] }"])


# What code asks of a tile's TileData is a function the build writes, with what each tile has
func _data() -> void:
	var set := _tiles_of([[FULL], []])
	for each: Array in [["hardness", TYPE_INT], ["name of it", TYPE_STRING], ["push", TYPE_VECTOR2], ["ore", TYPE_BOOL]]:
		set.add_custom_data_layer()
		set.set_custom_data_layer_name(set.get_custom_data_layers_count() - 1, each[0])
		set.set_custom_data_layer_type(set.get_custom_data_layers_count() - 1, each[1])
	set.add_terrain_set()
	set.add_terrain(0)
	_tile(set, 0).terrain_set = 0
	_tile(set, 0).terrain = 0
	_tile(set, 0).set_custom_data("hardness", 7)
	_tile(set, 1).set_custom_data("name of it", "gold \"ore\"")
	_tile(set, 1).set_custom_data("push", Vector2(1, 2))
	_tile(set, 1).set_custom_data("ore", true)
	var s := _script("extends SimulatedIdentity2D\n\nvar seen := 0\nvar said := \"\"\nvar push := Vector2.ZERO" + TICKS + "\tvar data := ($Ground as TileMapLayer).get_cell_tile_data(Vector2i.ZERO)\n\tif data == null:\n\t\treturn\n"
		+ "\tseen += data.get_custom_data(\"hardness\")\n\tsaid = data.get_custom_data(\"name of it\") as String\n\tpush = data.get_custom_data_by_layer_id(2)\n\tif data.get_custom_data(\"ore\") and data.has_custom_data(\"ore\") and data.terrain == 0 and data.terrain_set != -1 and data.probability > 0.5:\n\t\tseen = data.get_collision_polygons_count(0)\n")
	_case("the custom data of a tile, by its name and by its number", _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", set, {Vector2i(0, 0): 0})])], true), [s]), [
		"const List<int> GodotTile_data_hardness_intOf = [0, 7, 0];", "    switch (int(tile))\n    {\n        case 2: return \"gold \\\"ore\\\"\";\n    }\n    return \"\";",
		"const List<float2> GodotTile_layer_2_float2Of = [float2(0.0, 0.0), float2(0.0, 0.0), float2(1.0, 2.0)];", "const List<bool> GodotTile_has_ore_boolOf = [false, true, true];",
		"const List<int> GodotTile_own_terrain_intOf = [0, 0, -1];", "const List<int> GodotTile_polygons_0_intOf = [0, 1, 0];", "if (tile == default)"])


func _data_refused() -> void:
	var asks := func(line: String) -> Dictionary: return _script("extends SimulatedIdentity2D\n\nvar seen := 0" + TICKS + "\tvar data := ($Ground as TileMapLayer).get_cell_tile_data(Vector2i.ZERO)\n\tif data:\n\t\t%s\n" % line)
	var set := _tiles_of([[FULL], []])
	set.add_custom_data_layer()
	set.set_custom_data_layer_name(0, "hardness")
	set.set_custom_data_layer_type(0, TYPE_INT)
	set.add_custom_data_layer()
	set.set_custom_data_layer_name(1, "drops")
	set.set_custom_data_layer_type(1, TYPE_OBJECT)
	var other := TileSet.new()
	other.add_custom_data_layer()
	other.set_custom_data_layer_name(0, "both")
	other.set_custom_data_layer_type(0, TYPE_STRING)
	for each: Array in [["seen = data.get_custom_data(\"hard\")", "They have `hardness`, `drops`"], ["seen = data.get_custom_data(\"drops\")", "is an Object, which simulated code can't read"],
			["seen = data.get_custom_data_by_layer_id(0)", "Give them the same type, or ask by name"], ["seen = data.get_custom_data(str(seen))", "takes the name of a custom data layer, written there"],
			["data.set_custom_data(\"hardness\", 2)", "is what the TileSet says of this tile wherever it is"], ["data.modulate = Color.RED", "of a TileData isn't part of the match"]]:
		var s: Dictionary = asks.call(each[0])
		sets = [set, other] if "layer_id" in each[0] else [set]
		_case("refused: " + each[0], _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", set, {Vector2i(0, 0): 0})])], true), [s]), [], [each[1]])


# Every shape of tile and way to lay them out: where its cells are
func _shaped() -> void:
	for shape in [TileSet.TILE_SHAPE_SQUARE, TileSet.TILE_SHAPE_ISOMETRIC, TileSet.TILE_SHAPE_HALF_OFFSET_SQUARE, TileSet.TILE_SHAPE_HEXAGON]:
		for layout in ([0] if shape == TileSet.TILE_SHAPE_SQUARE else range(6)):
			for axis in ([0] if shape == TileSet.TILE_SHAPE_SQUARE else range(2)):
				var set := _tiles_of([[]], Vector2i(64, 32))
				set.tile_shape = shape
				set.tile_layout = layout
				set.tile_offset_axis = axis
				var layer := _layer("Ground", set, {})
				var its := PurrBuildTiles.describe(layer, Transform2D.IDENTITY)
				cases += 1
				var wrong := _misplaced(layer, its.places)
				if wrong == "":
					print("ok   cells of shape %d, layout %d, axis %d" % [shape, layout, axis])
				else:
					failed += 1
					printerr("FAIL cells of shape %d, layout %d, axis %d: %s" % [shape, layout, axis, wrong])
				layer.free()


# Where the rows say a cell is, and what's beside it, against what Godot says, for cells all round the middle
func _misplaced(layer: TileMapLayer, places: Dictionary) -> String:
	for y in range(-5, 6):
		for x in range(-5, 6):
			var cell := Vector2i(x, y)
			var at: Vector2 = places.middle + places.step_x * x + places.step_y * y + (places.odd_x if x & 1 else Vector2.ZERO) + (places.odd_y if y & 1 else Vector2.ZERO)
			if not at.is_equal_approx(layer.map_to_local(cell)):
				return "%s is at %s, and Godot has it at %s" % [cell, at, layer.map_to_local(cell)]
			var around := layer.get_surrounding_cells(cell)
			for i in around.size():
				if cell + places.beside[((x & 1) + (y & 1) * 2) * 16 + places.around[i]] != around[i]:
					return "beside %s is %s, and not %s" % [cell, around[i], cell + places.beside[((x & 1) + (y & 1) * 2) * 16 + places.around[i]]]
			for neighbor: int in places.around:
				if cell + places.beside[((x & 1) + (y & 1) * 2) * 16 + neighbor] != layer.get_neighbor_cell(cell, neighbor):
					return "neighbor %d of %s" % [neighbor, cell]
	return ""


# A layer that's scaled or mirrored, whose body is not
func _turned() -> void:
	var set := _tiles_of([[FULL]])
	var ground := _layer("Ground", set, {Vector2i(0, 0): 0})
	ground.scale = Vector2(2, -1)
	ground.rotation = PI / 2
	var s := _script(DIGS)
	_case("a layer that's scaled and turned", _lower(_root([_node(Node2D.new(), "Digger", s, [ground])], true), [s]), [
		"angle = 1.5707964", "Tiles.TileSource { layer = 0, turn = float4(2.0, 0.0, 0.0, -1.0) }", "turn = float4(2.0, 0.0, 0.0, -1.0) }, GodotSource"])


# One under a body that moves goes with it
func _carried() -> void:
	var set := _tiles_of([[FULL]])
	var s := _script("extends SimulatedAnimatableBody2D" + TICKS + "\tposition.x += 1.0\n\t$Hull.erase_cell(Vector2i.ZERO)\n")
	var hull := _layer("Hull", set, {Vector2i(0, 0): 0})
	hull.position = Vector2(0, -64)
	_case("a layer under a body that moves", _lower(_root([_node(AnimatableBody2D.new(), "Ship", s, [_shape2d("Shape", CircleShape2D.new()), hull])], true), [s]), ["Tiles.TileColliders", "Tiles.Tilemap"])


# A simulated node with this scene, and its script, which makes it
func _maker(cls: String, made: Node) -> Array:
	for c: Node in made.get_children():
		c.owner = made
	var packed := PackedScene.new()
	packed.pack(made)
	var path := "res://tests/case_tiles%d.tscn" % cases
	ResourceSaver.save(packed, path)
	made.free()
	var s := _script("extends SimulatedIdentity2D\n\n@export var scene: PackedScene\n")
	var maker := _node(Node2D.new(), "Maker", s, [])
	maker.set("scene", load(path))
	s.text += TICKS + "\tvar one := scene.instantiate() as %s\n\tone.position = Vector2.UP\n\tget_parent().add_child(one)\n" % cls
	return [maker, s]


# ...and in a scene code makes: its root's, and one under its root
func _made() -> void:
	var set := _tiles_of([[FULL]])
	var room := _script("class_name CaseRoom\nextends SimulatedIdentity2D" + TICKS + "\t$Ground.erase_cell(Vector2i.ZERO)\n")
	var maker := _maker("CaseRoom", _node(Node2D.new(), "CaseRoom", room, [_layer("Ground", set, {Vector2i(0, 0): 0})]))
	_case("a layer of a scene that code makes", _lower(_root([maker[0]], true), [room, maker[1]]), ["Tiles.TileColliders { all = [", "Tiles.Tilemap { layout"])
	var bare := _tiles_of([[]])
	var chunk := _script("class_name CaseChunk\nextends SimulatedIdentity2D\n\nvar age := 0" + TICKS + "\tage += 1\n")
	for asks: String in ["..", "Lost"]:
		var part := _script("extends SimulatedIdentity2D" + TICKS + "\t$\"%s\".erase_cell(Vector2i.ZERO)\n" % asks)
		maker = _maker("CaseChunk", _node(_layer("CaseChunk", bare, {Vector2i(0, 0): 0}), "CaseChunk", chunk, [_node(Node2D.new(), "Part", part, [])]))
		_case("...one that is its root, by its path" if asks == ".." else "...which a path to none names", _lower(_root([maker[0]], true), [chunk, part, maker[1]]),
			["Tiles.Tilemap { layout"] if asks == ".." else [], [] if asks == ".." else [" from Part. The scene has one at its root. Name one by its path from there."])


# Cells whose tile was deleted from the TileSet
func _lost() -> void:
	var set := _tiles_of([[FULL], []])
	var ground := _layer("Ground", set, {Vector2i(0, 0): 0, Vector2i(1, 0): 1})
	(set.get_source(0) as TileSetAtlasSource).remove_tile(Vector2i(1, 0))
	var s := _script(DIGS)
	_case("a cell with a tile its TileSet lost", _lower(_root([_node(Node2D.new(), "Digger", s, [ground])], true), [s]), [], ["has 1 cell with a tile that its TileSet no longer has, so the match has nothing in it"])


func _with_no_set() -> void:
	sets = []
	var s := _script(DIGS)
	_case("a layer with no TileSet", _lower(_root([_node(Node2D.new(), "Digger", s, [_layer("Ground", null, {})])], true), [s]), [], ["has no TileSet, so simulated code has no tiles to put in it"])


func _missing() -> void:
	var set := _tiles_of([[FULL]])
	var s := _script(DIGS)
	_case("a path that names no layer", _lower(_root([_node(Node2D.new(), "Digger", s, []), _layer("Walls", set, {})], true), [s]), [], ["names no TileMapLayer"])
