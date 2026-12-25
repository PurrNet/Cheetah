## Stages DemoCSharp for player export via PurrExport.stage() (release build) and checks all
## required staged files are present without editor-only files.
extends SceneTree


func _initialize() -> void:
	var failures := PackedStringArray()
	# For Linux, from another system
	if OS.get_name() != "Linux":
		var linux := PurrExport.stage_for(PackedStringArray(["linux", "x86_64"]))
		if linux.error == "":
			for w in ["game.so", "libpurr_embed.so", "godot.json", "made-by"]:
				if not FileAccess.file_exists(str(linux.folder).path_join(w)):
					failures.append("staged C# export for Linux is missing %s" % w)
			print("staged C# export for Linux: %s" % ", ".join(DirAccess.get_files_at(linux.folder)))
		elif not "can't build Linux games" in linux.error:
			failures.append("staged C# export for Linux: " + str(linux.error))
	var staged := PurrExport.stage()
	if staged.error != "":
		failures.append(staged.error)
	else:
		var files := Array(DirAccess.get_files_at(staged.folder))
		files.sort()
		var ext: String = {"Windows": "dll", "macOS": "dylib"}.get(OS.get_name(), "so")
		var want := ["godot.json", "made-by", "schema.json", "game." + ext, ("purr_embed.%s" if ext == "dll" else "libpurr_embed.%s") % ext]
		for w in want:
			if not w in files:
				failures.append("staged C# export missing %s (has %s)" % [w, ", ".join(files)])
		for f in files:
			if not f in want and f != "pack":
				failures.append("staged C# export contains unexpected file %s" % f)
		if failures.is_empty():
			print("ok: staged C# export: %s in %s" % [", ".join(files), staged.folder])
	for f in failures:
		printerr("FAIL: " + f)
	quit(0 if failures.is_empty() else 1)
