## Plays the rig of nodes turned by their angles (rig.tscn or rig2d.tscn, the main scene of purr_godot_angles' copy of the
## demo, its scripts GDScript's or C#'s), and has nodes of Godot's own turned the same way here: what the match's scripts
## read of their angles is what Godot says of those, past a quarter and past whole rounds. The match is paused and stepped
## a tick at a time, as a frame between two ticks shows what is between them, and then played on again from an earlier tick
## and from a saved match, whose nodes have the angles they had.
extends SceneTree

const TICKS := 200

var failures := PackedStringArray()
var should := {}   # what Godot says, by the node's name and its script's field: one for each tick
var seen := {}     # how many times each was looked at
var flat := false
var stepping := false
var saved := PackedByteArray()
var played := 0   # how many times to the end
var beside: Node   # what Godot's own nodes are under, as the scene's are under its root
var shelf: Node    # ...and as those on its Shelf are, which is a plain node that's turned and scaled


func _initialize() -> void:
	var scene: String = ProjectSettings.get_setting("application/run/main_scene")
	flat = scene.contains("2d")
	change_scene_to_file(scene)
	Session.start()


# A script's variable, by its name in GDScript or in C#
static func _of(node: Node, field: String) -> Variant:
	var held: Variant = node.get(field)
	return node.get(field.to_pascal_case()) if held == null else held


# One of Godot's own nodes, where the scene has `like`
func _plain(like: Node, native: String) -> Node:
	var node: Node = ClassDB.instantiate(native)
	node.position = like.position
	node.rotation = like.rotation
	(shelf if like.get_parent().name == &"Shelf" else beside).add_child(node)
	return node


# About x, y and z, or in 2D what is about y
func _by(x: float, y: float, z: float) -> Variant:
	return y if flat else Vector3(x, y, z)


func _say(name: String, field: String, value: Variant) -> void:
	should.get_or_add("%s.%s" % [name, field], []).append(value)


func _godot() -> void:
	var scene := (load(current_scene.scene_file_path) as PackedScene).instantiate()   # as it was before a tick
	var end := "2D" if flat else "3D"
	beside = ClassDB.instantiate("Node" + end)
	root.add_child(beside)
	shelf = ClassDB.instantiate("Node" + end)
	shelf.transform = scene.get_node("Shelf").transform
	beside.add_child(shelf)
	for like in scene.get_children() + scene.get_node("Shelf").get_children():
		var name := str(scene.get_path_to(like))
		if like.name.begins_with("Turner"):
			_turner(like, "Node" + end, name)
		elif like.name in [&"Wheel", &"Door"]:
			var node := _plain(like, "Node" + end)
			for i in TICKS:
				node.rotation += _of(like, "by") / 60.0
				var degrees: float = node.rotation_degrees if flat else node.rotation_degrees.y
				if degrees >= 360.0:
					node.rotation_degrees -= _by(0, 360, 0)
				_say(name, "angles", node.rotation)
		elif name == "Raft":
			var node := _plain(like, "Node" + end)
			for i in TICKS:
				node.rotation += 0.1 if flat else Vector3(0.1, 0, 0)
				_say(name, "angles", node.rotation)
		elif name == "Spinner":
			for field: String in ["ground", "plants"]:
				var node := _plain(scene.get_node(field.to_pascal_case()), "Node2D")
				for i in TICKS:
					var by := 1.0 if field == "ground" else -1.0
					if i % 3 == 0:
						node.rotation += 0.4 * by
					else:
						node.rotation_degrees += 20.0 * by
					_say(name, field + "_angles", node.rotation)
		elif like is CharacterBody2D or like is CharacterBody3D:
			var node := _plain(like, "CharacterBody" + end)
			for i in TICKS:
				node.rotation += _by(0.3, 0.4, 0.05)
				if i < _of(like, "slides"):
					node.move_and_slide()
				_say(name, "angles", node.rotation)
	scene.free()


