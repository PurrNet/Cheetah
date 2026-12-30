## A TileMapLayer that simulated code reads and changes: `@onready var ground: TileMapLayer = $Ground`, an exported field, a
## list of them, `$Ground.set_cell(...)` where it's used, or what a body met (`body as TileMapLayer`). Each is an entity of the
## match with a Godot.TileMapLayer and its cells (packages/godot/tiles.purr), and a tile's TileData is that tile, or none.
## PurrLowerCtx asks here of what a line reads, sets or calls of one; `ctx` is one and `lower` its PurrLower, neither named, as a
## cycle of names leaks the scripts at exit
@tool
class_name PurrLowerTiles
extends RefCounted

const LAYER := "TileMapLayer"
const DATA := "TileData"
const SET := "TileSet"
const TYPES: Array[String] = [LAYER, DATA, SET]
const CODE := "PGD0207"

## What code calls of a layer: what each takes (`=` before one that may be left out), the type it gives and the Purr, {s} the
## layer and {0} on its values; those left out are `REST`'s. What changes it gives "void"
const CALLS := {
	"set_cell": [["Vector2i", "=int", "=Vector2i", "=int"], "void", "Godot.SetCell(world, {s}, {0}, {1}, {2}, {3})"],
	"erase_cell": [["Vector2i"], "void", "Godot.EraseCell(world, {s}, {0})"],
	"clear": [[], "void", "Godot.ClearCells(world, {s})"],
	"get_cell_source_id": [["Vector2i"], "int", "Godot.CellSource(world, {s}, {0})"],
	"get_cell_atlas_coords": [["Vector2i"], "Vector2i", "Godot.CellAtlas(world, {s}, {0})"],
	"get_cell_alternative_tile": [["Vector2i"], "int", "Godot.CellAlternative(world, {s}, {0})"],
	"get_cell_tile_data": [["Vector2i"], DATA, "Godot.CellTile(world, {s}, {0})"],
	"is_cell_flipped_h": [["Vector2i"], "bool", "Godot.CellHas(world, {s}, {0}, Godot.FLIP_H)"],
	"is_cell_flipped_v": [["Vector2i"], "bool", "Godot.CellHas(world, {s}, {0}, Godot.FLIP_V)"],
	"is_cell_transposed": [["Vector2i"], "bool", "Godot.CellHas(world, {s}, {0}, Godot.TRANSPOSE)"],
	"get_used_cells": [[], "Array[Vector2i]", "Godot.UsedCells(world, {s})"],
	"get_used_cells_by_id": [["=int", "=Vector2i", "=int"], "Array[Vector2i]", "Godot.UsedCells(world, {s}, {0}, {1}, {2})"],
	"get_used_rect": [[], "Rect2i", "Godot.UsedRect(world, {s})"],
	"map_to_local": [["Vector2i"], "Vector2", "Godot.MapToLocal(world, {s}, {0})"],
	"local_to_map": [["Vector2"], "Vector2i", "Godot.LocalToMap(world, {s}, {0})"],
	"get_neighbor_cell": [["Vector2i", "int"], "Vector2i", "Godot.NeighborCell(world, {s}, {0}, {1})"],
	"get_surrounding_cells": [["Vector2i"], "Array[Vector2i]", "Godot.SurroundingCells(world, {s}, {0})"]}
const REST := {"set_cell": ["", "-1", "int2(-1, -1)", "0"], "get_used_cells_by_id": ["-1", "int2(-1, -1)", "-1"]}

## The arguments Godot asks its editor's own questions by, which code leaves out
const _ANYWAY := {"get_cell_source_id": "bool", "get_cell_atlas_coords": "bool", "get_cell_alternative_tile": "bool"}

const SETTINGS: Array[String] = ["enabled", "collision_enabled"]

## What asks by a RID, which the match has none of
const BY_RID: Array[String] = ["get_coords_for_body_rid", "has_body_rid"]

## How it looks, which any node of the screen has
const LOOKS: Array[String] = ["visible", "modulate", "self_modulate", "z_index", "material", "hide", "show", "set_visible", "set_modulate"]


static func is_one(type: String) -> bool:
	return type == "Entity:" + LAYER


## Whether a field's type holds one, or several
static func holds(type: String) -> bool:
	return type.trim_prefix("Array[").trim_suffix("]") == LAYER


## Whether a script may use one, by its text: what a layer that starts with no tiles is to collide by is made only then
static func may_use(text: String) -> bool:
	return text.contains(LAYER) or RegEx.create_from_string("\\.\\s*(set_cell|erase_cell|set_cells_terrain_\\w+)\\s*\\(").search(text) != null


