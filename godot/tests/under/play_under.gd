## Plays the rig of nodes under plain ones that are moved, turned and scaled (rig.tscn or rig2d.tscn, the main scene of
## purr_godot_under's copy of the demo, its scripts GDScript's or C#'s) and looks at it once all has moved: what each reads
## of its place on the one it's under and where it's shown, against what Godot makes of the same moves of plain nodes.
extends SceneTree

const AT := 60

var failures := PackedStringArray()
var flat := false
var twin: Node


func _initialize() -> void:
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


# A script's variable, by its name in GDScript or in C#
static func _of(node: Node, field: String) -> Variant:
	var held: Variant = node.get(field)
	return node.get(field.to_pascal_case()) if held == null else held


func _v(x: float, y: float, z: float) -> Variant:
	return Vector2(x, y + z) * 10.0 if flat else Vector3(x, y, z)


func _r(x: float, y: float) -> Variant:
	return y if flat else Vector3(x, y, 0)


func _s(x: float, y: float) -> Variant:
	return Vector2(x, y) if flat else Vector3(x, y, 1)


func _near(what: String, got: Variant, should: Variant, by := 0.002) -> void:
	if got == null or (absf(angle_difference(got, should)) if got is float else got.distance_to(should)) > by:
		failures.append("%s is %s, and Godot has %s" % [what, got, should])


# The rig's nodes as the scene file has them, with none of their scripts
func _copy(node: Node, under: Node) -> void:
	var one: Node = ClassDB.instantiate("Node2D" if flat else "Node3D")
	one.name = node.name
	one.transform = node.transform
	under.add_child(one)
	for child in node.get_children():
		_copy(child, one)


