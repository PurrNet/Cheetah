## Godot's own check of each simulated script before it is lowered: what Godot refuses, the build refuses with Godot's
## words. A copy of the script is read, never the one the game uses, so nothing open is changed.
@tool
extends RefCounted

const Heard := preload("res://addons/purr/build/purr_heard.gd")
const EditorThread := preload("res://addons/purr/build/purr_editor_thread.gd")

# Godot 4.5's copies, by their script's path, and the inner classes they had: each is kept, and read again the next time.
# One that's freed there takes the scripts of the types it names out of Godot's cache, so that what loads after gets others
# in their place, and those a loaded scene has lose their paths
static var _copies := {}
static var _inner: Array[GDScript] = []
# What each script that Godot had nothing to say of was read beside, by its path (_beside): it isn't read again until that changes
static var _right := {}
static var _read := {}   # how often each has been (tests/script_check.gd)


## What Godot says is wrong with `scripts` ([{path, text}]), as the lowering's errors are: {file, line, col, code,
## message}. `all`: every script of the project
static func problems(scripts: Array, all: Array) -> Array:
	var out := []
	if not _known(all):
		return out
	var read := all + _others("res://addons")
	var beside := _beside(read) if _as_loaded(read) else ""
	for s: Dictionary in scripts:   # one at a time, for the editor to go on between them
		if beside != "" and _right.get(s.path, "") == beside:
			continue
		var said: Array = EditorThread.run(_said_of.bind(s))
		if said.is_empty() and beside != "":
			_right[s.path] = beside
		else:
			_right.erase(s.path)
		out.append_array(said)
	return out


# All that Godot goes by as it reads the scripts: their text, the files they preload, the classes of others (an addon's), the
# autoloads and the settings. "" where a file they preload can't be told (`preload(PATH)`)
static func _beside(all: Array) -> String:
	var of := PackedStringArray()
	var preloads := RegEx.create_from_string("\\bpreload\\s*\\(\\s*[\"']([^\"']+)[\"']\\s*\\)")
	var any := RegEx.create_from_string("\\bpreload\\s*\\(")
	for c in ProjectSettings.get_global_class_list():
		of.append("%s %s %s %d" % [c["class"], c.base, c.path, _written_at(c.path)])
	for s: Dictionary in all:
		of.append(s.path)
		of.append(s.text)
		var files := preloads.search_all(s.text)
		if files.size() != any.search_all(s.text).size():
			return ""
		for found in files:
			var path := found.get_string(1)
			path = path if path.contains("://") else s.path.get_base_dir().path_join(path).simplify_path()
			of.append("%s %s %d" % [path, ResourceLoader.exists(path), _written_at(path)])
	for p in ProjectSettings.get_property_list():
		if p.name.begins_with("autoload/") or p.name.begins_with("debug/gdscript/"):
			var set_to := str(ProjectSettings.get_setting(p.name))
			of.append("%s=%s %d" % [p.name, set_to, _written_at(set_to.trim_prefix("*")) if set_to.contains("://") else 0])
	return "\n".join(of).sha256_text()


# The scripts of the other addons, which aren't among the project's
static func _others(dir: String, deep := 16) -> Array:
	var out := []
	for name in DirAccess.get_directories_at(dir) if DirAccess.dir_exists_absolute(dir) else PackedStringArray():
		if deep > 0 and dir.path_join(name) != "res://addons/purr":   # (a link may lead back up)
			out.append_array(_others(dir.path_join(name), deep - 1))
	for name in DirAccess.get_files_at(dir) if DirAccess.dir_exists_absolute(dir) else PackedStringArray():
		if name.get_extension() == "gd":
			out.append({"path": dir.path_join(name), "text": FileAccess.get_file_as_string(dir.path_join(name))})
	return out


static func _written_at(path: String) -> int:
	if path.begins_with("uid://"):
		var id := ResourceUID.text_to_id(path)
		path = ResourceUID.get_id_path(id) if ResourceUID.has_id(id) else ""
	return FileAccess.get_modified_time(path) if path != "" else 0


# Whether the scripts Godot has loaded, which it reads the others by, are as their files: one just saved elsewhere isn't yet
static func _as_loaded(all: Array) -> bool:
	return all.all(func(s: Dictionary) -> bool:
		var its := ResourceLoader.get_cached_ref(s.path) as GDScript
		return its == null or its.source_code == s.text)


static func _said_of(s: Dictionary) -> Array:
	_read[s.path] = _read.get(s.path, 0) + 1
	var out := []
	if _would_run(s.text):
		return []
	var said := []
	var script := _copy(s.path)
	var heard := Heard.start(func(file: String, line: int, words: String) -> void:
		if file == s.path and not said.any(func(one: Array) -> bool: return one[0] == line):   # (more of a line follows from the first)
			said.append([line, words]))
	script.source_code = s.text
	var refused := script.reload(_copies.has(s.path)) == ERR_PARSE_ERROR   # (true: a kept one keeps its inner classes)
	Heard.stop(heard)
	if not refused:
		return []
	if said.is_empty():
		said.append([1, "Godot can't read this script. The Output panel has its words"])
	for one in said:
		var words: String = str(one[1]).trim_prefix("Parse Error: ").trim_prefix("Compile Error: ")
		out.append({"file": s.path, "line": one[0], "col": 1, "code": "PGD0134", "message": "Godot refuses this line: " + words + ("" if words.ends_with(".") else ".")})
	return out


# A copy of the script at `path`, for another text: its class_name is its own by that path, not another's that hides it
static func _copy(path: String) -> GDScript:
	if _copies.has(path):
		_keep_inner(_copies[path])
		return _copies[path]
	var script := GDScript.new()
	script.set_path_cache(path)
	if Engine.get_version_info().hex < 0x040600:
		if not ResourceLoader.has_cached(path):   # Godot goes by the first it reads of a path: the game's, not this
			load(path)
		script.set_path(path)   # The path 4.5 reads it by, which the other doesn't set there. No script's place is taken: it has the path by now
		_copies[path] = script
	return script


static func _keep_inner(script: GDScript) -> void:
	for its: Variant in script.get_script_constant_map().values():
		if its is GDScript and its.resource_path == "" and not _inner.has(its):
			_inner.append(its)
			_keep_inner(its)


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