static func _uses(ctx: RefCounted, how := 1) -> void:
	ctx.needs.world = maxi(ctx.needs.world, how)
	uses(ctx.lower)


## Code has the match's own of these: every layer of its scenes that collides is one
static func uses(lower: RefCounted) -> void:
	lower.tiles.used = true
	lower.physics = lower.physics or lower.tiles.colliding


# Whether Godot's class has a member of its own by a name, a property or a method
static func _has(type: String, name: String) -> bool:
	return ClassDB.class_has_method(type, name, true) or ClassDB.class_get_property_list(type, true).any(func(p: Dictionary) -> bool: return p.name == name)


## A member read: `o` what it's of, as [text, type]. [] for one that any node has, and for another node's
static func read(ctx: RefCounted, e: Dictionary, o: Array, name: String, target := false) -> Array:
	if o[1] == SET:
		if name == "tile_size":
			_uses(ctx)
			return ["Godot.TileSizeOf(world, %s)" % o[0], "Vector2i"]
		return _of_set(ctx, e, name)
	if o[1] == DATA:
		if PurrBuildTiles.OWN.has(name):
			if target:
				return _painted(ctx, e, name)
			return _asked(ctx, e, o[0], "own", name, PurrBuildTiles.OWN[name])
		return _of_data(ctx, e, name)
	if not is_one(o[1]):
		return []
	if name in SETTINGS:
		_uses(ctx)
		return ["Godot.LayerOf(world, %s).%s" % [o[0], name], "bool"]
	if name == "tile_set":
		return [o[0], SET]
	return _refused(ctx, e, name, false) if _has(LAYER, name) or name in LOOKS else []


## `TileSet.CELL_NEIGHBOR_RIGHT_SIDE` and `TileSetAtlasSource.TRANSFORM_FLIP_H`: [] for any other name
static func constant(type: String, name: String) -> Array:
	return [str(ClassDB.class_get_integer_constant(type, name)), "int"] if type in [SET, "TileSetAtlasSource"] and ClassDB.class_has_integer_constant(type, name) else []


static func _of_set(ctx: RefCounted, e: Dictionary, name: String) -> Array:
	ctx.err(e, CODE, "`%s` of a TileSet isn't part of the match, which has each TileSet as the project does. Simulated code can read its `tile_size`, and what a tile has in it by the cell it's in: `ground.get_cell_tile_data(cell).get_custom_data(\"name\")`." % name)
	return ["", ""]


static func _painted(ctx: RefCounted, e: Dictionary, name: String) -> Array:
	ctx.err(e, CODE, "`%s` is what the TileSet says of this tile wherever it is, so simulated code only reads it. To change one cell, give it another tile, or an alternative of this one: `ground.set_cell(cell, source_id, atlas_coords, alternative)`." % name)
	return ["", ""]


static func _of_data(ctx: RefCounted, e: Dictionary, name: String) -> Array:
	if name.trim_suffix("()").begins_with("set_") or name.trim_suffix("()") in ["add_collision_polygon", "remove_collision_polygon"]:
		return _painted(ctx, e, name)
	ctx.err(e, CODE, "`%s` of a TileData isn't part of the match, which has what a tile collides as and what the game made of it. Simulated code can read its `get_custom_data(\"name\")`, `has_custom_data(\"name\")`, `get_collision_polygons_count(layer)`, `terrain`, `terrain_set` and `probability`." % name)
	return ["", ""]


static func _refused(ctx: RefCounted, e: Dictionary, name: String, called: bool) -> Array:
	var said := "`%s%s` of a TileMapLayer isn't part of the match." % [name, "()" if called else ""]
	if name in BY_RID:
		said += " The match has no RIDs. Ask for the cell by a place a little inside what was hit: `ground.local_to_map(ground.to_local(point - normal))`."
	elif name.begins_with("set_cells_terrain"):
		said += " It doesn't pick tiles by their terrain. Give each cell its tile, those beside it too: `ground.set_cell(cell, source_id, atlas_coords)`."
	elif name in ["get_pattern", "set_pattern"]:
		said += " Keep the cells in an array of your own and `set_cell` each."
	elif name in ["update_internals", "notify_runtime_tile_data_update"]:
		said += " It has the cells as they are at once, so leave this out."
	elif name in ["set_tile_set", "tile_set"]:
		said += " A layer keeps the TileSet its scene gives it. Put what tiles it's to have in one TileSet, or use a layer for each."
	elif name in LOOKS:
		said += " It's how the layer looks on each machine: set it in `_process`, from what simulated code keeps in a field. For a layer that's out of play, set its `enabled` here."
	else:
		said += " Simulated code can call `%s` and `%s`, and set its `%s`." % ["`, `".join(PackedStringArray(CALLS.keys().slice(0, -1))), CALLS.keys()[-1], "` and `".join(PackedStringArray(SETTINGS))]
	ctx.err(e, CODE, said)
	return ["", ""]


