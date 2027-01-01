## The TileMapLayers of a match whose code reads or changes their tiles, for a GDScript game's build and a C# one's: their
## cells, which tiles their TileSets have and what those collide as, as rows of packages/tiles and packages/godot
## (tiles.purr). In such a game every layer that collides, and each that a field of simulated code is set to, is one of the
## match's. In any other a layer is scenery, a static body whose shapes PurrBuild2D makes of its tiles.
## `lower` is a PurrLower, not named, as a cycle of names leaks the scripts at exit
@tool
class_name PurrBuildTiles
extends RefCounted

const SIDE := 16   # A chunk's cells along x and y (packages/tiles)
const FLIPS := TileSetAtlasSource.TRANSFORM_FLIP_H | TileSetAtlasSource.TRANSFORM_FLIP_V | TileSetAtlasSource.TRANSFORM_TRANSPOSE

## In the text of a part's components, which is written before its body has a name: that name (`of`)
const ITS := "@@its@@"

## The CellNeighbors each form of tile has
const _SQUARE: Array[int] = [0, 3, 4, 7, 8, 11, 12, 15]
const _DIAMOND: Array[int] = [1, 2, 5, 6, 9, 10, 13, 14]
const _ROWS: Array[int] = [0, 2, 6, 8, 10, 14]
const _COLUMNS: Array[int] = [2, 4, 6, 10, 12, 14]

## What the match holds of a TileSet's custom data, by Variant.Type: its type in GDScript and in Purr, and what a tile with none has
const DATA := {TYPE_BOOL: ["bool", "bool", "false"], TYPE_INT: ["int", "int", "0"], TYPE_FLOAT: ["float", "float", "0.0"], TYPE_STRING: ["String", "string", "\"\""],
	TYPE_STRING_NAME: ["String", "string", "\"\""], TYPE_VECTOR2: ["Vector2", "float2", "float2(0.0, 0.0)"], TYPE_VECTOR2I: ["Vector2i", "int2", "int2(0, 0)"],
	TYPE_VECTOR3: ["Vector3", "float3", "float3(0.0, 0.0, 0.0)"], TYPE_VECTOR3I: ["Vector3i", "int3", "int3(0, 0, 0)"], TYPE_COLOR: ["Color", "Color", "Color(0.0, 0.0, 0.0, 1.0)"]}

var used := false       # Simulated code uses a TileMapLayer
var colliding := false  # One of the scenes' has a tile to collide with, or may have
var asked := {}       # What it asks of a tile's TileData: {the function that says it: {how, what (_data), type (Purr's)}}
var problems := []    # What's wrong with the layers and their TileSets: {file, line, col, severity, code, message}
var tiles := []       # The match's tiles by their rows: [source, x and y in its atlas, alternative]
var maps := []        # The scenes' maps by theirs: what their cells have, [the tile's row, how it's turned over] each

var _sets := {}       # A TileSet: what the match has of it (_set_of)
var _named := {}      # The text of a row: its name
var _rows := PackedStringArray()


# ---------------------------------------------------------------------------
# What a scene has

## A layer as its scene has it, `local` from it to its body's frame
static func describe(layer: TileMapLayer, local: Transform2D) -> Dictionary:
	var set := layer.tile_set
	return {"set": set, "unique": layer.unique_name_in_owner, "cells": layer.tile_map_data, "local": local, "enabled": layer.enabled, "collision_enabled": layer.collision_enabled,
		"collides": set != null and collides(set), "places": _places(layer) if set != null else {}}


## Whether a tile of a TileSet collides with anything
static func collides(set: TileSet) -> bool:
	for l in set.get_physics_layers_count():
		for its: Dictionary in _tiles_of(set):
			if its.data != null and its.data.get_collision_polygons_count(l) > 0:
				return true
	return false


