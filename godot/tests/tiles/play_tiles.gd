## Plays the rig of TileMapLayers (rig2d.tscn, the main scene of purr_godot_tiles2d's copy of the demo) and holds each round of
## changes the match makes (digger2d.gd) to Godot: the TileMapLayer has the cells the match does, and Godot's own physics finds the
## same places of it solid. And a crate falls as what it stands on is dug, a character tunnels through what it meets, a ledge that's
## solid from above alone holds a box up, and the second physics layer meets the mask that asks for it. C#'s rig too.
extends SceneTree

const ANSWERS := 13
const EACH := 20
const STEP := 13.0

var failures := PackedStringArray()
var checked := 0
var since := 0       # The frames since the answer that's to be checked
var solid_points := 0
var dug := []
var falls := PackedFloat64Array()
var start := 0


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _of(node: Node, name: String) -> Variant:
	var value: Variant = node.get(name)
	return value if value != null else node.get(name.to_pascal_case())


func _process(_delta: float) -> bool:
	var scene := current_scene
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if scene == null or runner == null:
		return false
	var digger := scene.get_node("Digger")
	if start == 0:
		start = Time.get_ticks_msec()
		var heard := Signal(digger, &"dug" if digger.has_signal(&"dug") else &"Dug")
		heard.connect(func(cell: Vector2i, hardness: int, what: String) -> void: dug.append([cell, hardness, what]))
	if runner.error != "" or Time.get_ticks_msec() - start > 90000:
		failures.append("the rig's match ended or took too long at answer %d: %s" % [checked, runner.error])
		return _end()
	var answers: int = _of(digger, "answers")
	if answers > checked:
		since += 1
		if since == 12:   # Godot's own bodies are made of the shown tiles by its next physics frame
			_compare(digger, answers)
			checked = answers
			since = 0
	if checked < ANSWERS:
		return false
	_others(scene)
	return _end()


func _compare(digger: Node, answer: int) -> void:
	var layers: Array = _of(digger, "layers")
	var solid: Array = _of(digger, "solid")
	var used: Array = _of(digger, "used")
	var tiles: Array = _of(digger, "tiles")
	var rects: Array = _of(digger, "rects")
	var its := {}   # What the match says each cell has, for each layer: the cells of one after those of the one before
	if solid.size() != layers.size() * EACH * EACH or used.size() != tiles.size() or rects.size() != layers.size():
		failures.append("answer %d has %d points, %d cells of %d and %d bounds" % [answer, solid.size(), used.size(), tiles.size(), rects.size()])
		return
	var at := 0
	for l in layers.size():
		var layer: TileMapLayer = layers[l]
		var said := "answer %d, %s" % [answer, layer.name]
		if layer.get_used_rect() != rects[l]:
			failures.append("%s: the match's bounds are %s, and the TileMapLayer's %s" % [said, rects[l], layer.get_used_rect()])
		its.clear()
		var shown := {}
		for cell in layer.get_used_cells():
			if cell.x > -4 and cell.x < 12 and cell.y > -4 and cell.y < 12:
				shown[cell] = Vector3i(layer.get_cell_source_id(cell), layer.get_cell_atlas_coords(cell).x, layer.get_cell_alternative_tile(cell))
		for i in shown.size():
			if at + i < used.size():
				its[used[at + i]] = tiles[at + i]
		at += shown.size()
		if its != shown:
			var wrong := []
			for cell: Vector2i in shown.merged(its):
				if shown.get(cell) != its.get(cell):
					wrong.append("%s has %s and is shown as %s" % [cell, its.get(cell), shown.get(cell)])
			failures.append("%s: %d cells are not as the match has them: %s" % [said, wrong.size(), "; ".join(wrong.slice(0, 5))])
			return
		var here := 0
		var bad := []
		for i in EACH * EACH:
			var point := Vector2((i % EACH) * STEP - 40.0, (i / EACH) * STEP - 40.0)
			var least := _solid(layer, point, 0.5)
			here += int(least)
			# Near an edge the two may differ by their own margins
			if least == _solid(layer, point, 4.5) and least != (solid[l * EACH * EACH + i] == 1):
				bad.append("%s in cell %s (%s) is %s in Godot" % [point, layer.local_to_map(point), shown.get(layer.local_to_map(point)), "solid" if least else "empty"])
		if not bad.is_empty():
			failures.append("%s: %d of %d points (%d solid) aren't as Godot's: %s" % [said, bad.size(), EACH * EACH, here, "; ".join(bad.slice(0, 5))])
		solid_points += here


# Whether Godot's own physics has something of the layer at a place in it
func _solid(layer: TileMapLayer, point: Vector2, radius: float) -> bool:
	var query := PhysicsShapeQueryParameters2D.new()
	var dot := CircleShape2D.new()
	dot.radius = radius
	query.shape = dot
	query.collision_mask = 3
	query.transform = Transform2D(0.0, layer.to_global(point))
	return layer.get_world_2d().direct_space_state.intersect_shape(query).any(func(hit: Dictionary) -> bool: return hit.collider == layer)


func _others(scene: Node) -> void:
	var y := func(name: String) -> float: return (scene.get_node(name) as Node2D).global_position.y
	_near("the crate stands on the fifth tile of the shaft, four dug", y.call("Crate"), 4 * 32 - 10, 1.5)
	if dug != [[Vector2i(0, 0), 1, "dirt"], [Vector2i(0, 1), 1, "dirt"], [Vector2i(0, 2), 1, "dirt"], [Vector2i(0, 3), 1, "dirt"]]:
		failures.append("the digger tells of each tile it dug, and what its TileSet says of it: %s" % [dug])
	var hero := scene.get_node("Hero") as Node2D
	if _of(hero, "taken") < 8 or hero.global_position.x < -2000 + 32 * 8:
		failures.append("the hero takes out the tiles it meets and walks on: %d taken, at %s" % [_of(hero, "taken"), hero.global_position])
	var walls: Array = scene.find_children("Wall", "TileMapLayer", true, false)
	if (walls[0] as TileMapLayer).get_cell_source_id(Vector2i(4, 1)) != -1 or (walls[0] as TileMapLayer).get_cell_source_id(Vector2i(4, 2)) != 3:
		failures.append("the wall shows the tunnel, and its floor")
	_near("a box stands on a ledge that's solid from above alone", y.call("Stands"), -16 - 10 + 16, 1.5)
	_near("one that meets the second physics layer alone passes it, and stands on glass", y.call("Passes"), 3 * 32 - 10, 1.5)
	var lids: Array = root.find_children("Lid", "TileMapLayer", true, false)
	if lids.size() != 1 or (lids[0] as TileMapLayer).get_used_cells().size() != 3 or (lids[0] as TileMapLayer).get_cell_atlas_coords(Vector2i(1, 1)) != Vector2i(2, 0) or (lids[0] as TileMapLayer).get_cell_source_id(Vector2i(1, 0)) != -1:
		failures.append("the layer of a scene that code made has what the scene's code put in it: %s" % [lids.map(func(lid: TileMapLayer) -> Array: return lid.get_used_cells())])
	if solid_points < 3000:
		failures.append("the rounds have something solid in them: %d points" % solid_points)


func _near(what: String, got: float, want: float, by: float) -> void:
	if absf(got - want) > by:
		failures.append("%s: %.2f, and should be %.2f" % [what, got, want])


func _end() -> bool:
	for f in failures:
		printerr("FAIL: " + f)
	if failures.is_empty():
		print("ok: %d rounds of tiles as Godot has them, %d places solid in both" % [checked, solid_points])
	quit(1 if not failures.is_empty() else 0)
	return true