## Whether a call asks a layer by a RID: what it's given isn't in the match either, so this is said and nothing of that
static func by_rid(ctx: RefCounted, e: Dictionary) -> bool:
	if e.callee.k != "attr" or not e.callee.name in BY_RID or _type(ctx, e.callee.obj) != "Entity:" + LAYER:
		return false
	_refused(ctx, e, e.callee.name, true)
	return true


## A method called on a layer or on a tile's data, `args` what it's given: [] for another node's, and for one any node has
static func call_on(ctx: RefCounted, e: Dictionary, o: Array, name: String, args: Array) -> Array:
	if o[1] == SET:
		return _of_set(ctx, e, name + "()")
	if o[1] == DATA:
		return _data_call(ctx, e, o[0], name, args)
	if not is_one(o[1]):
		return []
	var member := name.trim_prefix("set_").trim_prefix("is_")
	if member in SETTINGS and name != member:
		if name.begins_with("is_") and args.is_empty():
			return read(ctx, e, o, member)
		if args.size() != 1 or args[0][1] != "bool":
			ctx.err(e, CODE, "`%s()` takes %s." % [name, "no arguments" if name.begins_with("is_") else "a bool"])
			return ["", ""]
		_uses(ctx, 2)
		return [ctx._edited("Godot.TileMapLayer", o[0], "edited.%s = %%s;" % member, [args[0][0]]).trim_suffix(";"), "void"]
	if not CALLS.has(name):
		return _refused(ctx, e, name, true) if _has(LAYER, name) or name in LOOKS else []
	var takes: Array = CALLS[name][0]
	if _ANYWAY.has(name) and args.size() == 2:
		if e.args[1].k == "bool" and not e.args[1].value:
			args = args.slice(0, 1)
		else:
			ctx.err(e.args[1], CODE, "`%s()` in the match takes the cell alone: the match has each cell with the tile it shows." % name)
			return ["", ""]
	var least := takes.filter(func(t: String) -> bool: return not t.begins_with("=")).size()
	if args.size() < least or args.size() > takes.size():
		ctx.err(e, CODE, "`%s()` takes %s. This gives it %d." % [name, "no arguments" if takes.is_empty() else "%d argument%s" % [least, "" if least == 1 else "s"] if least == takes.size() else "%d to %d arguments" % [least, takes.size()], args.size()])
		return ["", ""]
	var given := {"s": o[0]}
	for i in takes.size():
		if i >= args.size():
			given[str(i)] = REST[name][i]
			continue
		var want: String = takes[i].trim_prefix("=")
		var text := _as(ctx, args[i], want)
		if text == "":
			ctx.err(e.args[i], CODE, _mistaken(ctx, e, name, want, args[i][1]))
			return ["", ""]
		given[str(i)] = text
	_uses(ctx, 2 if CALLS[name][1] == "void" else 1)
	return [CALLS[name][2].format(given), CALLS[name][1]]


# What's given for a value of the type wanted, "" where it isn't one: as Godot takes it
static func _as(ctx: RefCounted, given: Array, want: String) -> String:
	if given[1] == want:
		return given[0]
	if given[1].trim_suffix("i") == "Vector2" and want.trim_suffix("i") == "Vector2":
		return "%s(%s)" % ["int2" if want == "Vector2i" else "float2", given[0]]
	if want == "Array[Vector2i]" and given[1] == "EmptyArray":
		return "[]"
	if want == "int" and (given[1] == "float" or given[1].begins_with("Enum:")):
		return ctx._kept_as(given, "int") if given[1] == "float" else "int(%s)" % given[0]
	return ""


# What's said of a value of another type: a place in the world where a cell goes is the likeliest
static func _mistaken(ctx: RefCounted, e: Dictionary, name: String, want: String, type: String) -> String:
	var its: String = ctx._gd_src(e.callee.obj) if e.callee.k == "attr" else "ground"
	return "`%s()` takes %s here. This is %s.%s" % [name, PurrLowerLists._a(want), PurrLowerLists._a(type),
		" The cell at a place in the world is `%s.local_to_map(%s.to_local(place))`." % [its, its] if want == "Vector2i" and type in ["Vector3", "Entity"] else ""]


