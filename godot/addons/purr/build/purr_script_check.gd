## Godot's own check of each simulated script before it is lowered: what Godot refuses, the build refuses with Godot's
## words. A copy of the script is read, never the one the game uses, so nothing open is changed.
@tool
extends RefCounted

const Heard := preload("res://addons/purr/build/purr_heard.gd")
const EditorThread := preload("res://addons/purr/build/purr_editor_thread.gd")


## What Godot says is wrong with `scripts` ([{path, text}]), as the lowering's errors are: {file, line, col, code,
## message}. `all`: every script of the project
static func problems(scripts: Array, all: Array) -> Array:
	var out := []
	if not _known(all):
		return out
	for s: Dictionary in scripts:   # one at a time, for the editor to go on between them
		out.append_array(EditorThread.run(_said_of.bind(s)))
	return out


static func _said_of(s: Dictionary) -> Array:
	var out := []
	if _would_run(s.text):
		return []
	var said := []
	var heard := Heard.start(func(file: String, line: int, words: String) -> void:
		if file == s.path and not said.any(func(one: Array) -> bool: return one[0] == line):   # (more of a line follows from the first)
			said.append([line, words]))
	var script := GDScript.new()
	script.source_code = s.text
	script.set_path_cache(s.path)   # its class_name is its own then, not another's that hides it
	var refused := script.reload() == ERR_PARSE_ERROR
	Heard.stop(heard)
	if not refused:
		return []
	if said.is_empty():
		said.append([1, "Godot can't read this script. The Output panel has its words"])
	for one in said:
		var words: String = str(one[1]).trim_prefix("Parse Error: ").trim_prefix("Compile Error: ")
		out.append({"file": s.path, "line": one[0], "col": 1, "code": "PGD0134", "message": "Godot refuses this line: " + words + ("" if words.ends_with(".") else ".")})
	return out


# Whether Godot has every class the scripts name: one just written is known once the editor has looked at the files, and
# until then Godot would call a right script wrong
static func _known(all: Array) -> bool:
	var paths := {}
	for entry in ProjectSettings.get_global_class_list():
		paths[str(entry["class"])] = str(entry.path)
	if not paths.has("SimulatedIdentity") and not ClassDB.class_exists("SimulatedIdentity"):
		return false
	return all.all(func(s: Dictionary) -> bool: return s.header.name == "" or paths.get(s.header.name, "") == s.path)


# Whether reading the script runs code of it: its static variables' first values, outside the editor or in a @tool script
static func _would_run(text: String) -> bool:
	return RegEx.create_from_string("(?m)^(?:@\\w+(?:\\([^)]*\\))?\\s*)*static\\s+(?:var|func\\s+_static_init)\\b").search(text) != null \
		and (not Engine.is_editor_hint() or RegEx.create_from_string("(?m)^@tool\\b").search(text) != null)
