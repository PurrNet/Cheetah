## What tests/real_projects/godot.mjs asks of a project from inside Godot, with no window: `--script <this> -- <asked.json>`.
## `asked` is {do, out, autoloads, ...}, and the answer is JSON in the file `out`.
##   check: {scripts}: each script of the project's own, and whether Godot itself takes it
##   port: `paths` made simulated as Project > Tools > Cheetah: Make Simulated... does, and written
##   build: what the Cheetah panel would say of the project; with `full`, the game built as before Play
extends SceneTree


func _initialize() -> void:
	var asked: Dictionary = JSON.parse_string(FileAccess.get_file_as_string(OS.get_cmdline_user_args()[0]))
	# project.godot has none while this runs, so none of the project's own code starts: the front end reads them from here
	for name: String in asked.autoloads:
		ProjectSettings.set_setting("autoload/" + name, asked.autoloads[name])
	var answer: Dictionary = call("_" + asked["do"], asked)
	var file := FileAccess.open(asked.out, FileAccess.WRITE)
	file.store_string(JSON.stringify(answer))
	file.close()
	quit(0)


func _check(_asked: Dictionary) -> Dictionary:
	var files := []
	PurrBuild.new()._gd_files("res://", files)
	var scripts := []
	for file: Dictionary in files:
		var script := load(file.path) as GDScript
		scripts.append({"path": file.path, "lines": file.text.split("\n").size(), "compiles": script != null and script.can_instantiate() or _abstract(file.text)})
	return {"scripts": scripts}


static func _abstract(text: String) -> bool:
	return text.contains("@abstract")


func _port(asked: Dictionary) -> Dictionary:
	var port: RefCounted = load("res://addons/purr/build/purr_port.gd").of_project(PackedStringArray(asked.paths))
	var changed: PackedStringArray = port.changed()
	var unwritten: PackedStringArray = port.write()
	return {"ported": port.ported, "changed": changed, "unwritten": unwritten, "skipped": port.skipped, "left": port.left}


func _build(asked: Dictionary) -> Dictionary:
	var build := PurrBuild.new()
	var ok := build.run(asked.full)
	return {"ok": ok, "said": build.diagnostics, "output": build.output if not ok else ""}
