## A `dotnet` of another CPU than the archive's (an Arm Windows' own, beside an x64 purr) refuses the purr-cs.dll that's
## compiled ahead, and the game's C# is lowered by the one in purr-cs-any instead, the same. The refusal is had on any
## machine by a copy whose file header names another CPU.
extends SceneTree


func _initialize() -> void:
	quit(0 if _lowers() else 1)


func _lowers() -> bool:
	var purr := OS.get_environment("PURR")
	var there := PurrBuildCSharp.find_purr_cs(purr)
	var beside := there.get_base_dir()
	var here := ProjectSettings.globalize_path("res://.godot/other_dotnet")
	if not _copied(beside.path_join("purr-cs-any"), here.path_join("purr-cs-any")):
		printerr("FAIL: no purr-cs-any in %s, or it couldn't be copied" % beside)
		return false
	for file in ["purr-cs.runtimeconfig.json", "purr-cs.deps.json"]:
		DirAccess.copy_absolute(beside.path_join(file), here.path_join(file))
	var bytes := FileAccess.get_file_as_bytes(there)
	# IMAGE_FILE_HEADER.Machine, after the "PE\0\0" the file's word at 0x3c says the place of: IMAGE_FILE_MACHINE_ARMNT,
	# which no .NET a game is made with runs on
	bytes.encode_u16(bytes.decode_u32(0x3c) + 4, 0x01c4)
	var other := here.path_join("purr-cs.dll")
	var f := FileAccess.open(other, FileAccess.WRITE)
	f.store_buffer(bytes)
	f.close()
	var said := []
	if OS.execute("dotnet", [other, "--help"], said, true) == 0 or not "".join(said).contains("Could not load file or assembly 'purr-cs"):
		printerr("FAIL: a purr-cs.dll of another CPU was to be refused, as the addon looks for: " + "".join(said))
		return false
	var texts := PackedStringArray()
	for purr_cs in [there, other]:
		var build := PurrBuildCSharp.new()
		var out := "res://.godot/other_dotnet/" + ("ahead" if purr_cs == there else "any")
		if not build.compile_scripts(purr_cs, purr, out, out):
			printerr("FAIL: %s lowered nothing: %s" % [purr_cs, build.diagnostics])
			return false
		texts.append(FileAccess.get_file_as_string(out.path_join("game.purr")))
	if texts[0] == "" or texts[0] != texts[1]:
		printerr("FAIL: the two lowered the game's C# otherwise")
		return false
	print("ok: a dotnet of another CPU lowers the C# with purr-cs-any's purr-cs.dll, the same")
	return true


func _copied(from: String, to: String) -> bool:
	if DirAccess.make_dir_recursive_absolute(to) != OK or not DirAccess.dir_exists_absolute(from):
		return false
	for file in DirAccess.get_files_at(from):
		if DirAccess.copy_absolute(from.path_join(file), to.path_join(file)) != OK:
			return false
	for dir in DirAccess.get_directories_at(from):
		if not _copied(from.path_join(dir), to.path_join(dir)):
			return false
	return true