func _shown(what: String, node: Node, like: Node) -> void:
	_near(what + ", as shown,", node.global_position, like.global_position, 0.02 if flat else 0.002)


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null or runner.packet == null:
		return false
	if runner.error != "":
		return _done("PurrRunner failed: " + runner.error)
	if runner.packet.tick < AT:
		return false
	var scene := current_scene
	flat = scene is Node2D
	var first: Node = load(ProjectSettings.get_setting("application/run/main_scene")).instantiate()
	twin = ClassDB.instantiate("Node2D" if flat else "Node3D")
	root.add_child(twin)
	_copy(first, twin)
	first.free()
	var rig := twin.get_child(0)

	var slide: Node = rig.get_node("Group/Shelf/Slide")
	var ball: Node = rig.get_node("Bent/Ball")
	var cart: Node = rig.get_node("Cart")
	var hop: Node = rig.get_node("Bent/Hop")
	var keep: Node = rig.get_node("Group/Shelf/Keep")
	var made := []
	var layer: Node = rig.get_node("Group/Shelf/Floor") if flat else null
	for tick in range(1, 41):
		if tick <= 20:
			slide.position += _v(0.1, 0, 0.05)
			ball.position += _v(0, 0.1, 0.05)
			if flat:
				layer.position += Vector2(1, 0.5)
		if tick == 5:
			slide.rotation = _r(0.2, 0.4)
			ball.rotation = _r(0.2, 0.4)
			if flat:
				layer.rotation = 0.4
		if tick == 8:
			slide.scale = _s(1, 2)
			ball.scale = _s(2, 1)
		if tick == 10:
			slide.rotation += _r(0, 0.3)
		if tick == 6: # (the cart is before them, in the order the match runs scripts: by class name)
			cart.position += _v(0, 0.1, 0)
			hop.reparent(cart, false)
			keep.reparent(cart, true)
		else:
			if tick <= 30:
				cart.position += _v(0, 0.1, 0)
			if tick <= 20:
				hop.position += _v(0.1, 0, 0)
				keep.position += _v(0.1, 0, 0)
	for place: Array in [[_v(0.5, 0.2, 0), false], [_v(6, 0, 1), true], [_v(0.5, 0.2, 1), false], [_v(-6, 0, 1), true]]:
		var one: Node = ClassDB.instantiate("Node2D" if flat else "Node3D")
		slide.get_parent().add_child(one)
		one.set("global_position" if place[1] else "position", place[0])
		if made.size() < 2: # (a shard moves on)
			one.position += _v(0, 0, 1)
		made.append(one)
	if flat:
		made[2].rotation = 0.3
	else:
		made[2].quaternion = Quaternion(Vector3.UP, 0.3)

	var its: Node = scene.get_node("Group/Shelf/Slide")
	_near("Slide's `at`", _of(its, "at"), slide.position)
	_near("Slide's `turn`", _of(its, "turn"), slide.rotation)
	_near("Slide's `size`", _of(its, "size"), slide.scale)
	_near("Slide's `way`", _of(its, "way"), slide.position.rotated(slide.rotation) if flat else slide.basis * Vector3.RIGHT)
	_shown("Slide", its, slide)
	if flat:
		var tile := scene.get_node("Tile")
		var cell := Vector2(2.5, 1.5) * 8.0   # (the middle of the one at 2, 1)
		_near("the `at` of the layer", _of(tile, "at"), layer.position)
		_near("the `turn` of the layer", _of(tile, "turn"), layer.rotation)
		_near("a cell of the layer", _of(tile, "cell_at"), layer.to_global(cell), 0.02)
		_near("a cell of the layer that collides", _of(tile, "wall_at"), rig.get_node("Group/Shelf/Wall").to_global(cell), 0.02)
		if _of(tile, "wall_cell") != Vector2i(2, 1):
			failures.append("the cell found by its place is %s" % _of(tile, "wall_cell"))
		_shown("the layer", scene.get_node("Group/Shelf/Floor"), layer)
		_shown("the layer that collides", scene.get_node("Group/Shelf/Wall"), rig.get_node("Group/Shelf/Wall"))
	var pull := scene.get_node("Pull")
	_near("Pull's `at`", _of(pull, "at"), ball.position)
	_near("Pull's `turn`", _of(pull, "turn"), ball.rotation)
	_shown("Ball", scene.get_node("Bent/Ball"), ball)
	_shown("Cart", scene.get_node("Cart"), cart)
	for who: Array in [["Hop", hop], ["Keep", keep]]:
		var there := scene.find_child(who[0], true, false)
		_near(who[0] + "'s `at`", _of(there, "at"), who[1].position)
		_shown(who[0], there, who[1])
	for kind: Array in [["shard", 0], ["slab", 2]]:
		var its_kind := scene.find_children("*", "", true, false).filter(func(n: Node) -> bool:
			return n.get_script() != null and n.get_script().resource_path.to_lower().contains(kind[0]))
		if its_kind.size() != 2:
			return _done("there are %d of %s, and code made two" % [its_kind.size(), kind[0]])
		for i in 2:
			var like: Node = made[kind[1] + i]
			var right := its_kind.filter(func(n: Node) -> bool: return n.global_position.distance_to(like.global_position) < (0.02 if flat else 0.002))
			if right.size() != 1:
				failures.append("no %s is at %s: they're at %s and %s" % [kind[0], like.global_position, its_kind[0].global_position, its_kind[1].global_position])
				continue
			_near("the turn of %s %d" % [kind[0], i], right[0].global_rotation, like.global_rotation)
			if kind[0] == "shard":
				_near("the `at` of shard %d" % i, _of(right[0], "at"), like.position)
				_near("the body in shard %d, as shown," % i, right[0].get_node("Block").global_position, like.to_global(_v(0, 0.5, 0)), 0.02 if flat else 0.002)
	return _done()


func _done(why := "") -> bool:
	if why != "":
		failures.append(why)
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   nodes under moved, turned and scaled plain nodes are where Godot has them, and read their places as it does")
	quit(1 if not failures.is_empty() else 0)
	return true