# Where a layer's cells are, and which is beside which, by the first four of them: that of an even x and y, of an odd x, of an
# odd y, and of both
static func _places(layer: TileMapLayer) -> Dictionary:
	var set := layer.tile_set
	var square := set.tile_shape == TileSet.TILE_SHAPE_SQUARE
	var isometric := set.tile_shape == TileSet.TILE_SHAPE_ISOMETRIC
	var across := set.tile_offset_axis == TileSet.TILE_OFFSET_AXIS_HORIZONTAL
	var valid := _SQUARE if square else _DIAMOND if isometric else _ROWS if across else _COLUMNS
	var beside := []
	for cell: Vector2i in [Vector2i(0, 0), Vector2i(1, 0), Vector2i(0, 1), Vector2i(1, 1)]:
		for neighbor in 16:
			beside.append(layer.get_neighbor_cell(cell, neighbor) - cell if neighbor in valid else Vector2i.ZERO)
	var around := []
	for cell in layer.get_surrounding_cells(Vector2i.ZERO):
		for neighbor in valid:
			if beside[neighbor] == cell:
				around.append(neighbor)
				break
	var first := layer.map_to_local(Vector2i.ZERO)
	var step_x := (layer.map_to_local(Vector2i(2, 0)) - first) / 2.0
	var step_y := (layer.map_to_local(Vector2i(0, 2)) - first) / 2.0
	return {"beside": beside, "around": around, "middle": first, "step_x": step_x, "step_y": step_y, "square": square,
		"odd_x": layer.map_to_local(Vector2i(1, 0)) - first - step_x, "odd_y": layer.map_to_local(Vector2i(0, 1)) - first - step_y,
		"outline": _outline(square, isometric, set.tile_shape == TileSet.TILE_SHAPE_HEXAGON, across, Vector2(set.tile_size))}


# A whole cell about its middle, as Godot has it (TileSet::get_tile_shape_polygon, which it gives no script)
static func _outline(square: bool, isometric: bool, hexagon: bool, across: bool, size: Vector2) -> PackedVector2Array:
	var points: Array[Vector2] = []
	if square:
		points = [Vector2(-0.5, -0.5), Vector2(0.5, -0.5), Vector2(0.5, 0.5), Vector2(-0.5, 0.5)]
	elif isometric:
		points = [Vector2(0, -0.5), Vector2(0.5, 0), Vector2(0, 0.5), Vector2(-0.5, 0)]
	else:
		var o := 0.25 if hexagon else 0.0
		points = [Vector2(0, -0.5), Vector2(0.5, o - 0.5), Vector2(0.5, 0.5 - o), Vector2(0, 0.5), Vector2(-0.5, 0.5 - o), Vector2(-0.5, o - 0.5)]
		if not across:
			points.assign(points.map(func(p: Vector2) -> Vector2: return Vector2(p.y, p.x)))
			points.reverse()
	return PackedVector2Array(points.map(func(p: Vector2) -> Vector2: return p * size))


## Makes a scene's nodes what the match has of their layers, before any of it is written: the match's own in a game whose code
## uses one, and scenery in any other. `file`: the scene's, and `root` what they're under where it isn't one of them
func settle(nodes: Array, file: String, root := {}) -> void:
	leave_out(nodes)
	take(nodes, file, root)


## Leaves out of a scene's nodes the layers that aren't there in such a game
func leave_out(nodes: Array) -> void:
	for n: Dictionary in nodes.duplicate():
		if n.has("only") and not used:
			nodes.erase(n)   # (one that has nothing to collide with)


## ...and makes those that are there the match's own
func take(nodes: Array, file: String, root := {}) -> void:
	for n: Dictionary in [root] + nodes:
		_take(n, file)


# A layer is the match's from here on
func _take(n: Dictionary, file: String) -> void:
	if not used or not n.has("tilemap") or n.tilemap.has("on"):
		return
	var its: Dictionary = n.tilemap
	if its.set == null:
		_say(file, "error", PurrLowerTiles.CODE, "%s has no TileSet, so simulated code has no tiles to put in it. Give it one in the Inspector." % ("The root" if n.path == "." else n.path))
		return
	its["on"] = true
	var set := _set_of(its.set, its.places, file)
	if n.get("body", {}).is_empty():
		return
	n.body.shapes = []
	n.body.merge({"layer": set.groups[0].layer, "mask": set.groups[0].mask} if not set.groups.is_empty() else {}, true)


## Whether a node is a layer the match has the tiles of
static func has(n: Dictionary) -> bool:
	return n.get("tilemap", {}).has("on")


# ---------------------------------------------------------------------------
# What its entity has