func _turner(like: Node, native: String, name: String) -> void:
	var node := _plain(like, native)
	var arm: Node = ClassDB.instantiate(native)
	node.add_child(arm)
	var bolt: Node = null
	var first: int = _of(like, "first")
	for i in TICKS:
		var v: Variant = cos(i * 2.3 + first) * 7.0 if flat else Vector3(sin(i * 1.7 + first) * 3.0, cos(i * 2.3) * 7.0, sin(i * 0.9) * 4.0)
		if flat:
			_turn_2d(node, (i * 5 + first) % 11, v)
		else:
			_turn_3d(node, (i * 5 + floori(i / 17.0) + first) % 17, v)
		arm.rotation_degrees += v
		_say(name, "arm_angles", arm.rotation)
		if i == 20:
			bolt = ClassDB.instantiate(native)
			bolt.rotation = _by(2, 7, 0)
			node.add_child(bolt)
		elif bolt != null:
			bolt.rotation += _by(0, 0.1, 0)
		_say(name, "bolt_angles", bolt.rotation if i > 20 else _by(0, 0, 0))
		_say(name, "angles", node.rotation)


func _turn_3d(node: Node3D, way: int, v: Vector3) -> void:
	match way:
		0: node.rotation = v
		1: node.rotation += v
		2: node.rotation += Vector3(v.x, 0, 0)
		3: node.rotation -= Vector3(0, v.y, 0)
		4: node.rotation_degrees += Vector3(0, 0, v.z * 50.0)
		5: node.rotation_degrees = v * 50.0
		6: node.rotation = Vector3(v.x, node.rotation.y, node.rotation.z)
		7: node.quaternion = Quaternion.from_euler(v)
		8: node.quaternion = node.quaternion
		9: node.global_rotation = v
		10: node.global_rotation_degrees = v * 50.0
		11: node.position += v
		12: node.global_position += v
		13: node.rotation.y += v.y
		14: node.rotation *= 0.5
		15: node.rotation_degrees /= 2.0
		16: node.rotation_degrees -= v


func _turn_2d(node: Node2D, way: int, v: float) -> void:
	match way:
		0: node.rotation = v
		1: node.rotation += v
		2: node.rotation_degrees += v * 50.0
		3: node.rotation_degrees = v * 50.0
		4: node.global_rotation = v
		5: node.global_rotation_degrees = v * 50.0
		6: node.position += Vector2(v, v)
		7: node.rotation *= 0.5
		8: node.rotation_degrees /= 2.0
		9: node.rotation -= v
		10: node.global_position += Vector2(v, v)


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null or runner.packet == null:
		return false
	if runner.error != "":
		return _done("PurrRunner failed: " + runner.error)
	if not stepping:
		if should.is_empty():
			_godot()
		runner.set_time_travel(1.0)   # What pausing needs
		stepping = runner.pause()
		return false
	for what: String in should:
		var node := current_scene.get_node(what.get_slice(".", 0))
		var ticks: int = _of(node, "ticks")
		if ticks < 1 or ticks > TICKS:
			continue
		var its: Variant = _of(node, what.get_slice(".", 1))
		var godots: Variant = should[what][ticks - 1]
		seen[what] = seen.get(what, 0) + 1
		var off: float = absf(its - godots) if flat else (its as Vector3).distance_to(godots)
		if off > 0.01 and failures.size() < 20:
			failures.append("after %d ticks %s is %s, and Godot's own is %s" % [ticks, what, its, godots])
	if runner.packet.tick < TICKS:
		if saved.is_empty() and runner.packet.tick >= TICKS / 2.0:
			saved = runner.save_checkpoint()
		return _done("the match can't be stepped") if not runner.step() else false
	played += 1
	if played == 1:
		return _done("the match can't go back") if not runner.show_tick(TICKS - 30) or not runner.continue_from_here() or not runner.pause() else false
	if played == 2:
		return _done("the saved match isn't loaded") if not runner.load_checkpoint(saved) or not runner.pause() else false
	for what: String in should:
		if seen.get(what, 0) < TICKS + 100:
			failures.append("%s was looked at %d times" % [what, seen.get(what, 0)])
	return _done()


func _done(why := "") -> bool:
	if why != "":
		failures.append(why)
	for f in failures:
		printerr("FAIL: ", f)
	if failures.is_empty():
		print("ok   a node's angles are what code set, as Godot keeps them: its own, a child's and those of one it made, on a plain node that's turned too, gone back and loaded too")
	quit(1 if not failures.is_empty() else 0)
	return true
