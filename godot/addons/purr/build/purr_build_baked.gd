## A file of what Godot's editor authored, beside game.purr, which purr bakes (compiler/src/bake.h): a match's animators
## (`PurrBuildAnimator`) and its NavMeshes (`PurrBuildNavigation`).
@tool
class_name PurrBuildBaked
extends RefCounted


## Writes `what` as the `name` of `file`, {} for none, which leaves no file of another build. `host`: the front end's id, "godot"
## or "godot-csharp". `placed`: the lists of `what` whose entries say in `at` where they are, `path:line:column`, a path from the
## project's folder or whole, its line and column where it has them. What went wrong, or ""
static func write(source: String, file: String, host: String, name: String, what: Dictionary, placed: Array) -> String:
	var path := source.path_join(file)
	if what.is_empty():
		for left: String in [path, path + ".map"]:
			if FileAccess.file_exists(left):
				DirAccess.remove_absolute(ProjectSettings.globalize_path(left))
		return ""
	# Where each is, in a map of its own as game.purr has: a line added above one isn't another game
	var places := []
	var place := RegEx.create_from_string("^(.*?)(?::(\\d+))?(?::(\\d+))?$")
	var numbered := what.duplicate()
	for list: String in placed:
		numbered[list] = what[list].map(func(one: Dictionary) -> Dictionary:
			var at := place.search(str(one.at))
			var at_path := at.get_string(1) if at.get_string(1).is_absolute_path() else ProjectSettings.globalize_path("res://" + at.get_string(1))
			places.append("%d\t%s\t%d\t%d" % [places.size() + 1, at_path.replace("\\", "/"), int(at.get_string(2)), maxi(int(at.get_string(3)), 1)])
			return one.merged({"at": places.size()}, true))
	var unwritten := write_bytes(path + ".map", "\n".join(places).to_utf8_buffer())
	return unwritten if unwritten != "" else write_bytes(path, JSON.stringify({"purrbake": 1, "host": host, name: numbered}, " ", false, true).to_utf8_buffer())


## A file whose bytes are these is left alone: purr knows an unchanged game by its files' times
static func write_bytes(path: String, bytes: PackedByteArray) -> String:
	if FileAccess.file_exists(path) and FileAccess.get_file_as_bytes(path) == bytes:
		return ""
	var f := FileAccess.open(path, FileAccess.WRITE)
	if f == null:
		return "Purr: can't write %s: %s. Close what has it open, and build again." % [path, error_string(FileAccess.get_open_error())]
	f.store_buffer(bytes)
	var err := f.get_error()
	f.close()
	return "" if err == OK else "Purr: can't write all of %s: %s. Check the disk has room, and build again." % [path, error_string(err)]