## What a layer's entity has beside its body: its cells and its settings
func components(lower: RefCounted, n: Dictionary) -> Array:
	if not has(n):
		return []
	var its: Dictionary = n.tilemap
	var set: Dictionary = _sets[its.set]
	var layer := PackedStringArray()
	if not its.enabled:
		layer.append("enabled = false")
	if not its.collision_enabled:
		layer.append("collision_enabled = false")
	layer.append("tile_set = " + set.row)
	if _turned(its.local):
		layer.append("turn = " + _turn(lower, its.local))
	return ["Tiles.Tilemap { %s }" % ", ".join(PackedStringArray(["layout = " + _layout(lower, its.places)]) + _baked(its, set, n.path)), "Godot.TileMapLayer { %s }" % ", ".join(layer)]


## ...and what it collides by, a group for each physics layer of its TileSet, one for what's solid from above alone, and one for
## each Linear Velocity of its tiles: the first is its own, and each of the others a part of its body. As PurrLower._shapes
func shapes(lower: RefCounted, n: Dictionary) -> Array:
	var its: Dictionary = n.tilemap
	var out := []
	for group: Dictionary in _sets[its.set].groups:
		var from := PackedStringArray(["layer = %d" % group.number])
		if group.speed != 0:
			from.append("speed = %d" % group.speed)
		if not out.is_empty():
			from.append("map = " + ITS)
		if _turned(its.local):
			from.append("turn = " + _turn(lower, its.local))
		var pieces := PackedStringArray(["friction = " + lower._float(group.friction)])
		if group.has("bounce"):
			pieces.append("bounce = " + lower._float(group.bounce))
		if not its.enabled or not its.collision_enabled:
			pieces.append("off = true")
		var parts := ["Box2D.Pieces { %s }" % ", ".join(pieces), "Tiles.TileColliders { all = [Tiles.TileSource { %s }], join = Tiles.TileJoin.%s, margin = 2.56 }" % [
			", ".join(from), "Rows" if group.one_way else "Solid"]]
		parts.append_array(PurrBuildFloors.mixing(group, "Box2D") + PurrLowerBelt.components(group, "Box2D"))
		if group.one_way:
			parts.append("Box2D.OneWay { angle = %s, arc = 3.1 }" % lower._float(PurrBuild2D._up_of(its.local)))
		if not out.is_empty():
			parts.append(PurrLowerLayers.apart({"layer": group.layer, "mask": group.mask, "type": n.body.type}))
		out.append(parts)
	return out


## A part's components, once its body has a name
static func of(parts: Array, name: String) -> Array:
	return parts.map(func(part: String) -> String: return part.replace(ITS, name))


static func _turned(local: Transform2D) -> bool:
	return not (local.x.is_equal_approx(Vector2.RIGHT) and local.y.is_equal_approx(Vector2.DOWN))


static func _turn(lower: RefCounted, local: Transform2D) -> String:
	return "float4(%s, %s, %s, %s)" % [lower._float(local.x.x), lower._float(local.x.y), lower._float(local.y.x), lower._float(local.y.y)]


# ---------------------------------------------------------------------------
# The rows

## The match's rows of tiles, once every scene is written, and the functions that say what code asks of them
func text(lower: RefCounted) -> String:
	if not used:
		return ""
	var out := PackedStringArray(["// The tiles of the match's TileMapLayers"])
	for set: Dictionary in _sets.values():
		out.append(_set_row(set))
	out.append_array(_rows)
	for name: String in asked:
		out.append(_data(lower, name, asked[name]))
	return "\n" + "\n".join(out)


# One of its kind, by its text: the same is written once
func _row(type: String, start: String, says: String) -> String:
	var key := type + says
	if not _named.has(key):
		var count := 0
		for known: String in _named:
			count += int(known.begins_with(type))
		_named[key] = "%s.%s%d" % [type, start, count]
		_rows.append("data %s { %s }" % [_named[key].replace(type + ".", type + " "), says])
	return _named[key]


func _layout(lower: RefCounted, places: Dictionary) -> String:
	var its := PackedStringArray(["stepX = " + lower._float2(places.step_x), "stepY = " + lower._float2(places.step_y)])
	if not places.odd_y.is_zero_approx():
		its.append("oddRow = " + lower._float2(places.odd_y))
	if not places.odd_x.is_zero_approx():
		its.append("oddColumn = " + lower._float2(places.odd_x))
	var middle: Vector2 = places.middle
	its.append("outline = [%s]" % ", ".join(Array(places.outline).map(func(p: Vector2) -> String: return lower._float2(middle + p))))
	if places.square:
		its.append("lattice = true")
	its.append_array(["anchor = " + lower._float2(middle), "middle = float3(%s, %s, 0.0)" % [lower._float(middle.x), lower._float(middle.y)]])
	return _row("Tiles.Layout", "Cells", ", ".join(its))


