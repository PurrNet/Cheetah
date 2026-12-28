## Make Simulated from a terminal, at the project's folder:
##     godot --headless --script res://addons/purr/build/port.gd -- player.gd enemies
## It shows what would change in the scripts and folders named, and writes it with `--write`. It ends with 0 where nothing is
## left to do, 3 where it ported everything, 4 where something is left for you, 1 where a script couldn't be written, and 2
## for a mistake in the command. `--json` says the same as data.
extends SceneTree

const Port = preload("res://addons/purr/build/purr_port.gd")


func _initialize() -> void:
	quit(_run(OS.get_cmdline_user_args()))


func _run(args: PackedStringArray) -> int:
	var paths := PackedStringArray()
	for arg in args:
		if arg.begins_with("--"):
			if not arg in ["--write", "--json"]:
				printerr("Purr: there is no `%s`. Name scripts or folders, with --write to write the changes and --json for data." % arg)
				return 2
			continue
		var path := ProjectSettings.localize_path(arg) if arg.is_absolute_path() else "res://" + arg.replace("\\", "/").trim_prefix("./")
		if not FileAccess.file_exists(path) and not DirAccess.dir_exists_absolute(path):
			printerr("Purr: there is no %s in this project." % arg)
			return 2
		paths.append(path)
	if paths.is_empty():
		printerr("Purr: name the scripts or folders to make simulated, e.g. `-- player.gd enemies`. Nothing is written without --write.")
		return 2
	var port: Port = Port.of_project(paths)
	var changed: PackedStringArray = port.changed()
	var unwritten: PackedStringArray = port.write() if args.has("--write") else PackedStringArray()
	if args.has("--json"):
		var files := []
		for path in changed:
			files.append({"path": path, "why": port.ported.get(path, ""), "text": port.texts[path], "written": args.has("--write") and not unwritten.has(path)})
		print(JSON.stringify({"files": files, "check": port.notes, "left": port.left, "skipped": port.skipped}, "  "))
	else:
		for path in changed:
			print("%s%s" % [path, "" if port.ported.get(path, "") == "" else "   " + port.ported[path]])
			for row: Array in port.diff(path):
				print("  line %s" % row[1] if row[0] == "@" else "%s %s" % row)
			print("")
		_list("Stays as it is", port.skipped, "why")
		_list("Check these", port.notes, "text")
		_list("Left for you", port.left, "text")
	for path in unwritten:
		printerr("Purr: %s couldn't be written, or changed meanwhile. Run this again." % path)
	if not unwritten.is_empty():
		return 1
	return 4 if not port.left.is_empty() else 3 if not changed.is_empty() else 0


func _list(title: String, rows: Array, key: String) -> void:
	if rows.is_empty():
		return
	print(title + ":")
	for row: Dictionary in rows:
		print("  %s%s  %s" % [row.path, ":%d" % row.line if row.has("line") else "", row[key]])
	print("")
