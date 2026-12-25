## Measures an edit until its game is ready to play, as the editor's Cheetah plugin takes it (PurrBuild), by parts: the
## C# lowering (purr-cs), the bake (the GDScript lowering and the scenes), purr. The first build of a project with
## nothing built, then one line of the demo's player changed and built again, `edits` times; and the same line saved
## and checked, which is what the editor does as it is saved. Prints the median and the slowest; held to nothing.
##   godot --headless --path <project> --script res://tests/bench_edit.gd -- [edits]
extends SceneTree

const EDITS := {"res://player.gd": "reload = 8", "res://Player.cs": "Reload = 8"}

var file := ""
var source := ""
var parts := {}
var order := PackedStringArray()


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	var edits := int(args[0]) if not args.is_empty() else 10
	for path: String in EDITS:
		if FileAccess.file_exists(path):
			file = path
			source = FileAccess.get_file_as_string(path)
	if not source.contains(EDITS.get(file, "?")):
		printerr("FAIL: no line of the player's to change")
		quit(1)
		return
	_clear("res://.godot/purr")
	var ok := _build(true)
	_say("the first build")
	for i in edits:
		ok = ok and _edit(i) and _build(true)
	_say("an edit until it plays, %d edits" % edits)
	for i in edits:
		ok = ok and _edit(i + 1) and _build(false)
	_say("an edit until it is checked, %d edits" % edits)
	_write(source)
	quit(0 if ok and _build(true) else 1)


func _edit(i: int) -> bool:
	var line: String = EDITS[file]
	return _write(source.replace(line, line.trim_suffix("8") + str(9 + i)))


func _write(text: String) -> bool:
	var f := FileAccess.open(file, FileAccess.WRITE)
	f.store_string(text)
	f.close()
	return true


# PurrBuild.run's own steps, each timed
func _build(full: bool) -> bool:
	var build := PurrBuild.new()
	var whole := Time.get_ticks_usec()
	var ok: bool = _part("begin", build.begin.bind(full))
	ok = ok and _part("libraries checked", build.check_libraries)
	ok = ok and _part("libraries published", build.publish_libraries.bind(true))
	if ok and build.cs_build != null:
		ok = _part("purr-cs", build.compile_csharp.bind(PurrBuildCSharp.find_purr_cs(build.purr_path)))
	if ok:
		var plan: Dictionary = _part("bake", build.bake.bind(full))
		ok = plan.ok
		if ok:
			var res: Dictionary = _part("purr " + plan.args[0], PurrBuild.invoke_purr.bind(plan.purr_path, plan.args))
			ok = _part("finish", build.finish.bind(res, plan.lower, plan.args))
	_note("whole", Time.get_ticks_usec() - whole)
	if not ok:
		printerr("FAIL: the build failed: %s\n%s" % [build.diagnostics, build.output])
	return ok


func _part(name: String, job: Callable) -> Variant:
	var began := Time.get_ticks_usec()
	var result: Variant = job.call()
	_note(name, Time.get_ticks_usec() - began)
	return result


func _note(name: String, us: int) -> void:
	if not parts.has(name):
		parts[name] = PackedInt64Array()
		order.append(name)
	parts[name].append(us)


func _say(what: String) -> void:
	var said := PackedStringArray()
	for name in order:
		var sorted: PackedInt64Array = parts[name]
		sorted.sort()
		said.append("%s %.0f / %.0f" % [name, sorted[ceili(sorted.size() * 0.5) - 1] / 1000.0, sorted[-1] / 1000.0])
	parts.clear()
	order.clear()
	print("[measured] %s, %s (ms, p50 / slowest): %s" % ["C#" if file.ends_with(".cs") else "GDScript", what, ", ".join(said)])


static func _clear(dir: String) -> void:
	if not DirAccess.dir_exists_absolute(dir):
		return
	for sub in DirAccess.get_directories_at(dir):
		_clear(dir.path_join(sub))
	for f in DirAccess.get_files_at(dir):
		DirAccess.remove_absolute(dir.path_join(f))
	DirAccess.remove_absolute(dir)