# The tiles a TileSet has, in order of source, y and x in its atlas and alternative: {source, atlas, alternative, data (null for a
# scene's)}
static func _tiles_of(set: TileSet) -> Array:
	var out := []
	var ids := range(set.get_source_count()).map(func(i: int) -> int: return set.get_source_id(i))
	ids.sort()
	for id: int in ids:
		var source := set.get_source(id)
		if source is TileSetAtlasSource:
			var places := range(source.get_tiles_count()).map(func(i: int) -> Vector2i: return source.get_tile_id(i))
			places.sort_custom(func(a: Vector2i, b: Vector2i) -> bool: return a.y < b.y or a.y == b.y and a.x < b.x)
			for at: Vector2i in places:
				var others := range(source.get_alternative_tiles_count(at)).map(func(i: int) -> int: return source.get_alternative_tile_id(at, i))
				others.sort()
				for other: int in others:
					out.append({"source": id, "atlas": at, "alternative": other, "data": source.get_tile_data(at, other)})
		elif source is TileSetScenesCollectionSource:
			var scenes := range(source.get_scene_tiles_count()).map(func(i: int) -> int: return source.get_scene_tile_id(i))
			scenes.sort()
			for scene: int in scenes:
				out.append({"source": id, "atlas": Vector2i.ZERO, "alternative": scene, "data": null, "scene": source.get_scene_tile_scene(scene)})
	return out


# What the match has of a TileSet: {row (its name), number, tiles, at ({source, atlas, alternative: the tile's row}), groups (what its
# tiles collide as: {number, speed, layer, mask, friction, bounce, one_way, belt}), places}. The first layer that has it says how its cells lie
func _set_of(set: TileSet, places: Dictionary, file: String) -> Dictionary:
	if _sets.has(set):
		return _sets[set]
	var its := {"row": "Godot.TileSet.Set%d" % _sets.size(), "name": "Set%d" % _sets.size(), "size": set.tile_size, "tiles": [], "at": {}, "groups": [], "places": places, "set": set, "file": file}
	_sets[set] = its
	var had := {}   # The physics layers that something is in, twice that and one for what's solid from above alone: how fast its tiles carry what's on them, no speed first
	for one: Dictionary in _tiles_of(set):
		var row := PackedStringArray(["source = %d" % one.source, "atlas = int2(%d, %d)" % [one.atlas.x, one.atlas.y]])
		if one.alternative != 0:
			row.append("alternative = %d" % one.alternative)
		if one.has("scene"):
			row.append("classes = [\"PackedScene\"]")
			_scene_tile(one, set, file)
		else:
			var shape := _shape(one.data, set.get_physics_layers_count(), had)
			if shape != "":
				row.append_array(["collider = Tiles.TileCollider.Shape", "shape = " + shape])
		tiles.append([one.source, one.atlas.x, one.atlas.y, one.alternative])
		one["number"] = tiles.size()
		one["row"] = "%s_%d_%d_%d_%d" % [its.name, one.source, one.atlas.x, one.atlas.y, one.alternative]
		one["says"] = ", ".join(row)
		its.at[[one.source, one.atlas, one.alternative]] = one
		its.tiles.append(one)
	for number: int in range(set.get_physics_layers_count() * 2).filter(func(i: int) -> bool: return had.has(i)):
		var l := number >> 1
		for speed in had[number].size():
			its.groups.append({"number": number, "speed": speed, "one_way": number & 1 == 1, "layer": set.get_physics_layer_collision_layer(l), "mask": set.get_physics_layer_collision_mask(l),
				"type": "Static", "belt": {"velocity": had[number][speed], "spin": 0.0}})
			PurrBuildFloors.rubs(its.groups[-1], set.get_physics_layer_physics_material(l))
	return its