static func _data_call(ctx: RefCounted, e: Dictionary, tile: String, name: String, args: Array) -> Array:
	if name.trim_prefix("get_") in PurrBuildTiles.OWN and args.is_empty():
		return _asked(ctx, e, tile, "own", name.trim_prefix("get_"), PurrBuildTiles.OWN[name.trim_prefix("get_")])
	if not name in ["get_custom_data", "has_custom_data", "get_custom_data_by_layer_id", "get_collision_polygons_count"]:
		return _of_data(ctx, e, name + "()")
	var named := name.ends_with("custom_data")
	var which: Variant = null
	if e.args.size() == 1:
		which = (e.args[0].text if e.args[0].k == "str" else null) if named else ctx._const_int(e.args[0])
	if which == null or not named and which < 0:
		ctx.err(e, CODE, "`%s()` takes %s, written there: `%s`." % [name, "the name of a custom data layer" if named else "a layer's number", "data.%s(%s)" % [name, "\"hardness\"" if named else "0"]])
		return ["", ""]
	if name == "has_custom_data":
		return _asked(ctx, e, tile, "has", which, "bool")
	if name == "get_collision_polygons_count":
		return _asked(ctx, e, tile, "polygons", str(which), "int")
	var found := PurrBuildTiles.data_layer(ctx.lower.tile_sets_finder.call() if ctx.lower.tile_sets_finder.is_valid() else [], which)
	if found.has("said"):
		ctx.err(e, CODE, found.said)
		return ["", ""]
	return _asked(ctx, e, tile, "data" if named else "layer", str(which), PurrBuildTiles.DATA[found.type][0])


# What the TileSets say of a tile, which the build writes a function for
static func _asked(ctx: RefCounted, _e: Dictionary, tile: String, how: String, what: String, type: String) -> Array:
	uses(ctx.lower)
	var name := PurrBuildTiles.function(how, what, ctx.lower.purr_of_ctx(type))
	ctx.lower.tiles.asked[name] = {"how": how, "what": what, "type": ctx.lower.purr_of_ctx(type)}
	return ["%s(%s)" % [name, tile], type]


## `ground.enabled = not hidden`: its line goes in `out`. False, with nothing said, for any other assignment
static func assign(ctx: RefCounted, s: Dictionary, pad: String, out: Array) -> bool:
	var t: Dictionary = s.target
	if t.k != "attr":
		return false
	var type := _type(ctx, t.obj)
	if type == DATA:
		_painted(ctx, t, t.name) if PurrBuildTiles.OWN.has(t.name) else _of_data(ctx, t, t.name)
		return true
	if type != "Entity:" + LAYER or not _has(LAYER, t.name) and not t.name in LOOKS:
		return false
	if not t.name in SETTINGS:
		_refused(ctx, t, t.name, false)
		return true
	var o: Array = ctx.expr(t.obj)
	var v: Array = ctx.expr(s.value)
	if o[0] == "" or v[0] == "":
		return true
	if v[1] != "bool" or s.op != "=":
		ctx.err(s.value, CODE, "`%s` is a bool. Set all of it: `%s = ...`." % [t.name, ctx._gd_src(t)])
		return true
	_uses(ctx, 2)
	out.append({"text": pad + ctx._edited("Godot.TileMapLayer", o[0], "edited.%s = %%s;" % t.name, [v[0]]), "line": s.line})
	return true


# The type of what's named, asked before anything is written of it
static func _type(ctx: RefCounted, e: Dictionary) -> String:
	while e.k == "paren":
		e = e.e
	if e.k == "binary" and e.op == "as":
		return "Entity:" + LAYER if e.r.k == "name" and e.r.id == LAYER else ""
	if e.k == "index":
		var of := PurrLowerVehicle._type_of(ctx, e.obj)
		return of.trim_prefix("Array[").trim_suffix("]") if of.begins_with("Array[") else ""
	return PurrLowerVehicle._type_of(ctx, e)


## `ground.to_global(ground.map_to_local(cell))`, where a layer's scale counts: `at` and `angle` are its own in the world
static func framed(ctx: RefCounted, name: String, layer: String, place: String, at: String, angle: String) -> Array:
	_uses(ctx)
	return ["Godot.%s(world, %s, %s, %s, %s)" % ["OutOfLayer" if name == "to_global" else "IntoLayer", layer, place, at, angle], "Vector2"]
