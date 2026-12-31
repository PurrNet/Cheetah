## The match's TileMapLayers on Godot's own. Each is as its scene has it but for the chunks the match changed, which say
## themselves which of their cells aren't (packages/tiles). Those get the match's tiles, by the ones the build lists and what
## it says the scenes' cells have (godot.json's `tiles` and `tilemaps`), and their own again once those are in the match. A game
## whose simulated code uses no TileMapLayer has no Tiles.Tilemap in its schema, and none of this runs.
extends RefCounted

const TYPE := "Tiles.Tilemap"
const SIDE := 16             # A chunk's cells along x and y (packages/tiles),
const CELLS := SIDE * SIDE
const WORDS := 8             # ...and its words of bits that say which of them aren't its scene's
const FLIPPED := 16          # Tiles.Looks.Flags: a cell turns its tile over by its own flags
const NONE := Vector4i(-1, -1, -1, -1)


class _Chunk:
	var hash := 0
	var stale := true                 # Its cells are to be looked at whatever its hash is
	var seen := 0                     # The pass that last found it changed
	var are := PackedInt64Array()     # What each cell was put as (_give), 0 for one that's as its scene has it
	var homes := {}                   # ...and what the others had before, by their numbers in it


class _Layer:
	var node: TileMapLayer
	var birth := 0
	var lineage := 0
	var on := false        # The match shows it now
	var hash := 0          # Its tilemap's, as it was last put
	var stale := false
	var chunks := {}       # Vector2i: _Chunk


var _runner: Node          # Without its type: the runner names this script
var _tiles: Array[Vector4i] = []   # The match's tiles by their rows: source, x and y in its atlas, alternative
var _maps := []            # What the cells of each of the scenes' maps have: [a tile's row, how it's turned over] each
var _layers := {}          # a node's instance id: _Layer
var _type := -1
var _hash_field := -1
var _hashes := PackedByteArray()   # Every map's, in the last frame that was looked at
var _again := true
var _pass := 0


func _init(runner: Node) -> void:
	_runner = runner


## A build is shown, `data` its godot.json
func next_build(data: Dictionary) -> void:
	_type = -1
	_tiles.clear()
	for tile: Array in data.get("tiles", []):
		_tiles.append(Vector4i(int(tile[0]), int(tile[1]), int(tile[2]), int(tile[3])))
	_maps = data.get("tilemaps", [])
	for layer: _Layer in _layers.values():
		_look_again(layer)


## A node stands for an entity from now on
func came(node: TileMapLayer, birth: int, lineage: int) -> void:
	for id: int in _layers.keys():
		if not is_instance_valid(_layers[id].node):
			_layers.erase(id)
	var layer: _Layer = _layers.get(node.get_instance_id())
	if layer == null:
		layer = _Layer.new()
		layer.node = node
		_layers[node.get_instance_id()] = layer
	else:   # It may have another match's tiles, or this one's from before it was hidden
		_look_again(layer)
	layer.birth = birth
	layer.lineage = lineage
	layer.on = true
	_again = true


func left(node: TileMapLayer) -> void:
	var layer: _Layer = _layers.get(node.get_instance_id())
	if layer != null:
		layer.on = false


func _look_again(layer: _Layer) -> void:
	_again = true
	layer.stale = true
	for chunk: _Chunk in layer.chunks.values():
		chunk.stale = true
		for i in CELLS:
			if chunk.are[i] != 0:
				chunk.are[i] = -1


## A frame of the match is shown: its objects are, and its events aren't told yet
func frame() -> void:
	if _layers.is_empty() or _runner.schema == null:
		return
	if _type < 0:
		_type = _runner.schema.type_named(TYPE)
		if _type < 0:
			return
		_hash_field = _runner.schema.types[_type].fields.find_custom(func(f: Dictionary) -> bool: return f.name == "hash")
	var hashes: PackedByteArray = _runner.simulation.component_bytes(_type, _hash_field)
	if not _again and hashes == _hashes:
		return
	_hashes = hashes
	_again = false
	for layer: _Layer in _layers.values():
		if not layer.on or not is_instance_valid(layer.node):
			continue
		var hash: Variant = _asked(layer, "hash")
		if hash == null:   # (asked for this frame: the next one's packet has it)
			_again = true
		elif layer.stale or hash != layer.hash:
			_give(layer)
			layer.hash = hash
			layer.stale = false


func _asked(layer: _Layer, field: String) -> Variant:
	var got: Array = _runner.simulation._shown_field(layer.birth, layer.lineage, _type, field)
	return got[0] if not got.is_empty() else null


func _give(layer: _Layer) -> void:
	var chunks: Array = _asked(layer, "chunks")
	var cells: PackedInt32Array = _asked(layer, "cells")
	var differs: PackedInt32Array = _asked(layer, "differs")
	var kinds: Array = _asked(layer, "kinds")
	var map := int(_asked(layer, "baked"))
	var baked: Array = _maps[map - 1] if map > 0 and map <= _maps.size() else []
	_pass += 1
	for c in chunks.size():
		var at := Vector2i(chunks[c].at.x, chunks[c].at.y)
		var chunk: _Chunk = layer.chunks.get(at)
		if chunk == null:
			chunk = _Chunk.new()
			chunk.are.resize(CELLS)
			layer.chunks[at] = chunk
		chunk.seen = _pass
		if not chunk.stale and chunk.hash == chunks[c].hash:
			continue
		chunk.hash = chunks[c].hash
		chunk.stale = false
		for i in CELLS:
			var number := cells[c * CELLS + i]
			var put := 0   # As its scene has it, or as the match does: another number for each thing it can have
			if differs[c * WORDS + (i >> 5)] >> (i & 31) & 1:
				put = number + 1 if number <= baked.size() else int(kinds[number - baked.size() - 1].hash)
			if chunk.are[i] != put:
				_put(layer.node, at, chunk, i, put, NONE if number == 0 else _tile(int(baked[number - 1][0]), int(baked[number - 1][1])) if number <= baked.size()
					else _of_kind(kinds[number - baked.size() - 1]))
	for at: Vector2i in layer.chunks.keys():
		var chunk: _Chunk = layer.chunks[at]
		if chunk.seen == _pass:
			continue
		for i in CELLS:
			if chunk.are[i] != 0:
				_put(layer.node, at, chunk, i, 0, NONE)
		layer.chunks.erase(at)


func _of_kind(kind: Dictionary) -> Vector4i:
	return _tile(int(kind.tile), int(kind.flags) if int(kind.own) & FLIPPED else 0)


func _tile(row: int, flips: int) -> Vector4i:
	if row <= 0 or row > _tiles.size():
		return NONE
	var tile := _tiles[row - 1]
	return Vector4i(tile.x, tile.y, tile.z, tile.w | flips)


# A cell is to have `tile`, or where `put` is 0, what it had at home
func _put(node: TileMapLayer, at: Vector2i, chunk: _Chunk, i: int, put: int, tile: Vector4i) -> void:
	@warning_ignore("integer_division")
	var cell := at * SIDE + Vector2i(i % SIDE, i / SIDE)
	if chunk.are[i] == 0:
		var atlas := node.get_cell_atlas_coords(cell)
		chunk.homes[i] = Vector4i(node.get_cell_source_id(cell), atlas.x, atlas.y, node.get_cell_alternative_tile(cell))
	if put == 0:
		tile = chunk.homes[i]
		chunk.homes.erase(i)
	chunk.are[i] = put
	node.set_cell(cell, tile.x, Vector2i(tile.y, tile.z), tile.w)