## Whether a tile of a TileSet has an Angular Velocity, which goes about a middle that Godot picks: said where the scene has it
static func spins(set: TileSet) -> bool:
	return range(set.get_physics_layers_count()).any(func(l: int) -> bool:
		return _tiles_of(set).any(func(one: Dictionary) -> bool: return one.data != null and one.data.get_constant_angular_velocity(l) != 0.0))


## A TileSet as its owner knows it
static func called(set: TileSet) -> String:
	return "the TileSet " + set.resource_path.get_file() if set.resource_path != "" and not set.resource_path.contains("::") else "the TileSet in " + set.resource_path.get_slice("::", 0).get_file() if set.resource_path != "" else "a TileSet"


func _say(file: String, severity: String, code: String, message: String) -> void:
	var it := {"file": file, "line": 0, "col": 0, "severity": severity, "code": code, "message": message, "notes": []}
	if not problems.has(it):
		problems.append(it)


# A tile that's a scene is this machine's alone, which is said where that collides
func _scene_tile(one: Dictionary, set: TileSet, file: String) -> void:
	var scene: PackedScene = one.scene
	if scene == null:
		return
	var state := scene.get_state()
	for i in state.get_node_count():
		if ClassDB.is_parent_class(state.get_node_type(i), "CollisionObject2D"):
			_say(file, "warning", "", "%s has the scene %s as a tile, and what's in it collides on no other machine: a tile that's a scene isn't part of the match. Have simulated code make the scene where the tile is: `add_child(%s.instantiate())`." % [
				called(set), scene.resource_path.get_file(), scene.resource_path.get_file().get_basename().to_snake_case()])
			return


# What a tile collides as, "" for nothing: the outline of what's solid on each physics layer, and of what's solid from above alone
func _shape(data: TileData, layers: int, had: Dictionary) -> String:
	var points := PackedStringArray()
	var rings := PackedStringArray()
	var pieces := PackedStringArray()
	for number in layers * 2:
		var polygons: Array[PackedVector2Array] = []
		for i in data.get_collision_polygons_count(number >> 1):
			var polygon := data.get_collision_polygon_points(number >> 1, i)
			if data.is_collision_polygon_one_way(number >> 1, i) == (number & 1 == 1) and polygon.size() > 2 and PurrBuild2D._area(polygon) != 0.0:
				if PurrBuild2D._area(polygon) < 0.0:
					polygon.reverse()
				polygons.append(polygon)
		if polygons.is_empty():
			continue
		var speeds: Array = had.get_or_add(number, [Vector2.ZERO])
		if not speeds.has(data.get_constant_linear_velocity(number >> 1)):
			speeds.append(data.get_constant_linear_velocity(number >> 1))
		var speed := speeds.find(data.get_constant_linear_velocity(number >> 1))
		var outlines := _joined(polygons)
		var put := func(ring: Array, into: PackedStringArray) -> PackedStringArray:
			into.append("Tiles.Ring { from = %d, count = %d, layer = %d%s }" % [points.size(), ring.size(), number, ", speed = %d" % speed if speed != 0 else ""])
			for p: Vector2 in ring:
				points.append("float2(%s, %s)" % [PurrLower._float(p.x), PurrLower._float(p.y)])
			return into
		for outline in outlines:
			rings = put.call(Array(outline), rings)
		var whole := outlines.all(func(outline: PackedVector2Array) -> bool: return PurrBuild2D._area(outline) > 0.0)
		for solid in outlines if whole else polygons:
			for piece: Dictionary in PurrBuild2D.polygon_shapes(solid, Transform2D.IDENTITY, false):
				if PurrBuild2D._area(piece.points) < 0.0:
					piece.points.reverse()
				pieces = put.call(piece.points, pieces)
	return "" if rings.is_empty() else _row("Tiles.Shape", "Shape", "points = [%s], rings = [%s], pieces = [%s]" % [", ".join(points), ", ".join(rings), ", ".join(pieces)])


