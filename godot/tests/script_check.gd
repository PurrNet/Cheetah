## What Godot says of the project's scripts (PurrScriptCheck): a script it had nothing to say of isn't read again until it
## or what it's read beside changes
extends SceneTree

const ScriptCheck := preload("res://addons/purr/build/purr_script_check.gd")
const DOOR := "extends Node\n\nconst Lock := preload(\"res://check_lock.gd\")\n\n\nfunc open(lock: Lock) -> int:\n\treturn lock.turns(\n\t\t2)\n"
const LOCK := "extends Node\n\n\nfunc turns(\n\t\tby: int) -> int:\n\treturn by\n"

var failed := 0


func _initialize() -> void:
	# The other script, as its file is and as the build has read it
	_save(LOCK)
	_check("a right script", LOCK, DOOR, 0, true)
	_check("nothing changed", LOCK, DOOR, 0, false)
	_check("the inside of another's function", LOCK.replace("return by", "return by + 1"), DOOR, 0, true)
	_check("its own text", LOCK, DOOR + "\n", 0, true)
	_check("a parameter of another's, on a line of its own", LOCK.replace("by: int", "by: int, twice: bool"), DOOR + "\n", 1, true)
	_check("still wrong", LOCK.replace("by: int", "by: int, twice: bool"), DOOR + "\n", 1, true)
	_check("right again", LOCK, DOOR + "\n", 0, true)
	_check("another's function that waits now", LOCK.replace("return by", "await get_tree().process_frame\n\treturn by"), DOOR + "\n", 1, true)
	_check("another's that only says so", LOCK.replace("return by", "# await it\n\treturn by"), DOOR + "\n", 0, true)
	_check("...and does now", LOCK.replace("return by", "await get_tree().process_frame\n\treturn by"), DOOR + "\n", 1, true)
	_check("right again", LOCK, DOOR, 0, true)
	_save(LOCK)
	_check("a file Godot hasn't read again yet", LOCK.replace("by: int", "by: int, twice: bool"), DOOR, 0, true, false)
	_check("...and has", LOCK.replace("by: int", "by: int, twice: bool"), DOOR, 1, true)
	# An addon's script, which isn't among the project's
	_save(LOCK)
	DirAccess.make_dir_recursive_absolute("res://addons/check_lock")
	_addons(LOCK)
	for path: String in ['"res://addons/check_lock/lock.gd"', '("res://addons/check_lock/lock.gd")']:
		var door := DOOR.replace('"res://check_lock.gd"', path)
		_check("an addon's, as %s" % path, LOCK, door, 0, true, false)
		_check("nothing changed", LOCK, door, 0, path[0] == "(", false)
		_addons(LOCK.replace("by: int", "by: int, twice: bool"))
		_check("a parameter of the addon's", LOCK, door, 1, true, false)
		_addons(LOCK)
	DirAccess.remove_absolute("res://addons/check_lock/lock.gd")
	DirAccess.remove_absolute("res://addons/check_lock")
	DirAccess.remove_absolute("res://check_lock.gd")
	DirAccess.remove_absolute("res://check_door.gd")
	if failed == 0:
		print("ok: each script is read again when it has to be, and only then")
	quit(1 if failed > 0 else 0)


func _addons(text: String) -> void:
	_save(text, "res://addons/check_lock/lock.gd")


func _save(text: String, path := "res://check_lock.gd") -> void:
	var file := FileAccess.open(path, FileAccess.WRITE)
	file.store_string(text)
	file.close()
	var script: GDScript = load(path)
	if script.source_code != text:
		script.source_code = text
		script.reload(true)


func _check(what: String, lock: String, door: String, wrong: int, reads: bool, loaded := true) -> void:
	if loaded:
		_save(lock)
	_save(door, "res://check_door.gd")
	var all := []
	for s in [["res://check_lock.gd", lock], ["res://check_door.gd", door]]:
		all.append({"path": s[0], "text": s[1], "header": PurrGDParser.read_header(s[1])})
	var before: int = ScriptCheck._read.get("res://check_door.gd", 0)
	var said := ScriptCheck.problems([all[1]], all)
	var was_read: bool = ScriptCheck._read.get("res://check_door.gd", 0) > before
	if said.size() != wrong or was_read != reads:
		failed += 1
		printerr("FAIL %s: %s read, which should be %s, and Godot says %d things, which should be %d: %s" % [what, "was" if was_read else "wasn't", reads, said.size(), wrong, said])
	else:
		print("ok   %s" % what)
