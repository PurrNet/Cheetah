## What the main scene's nodes show, written to a file every fourth frame: each one's place in the tree, its transform,
## a collision shape's `disabled` and its script's variables, exactly, and what a node with a `take_heard` method (tests/heard) says was heard since.
## The extension places nodes, writes GDScript's fields and raises events itself, and the runner's
## own GDScript does it where there is no extension (the web): run.cmake plays the same frames both ways and the two
## files must be the same. At each frame written, Simulated.find_all finds what a walk of the whole tree does. After every
## tenth of them the match's lists are changed as a script of this machine could: the next change of a row puts its right.
##   godot --headless --fixed-fps 120 --path <project> --script res://tests/shown_same.gd -- <file> <frames> [rows]
## `rows`: GDScript places, writes and raises.
extends SceneTree

var runner: PurrRunner
var file: FileAccess
var frames := 0
var shown := 0
var wrote := 0
var fields := {}   # script: the names of its variables


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	file = FileAccess.open(args[0], FileAccess.WRITE)
	frames = int(args[1])
	seed(1)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	if args.size() > 2 and args[2] == "rows":
		_rows.call_deferred()


# The match is opened by now, and no frame of it is shown
func _rows() -> void:
	runner = root.get_node("Purr") as PurrRunner
	if runner.simulation == null or not runner._slot_node.is_empty():
		push_error("shown_same.gd: the match isn't open, or has shown a frame already")
		quit(1)
		return
	runner._shown_here = runner.simulation._show_here(false)


func _process(_delta: float) -> bool:
	if runner == null:
		runner = root.get_node_or_null("Purr") as PurrRunner
		return false
	if runner.error != "":
		push_error("shown_same.gd: the match stopped: " + runner.error)
		quit(1)
		return true
	if runner.packet == null or runner.packet.tick < 1:
		return false
	shown += 1
	if shown % 4 == 0:
		file.store_line("frame %d tick %d" % [shown, runner.packet.tick])
		_write(root)
		if not _found_as_walked():
			quit(1)
			return true
		if shown % 40 == 0:
			_spoil()
	if shown < frames:
		return false
	print("shown: %d frames to tick %d, %d nodes written, by %s. %s here waits for confirmation" % [
		shown, runner.packet.tick, wrote, "the extension" if runner._shown_here else "GDScript",
		"Something" if runner._waits_said == 1 else "Nothing"])
	file.close()
	if wrote == 0:
		push_error("shown_same.gd: no node of the match was there to write")
	quit(0 if wrote > 0 else 1)
	return true


func _write(node: Node) -> void:
	if node is Node3D:
		file.store_line("%s %s" % [node.get_path(), var_to_str(node.transform)])
	elif node is Node2D:
		file.store_line("%s %s" % [node.get_path(), var_to_str(node.transform)])
	if node is Node3D or node is Node2D:
		file.store_line("  process_mode = %d" % node.process_mode)
	if node is CollisionShape3D or node is CollisionShape2D or node is CollisionPolygon2D:
		file.store_line("  disabled = %s" % node.disabled)
	if node.has_method(&"take_heard"):
		file.store_line("%s\n%s" % [node.get_path(), node.call(&"take_heard")])
	var script = node.get_script()
	if script != null and runner._class_scripts.values().has(script):
		wrote += 1
		for name: StringName in _names(script):
			file.store_line("  %s = %s" % [name, _text(node.get(name))])
	for child in node.get_children():
		_write(child)


func _spoil() -> void:
	var names := {}
	var fields_of: Array = runner.simulation._field_names()   # [class, field, ...]
	for i in range(1, fields_of.size(), 2):
		names[String(fields_of[i])] = true
	for node in runner._by_entity.values():
		if not is_instance_valid(node) or not node.get_script() is GDScript:
			continue
		for name: StringName in _names(node.get_script()):
			var value: Variant = node.get(name)
			if not names.has(String(name)) or not (value is Array or typeof(value) >= TYPE_PACKED_BYTE_ARRAY):
				continue
			if value.is_empty():
				value.resize(1)
			else:
				value.resize(value.size() - 1)
			node.set(name, value)


func _found_as_walked() -> bool:
	for type in runner._class_scripts.values() + [SimulatedIdentity, SimulatedComponent]:
		if not type is GDScript:
			continue
		var walked := []
		_walk(current_scene, type, walked)   # first, wherever it is under the root
		for top in root.get_children():
			if top != current_scene and top.get(&"alive") != null:
				_walk(top, type, walked)
		var found := Simulated.find_all(type)
		if found != walked:
			push_error("shown_same.gd: find_all(%s) found %s and a walk of the tree %s" % [type.resource_path, found, walked])
			return false
	return true


func _walk(node: Node, type: Script, into: Array) -> void:
	var script := node.get_script() as Script
	while script != null and script != type:
		script = script.get_base_script()
	if script != null and node.get(&"alive"):
		into.append(node)
	for child in node.get_children():
		_walk(child, type, into)


func _names(script: Script) -> Array:
	if not fields.has(script):
		var names := []
		# What a Carver (tests/probe) keeps is of its workers, which end by the clock and not on a frame of the match's
		var timed := script.get_global_name() == &"Carver"
		for property in script.get_script_property_list():
			if property.usage & PROPERTY_USAGE_SCRIPT_VARIABLE and not (timed and property.name.begins_with("_")):
				names.append(StringName(property.name))
		fields[script] = names
	return fields[script]


func _text(value: Variant) -> String:
	if value is Object:
		if not is_instance_valid(value):
			return "freed"
		return str((value as Node).get_path()) if value is Node and value.is_inside_tree() else value.get_class()
	if value is Array:
		return "[%s]" % ", ".join(value.map(_text))
	if value is Dictionary:
		return "{%s}" % ", ".join(value.keys().map(func(k): return "%s: %s" % [_text(k), _text(value[k])]))
	return var_to_str(value)