# The outlines of what so many polygons cover together: counterclockwise by their numbers round what's solid, and clockwise round a
# hole in it
static func _joined(polygons: Array[PackedVector2Array]) -> Array[PackedVector2Array]:
	if polygons.size() == 1:
		return polygons
	var solid: Array[PackedVector2Array] = []
	var holes: Array[PackedVector2Array] = []
	for polygon in polygons:
		var left: Array[PackedVector2Array] = []
		for hole in holes:   # (what was one may be covered now)
			for still in Geometry2D.clip_polygons(hole, polygon):
				left.append(still)
		holes = left
		var one := polygon
		for other: PackedVector2Array in solid.duplicate():
			var both := Geometry2D.merge_polygons(other, one)
			var round := both.filter(func(p: PackedVector2Array) -> bool: return not Geometry2D.is_polygon_clockwise(p))
			if round.size() != 1:
				continue   # They don't touch
			solid.erase(other)
			one = round[0]
			holes.append_array(both.filter(func(p: PackedVector2Array) -> bool: return Geometry2D.is_polygon_clockwise(p)))
		solid.append(one)
	var out: Array[PackedVector2Array] = []
	for outline in solid + holes:
		if (PurrBuild2D._area(outline) > 0.0) != (outline in solid):
			outline.reverse()
		out.append(outline)
	return out


func _set_row(set: Dictionary) -> String:
	var out := PackedStringArray()
	for one: Dictionary in set.tiles:
		out.append("data Tiles.Tile %s { %s }" % [one.row, one.says])
	out.append("data Godot.TileSet %s\n{\n    size = int2(%d, %d), tiles = [%s],\n    beside = [%s], around = %s\n}" % [set.name, set.size.x, set.size.y,
		", ".join(set.tiles.map(func(one: Dictionary) -> String: return "Tiles.Tile." + one.row)),
		", ".join(set.places.beside.map(func(by: Vector2i) -> String: return "int2(%d, %d)" % [by.x, by.y])), str(set.places.around)])
	return "\n".join(out)


# A map's cells, as fields of its Tilemap: none where it's empty
func _baked(its: Dictionary, set: Dictionary, path: String) -> PackedStringArray:
	var raw: PackedByteArray = its.cells
	var chunks := {}   # Vector2i: its cells, numbers of `kinds`
	var kinds := {}    # [the tile's row, how it's turned over]: its number
	var least := Vector2i(1 << 30, 1 << 30)
	var most := -least
	var lost := 0
	for at in range(2, raw.size() - 11, 12):   # (TileMapLayer.tile_map_data: a version, and then 12 bytes a cell)
		var cell := Vector2i(raw.decode_s16(at), raw.decode_s16(at + 2))
		var source := raw.decode_u16(at + 4)
		var atlas := Vector2i(raw.decode_u16(at + 6), raw.decode_u16(at + 8))
		var alternative := raw.decode_u16(at + 10)
		var one: Dictionary = set.at.get([source, atlas, alternative & ~FLIPS], {})
		if one.is_empty():   # One that was moved in its TileSet, which says where to
			var now: Array = its.set.map_tile_proxy(source, atlas, alternative & ~FLIPS)
			one = set.at.get(now, {})
			if one.is_empty():
				lost += 1
				continue
		var kind := [one.number, alternative & FLIPS]
		if not kinds.has(kind):
			kinds[kind] = kinds.size() + 1
		var chunk := Vector2i(cell.x >> 4, cell.y >> 4)
		if not chunks.has(chunk):
			var none := PackedInt32Array()
			none.resize(SIDE * SIDE)
			chunks[chunk] = none
		chunks[chunk][(cell.y & 15) * SIDE + (cell.x & 15)] = kinds[kind]
		least = least.min(cell)
		most = most.max(cell + Vector2i.ONE)
	if lost > 0:
		_say(set.file, "warning", "", "%s has %d cell%s with a tile that its TileSet no longer has, so the match has nothing in %s. Paint over %s, or give the tile back to %s." % [
			path, lost, "" if lost == 1 else "s", "it" if lost == 1 else "them", "it" if lost == 1 else "them", called(its.set)])
	if chunks.is_empty():
		return []
	var order := chunks.keys()
	order.sort_custom(func(a: Vector2i, b: Vector2i) -> bool: return a.y < b.y or a.y == b.y and a.x < b.x)
	var said := PackedStringArray()
	for kind: Array in kinds:
		var row: Dictionary = _of_number(set, kind[0])
		said.append("Tiles.CellKind { tile = Tiles.Tile.%s%s }" % [row.row, _over(kind[1])])
	var cells := PackedStringArray()
	for chunk: Vector2i in order:
		cells.append(",".join(Array(chunks[chunk])))
	maps.append(kinds.keys())
	_rows.append("data Tiles.Cells Map%d // %s\n{\n    chunks = [%s],\n    kinds = [%s],\n    cells = [%s]\n}" % [maps.size(), path,
		", ".join(order.map(func(c: Vector2i) -> String: return "int3(%d, %d, 0)" % [c.x, c.y])), ", ".join(said), ",\n        ".join(cells)])
	return PackedStringArray(["baked = Tiles.Cells.Map%d" % maps.size(), "least = int3(%d, %d, 0)" % [least.x, least.y], "most = int3(%d, %d, 1)" % [most.x, most.y]])


static func _of_number(set: Dictionary, number: int) -> Dictionary:
	return set.tiles[number - set.tiles[0].number]


# How a cell turns its tile over, as packages/godot has it (Turned)
static func _over(flips: int) -> String:
	if flips == 0:
		return ""
	var turn := [0, 1, 1, 0] if flips & TileSetAtlasSource.TRANSFORM_TRANSPOSE else [1, 0, 0, 1]
	if flips & TileSetAtlasSource.TRANSFORM_FLIP_H:
		turn = [-turn[0], turn[1], -turn[2], turn[3]]
	if flips & TileSetAtlasSource.TRANSFORM_FLIP_V:
		turn = [turn[0], -turn[1], turn[2], -turn[3]]
	return ", own = int(Tiles.Looks.Turn) | int(Tiles.Looks.Flags), turn = float4(%d, %d, %d, %d), flags = %d" % (turn + [flips])


# ---------------------------------------------------------------------------
# What code asks of a tile's TileData

## The function that says it of a tile, which C#'s lowering names alike (Lowerer.Godot.Tiles.cs): `how` it's asked ("data" for the
## custom data layer named `what` and "layer" for the one of that number, "has" for whether there's one, "own" for one of `OWN`, and
## "polygons" for how many it has on the physics layer of that number), and Purr's type for it
static func function(how: String, what: String, type: String) -> String:
	var name := how + "_"
	for c in what:
		name += c if c.is_valid_ascii_identifier() or c.is_valid_int() else "_%x_" % c.unicode_at(0)
	return "GodotTile_%s_%s" % [name, type]


## What a TileData has of its own that code may ask: Purr's type
const OWN := {"terrain": "int", "terrain_set": "int", "probability": "float"}


## The layer of custom data by its name or its number, of so many TileSets: {type (Variant.Type), where}, or {said} where none has it,
## or they don't agree
static func data_layer(sets: Array, name: Variant) -> Dictionary:
	var found := {}
	var names := {}
	for set: TileSet in sets:
		for i in set.get_custom_data_layers_count():
			names[set.get_custom_data_layer_name(i)] = true
			if (i if name is int else set.get_custom_data_layer_name(i)) != name:
				continue
			var type := set.get_custom_data_layer_type(i)
			if found.has("type") and found.type != type:
				return {"said": "Custom data layer `%s` of %s is %s, and that of %s is %s. Give them the same type%s." % [
					name, found.where, PurrLowerLists._a(type_string(found.type)), called(set), PurrLowerLists._a(type_string(type)), ", or ask by name" if name is int else ", or other names"]}
			found = {"type": type, "where": called(set)}
	if found.is_empty():
		return {"said": "No TileSet of the game's has a custom data layer %s`%s`. %s" % ["" if name is int else "named ", name,
			"Add one under Custom Data Layers in a TileSet's Inspector, and paint the tiles with it in the TileSet panel." if names.is_empty() else "They have `%s`." % "`, `".join(PackedStringArray(names.keys()))]}
	if not DATA.has(found.type):
		return {"said": "The custom data layer `%s` of %s is %s, which simulated code can't read. Make it a bool, an int, a float, a String, a vector or a Color%s." % [
			name, found.where, "of no type" if found.type == TYPE_NIL else PurrLowerLists._a(type_string(found.type)),
			", such as a number that a `match` in your code picks the scene or the resource by" if found.type in [TYPE_OBJECT, TYPE_NIL] else ""]}
	return found


# A function that says something of a tile, and what it says of each. `ask`: as in `asked`
func _data(lower: RefCounted, name: String, ask: Dictionary) -> String:
	var none := "0"
	for its: Array in DATA.values():
		if its[1] == ask.type:
			none = its[2]
	var says := PackedStringArray([none])
	for set: Dictionary in _sets.values():
		var i: int = set.set.get_custom_data_layer_by_name(ask.what) if ask.how in ["data", "has"] else int(ask.what)
		var there: bool = i >= 0 and i < (set.set.get_physics_layers_count() if ask.how == "polygons" else set.set.get_custom_data_layers_count())
		for one: Dictionary in set.tiles:
			var value: Variant = null
			if one.data != null and ask.how == "own":
				value = one.data.get(ask.what)
			elif one.data != null and there:
				value = true if ask.how == "has" else one.data.get_collision_polygons_count(i) if ask.how == "polygons" else one.data.get_custom_data_by_layer_id(i)
			says.append(none if value == null else _value(lower, value, ask.type))
	var of_null := "    if (tile == default) Debug.Log(\"Error: %s of a null TileData: the cell has no tile, or one that's a scene. Check that it isn't null before you use it\");" % {
		"own": "`%s`" % ask.what, "polygons": "`get_collision_polygons_count(%s)`" % ask.what, "has": "`has_custom_data`", "layer": "`get_custom_data_by_layer_id(%s)`" % ask.what}.get(ask.how, "`get_custom_data`")
	if ask.type == "string":   # (which a constant list can't hold)
		var out := PackedStringArray(["string %s(Tiles.Tile tile)\n{" % name, of_null, "    switch (int(tile))\n    {"])
		for i in says.size():
			if says[i] != none:
				out.append("        case %d: return %s;" % [i, says[i]])
		return "\n".join(out) + "\n    }\n    return %s;\n}" % none
	return "const List<%s> %sOf = [%s];\n%s %s(Tiles.Tile tile)\n{\n%s\n    return %sOf[int(tile)];\n}" % [ask.type, name, ", ".join(says), ask.type, name, of_null, name]


## What C#'s code asks of a tile, as its lowering has it (Lowerer.Godot.Tiles.GodotTileFacts): taken in `asked`, with what's wrong
## said where it's asked. `sets`: gives the project's TileSets. A GDScript game's lowering has them at hand, and says it itself
func ask(facts: Array, sets: Callable) -> void:
	var all := []
	for its: Dictionary in facts:
		asked[its.name] = {"how": its.how, "what": its.what, "type": its.type}
		if not its.how in ["data", "layer"]:
			continue
		if all.is_empty():
			all = sets.call()
		var found := data_layer(all, int(its.what) if its.how == "layer" else its.what)
		var said: String = found.get("said", "")
		if said == "" and DATA[found.type][1] != its.type:
			said = "The custom data layer `%s` of %s is %s, and this reads it as %s. %s" % [its.what, found.where, PurrLowerLists._a(type_string(found.type)),
				PurrLowerLists._a(CSHARP[its.type][0]), "Write `%s`." % (CSHARP[DATA[found.type][1]][1] % (("data.GetCustomData(\"%s\")" if its.how == "data" else "data.GetCustomDataByLayerId(%s)") % its.what))]
		if said != "":
			problems.append({"file": "res://" + str(its.file).replace("\\", "/").trim_prefix("/"), "line": int(its.line), "col": 0, "severity": "error", "code": "PGC0207", "message": said, "notes": []})


## Purr's types as C# has them, and how it reads one of a Variant
const CSHARP := {"bool": ["bool", "(bool)%s"], "int": ["int", "(int)%s"], "float": ["float", "(float)%s"], "string": ["string", "(string)%s"], "float2": ["Vector2", "(Vector2)%s"],
	"int2": ["Vector2I", "(Vector2I)%s"], "float3": ["Vector3", "(Vector3)%s"], "int3": ["Vector3I", "(Vector3I)%s"], "Color": ["Color", "(Color)%s"]}


static func _value(lower: RefCounted, value: Variant, type: String) -> String:
	match type:
		"bool": return "true" if value else "false"
		"int": return str(int(value))
		"float": return lower._float(float(value))
		"string": return "\"%s\"" % PurrLower._escape(str(value))
		"float2": return lower._float2(value)
		"int2": return "int2(%d, %d)" % [value.x, value.y]
		"float3": return lower._float3(value)
		"int3": return "int3(%d, %d, %d)" % [value.x, value.y, value.z]
	return "Color(%s, %s, %s, %s)" % [lower._float(value.r), lower._float(value.g), lower._float(value.b), lower._float(value.a)]
