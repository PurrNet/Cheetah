## Tests PurrExport across Desktop, Android, iOS, and Web:
## - Platform detection, refusals (a desktop system purr doesn't build here, a CPU it builds for nowhere, 32-bit-only
##   Android), and Android ABI mapping
## - Linux PurrExport.stage_for(["linux", "x86_64"]) from any system, where the purr under test has Linux's files
## - Desktop PurrExport.stage() (a release build with the files a player loads and no more, which play_exported.gd then
##   runs), and before it one of a project with a package that links a library of its own, which a player has to bring
## - iOS PurrExport.stage_for(["ios", "arm64"]) (pure C sources, sources.txt with determinism flags, library.c, plist, godot.json)
## - Android PurrExport.stage_for(["android", "arm64"]) (staged libpurr_game.so when NDK is present, or clear NDK diagnostic)
## - Web PurrExport.inject_web_script() idempotency, PurrWebSimulation API/input packing, and stage_for(["web"])
extends SceneTree

const EXTRA := "res://libs/extra"


func _put(path: String, text: String) -> void:
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(path.get_base_dir()))
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


# A package with a library of its own: any of this system's does, so the one the last build left beside the game
func _add_package() -> String:
	_put("res://purr.packages", "./libs/extra\n")
	_put(EXTRA.path_join("purr.packages"), "package Extra\n")
	_put(EXTRA.path_join("extra.purr"), "namespace Extra;\n\nint Twice(int n)\n{\n    return n * 2;\n}\n")
	var from := ProjectSettings.globalize_path(PurrBuild.OUT.path_join("purr_embed.dll"))
	var err := DirAccess.copy_absolute(from, ProjectSettings.globalize_path(EXTRA.path_join("extra.dll")))
	return "" if err == OK else "can't copy %s (%s)" % [from, error_string(err)]


func _remove_package() -> void:
	for path in ["res://purr.packages", "res://Extra.purr.gd", EXTRA.path_join("purr.packages"), EXTRA.path_join("extra.purr"),
			EXTRA.path_join("extra.dll"), EXTRA, "res://libs"]:
		DirAccess.remove_absolute(ProjectSettings.globalize_path(path))


func _initialize() -> void:
	var failures := PackedStringArray()

	# 1. Platform detection & refusals
	if PurrExport.platform_of(PackedStringArray(["android", "arm64"])) != "android":
		failures.append("platform_of(android, arm64) should be android")
	if PurrExport.platform_of(PackedStringArray(["ios", "arm64"])) != "ios":
		failures.append("platform_of(ios, arm64) should be ios")
	if PurrExport.platform_of(PackedStringArray(["web"])) != "web":
		failures.append("platform_of(web) should be web")
	var here := str({"Windows": "windows", "Linux": "linux", "macOS": "macos"}.get(OS.get_name(), ""))
	if PurrExport.refusal(PackedStringArray([here])) != "":
		failures.append("same-OS desktop export (%s) was unexpectedly refused" % here)
	# The other desktop systems: Linux from all of them, the rest only on their own machines, the refusal saying which
	for other in ["windows", "linux", "macos"]:
		var said := PurrExport.refusal(PackedStringArray([other]))
		if other == here or other == "linux":
			if said != "":
				failures.append("%s export from %s was unexpectedly refused: %s" % [other, here, said])
		elif not ("Export it on a %s machine" % PurrExport.SYSTEMS[other] in said and "Linux" in said):
			failures.append("%s export from %s should be refused, saying where it's done and what this one does, got: '%s'" % [other, here, said])
	# A CPU purr builds no game for: the preset's own architecture, refused with the one to pick
	var ours := ["universal", "arm64", "x86_64"] if here == "macos" else ["x86_64"]
	for cpu in ["universal", "x86_64", "x86_32", "arm64", "arm32"]:
		var said := PurrExport.refusal(PackedStringArray([here, cpu]))
		if cpu in ours and said != "":
			failures.append("%s %s export was unexpectedly refused: %s" % [here, cpu, said])
		elif not cpu in ours and not (cpu in said and "Architecture to %s" % ours[0] in said):
			failures.append("%s %s export should be refused naming %s, got: '%s'" % [here, cpu, ours[0], said])

	# 2. Android refusals & ABI mapping
	if PurrExport.refusal(PackedStringArray(["android", "arm64"])) != "":
		failures.append("Android arm64 export was unexpectedly refused: " + PurrExport.refusal(PackedStringArray(["android", "arm64"])))
	if PurrExport.refusal(PackedStringArray(["android", "x86_64"])) != "":
		failures.append("Android x86_64 export was unexpectedly refused")
	var arm32_refused := PurrExport.refusal(PackedStringArray(["android", "armeabi-v7a"]))
	if arm32_refused == "" or not ("arm64" in arm32_refused and "x86_64" in arm32_refused):
		failures.append("Android armeabi-v7a-only export should be refused naming arm64 and x86_64, got: '%s'" % arm32_refused)
	if Array(PurrExport.android_abis(PackedStringArray(["android", "arm64"]))) != ["arm64-v8a"]:
		failures.append("android_abis([android, arm64]) mismatch")
	if Array(PurrExport.android_abis(PackedStringArray(["android", "x86_64"]))) != ["x86_64"]:
		failures.append("android_abis([android, x86_64]) mismatch")
	if Array(PurrExport.android_abis(PackedStringArray(["android", "arm64", "x86_64"]))) != ["arm64-v8a", "x86_64"]:
		failures.append("android_abis([android, arm64, x86_64]) mismatch")
	if Array(PurrExport.android_abis(PackedStringArray(["android"]))) != ["arm64-v8a"]:
		failures.append("android_abis([android]) should default to [arm64-v8a]")
	if not PurrExport.android_abis(PackedStringArray(["android", "armeabi-v7a"])).is_empty():
		failures.append("android_abis([android, armeabi-v7a]) should be empty")

	# 3. iOS and Web accepted by refusal()
	if PurrExport.refusal(PackedStringArray(["ios", "arm64"])) != "":
		failures.append("iOS arm64 export was unexpectedly refused: " + PurrExport.refusal(PackedStringArray(["ios", "arm64"])))
	if PurrExport.refusal(PackedStringArray(["web"])) != "":
		failures.append("Web export was unexpectedly refused: " + PurrExport.refusal(PackedStringArray(["web"])))

	# 4. Linux from another system, where the purr under test has Linux's files; without them it says what's missing
	if here != "linux":
		var linux := PurrExport.stage_for(PackedStringArray(["linux", "x86_64"]))
		if linux.error != "":
			if "can't build Linux games" in linux.error:
				print("linux stage_for (a purr without Linux's files): reported cleanly")
			else:
				failures.append("Linux stage_for failed: " + str(linux.error))
		else:
			var files := Array(DirAccess.get_files_at(linux.folder))
			files.sort()
			for w in ["game.so", "libpurr_embed.so", "made-by"]:
				if not w in files:
					failures.append("the staged Linux export lacks %s: it has %s" % [w, ", ".join(files)])
				elif w.ends_with(".so") and FileAccess.get_file_as_bytes(str(linux.folder).path_join(w)).slice(0, 4) != PackedByteArray([0x7f, 0x45, 0x4c, 0x46]):
					failures.append("the staged Linux export's %s isn't a Linux library" % w)
			for f in files:
				if f.ends_with(".dll") or f.ends_with(".dylib"):
					failures.append("the staged Linux export has %s, another system's" % f)
			print("linux staged: %s" % ", ".join(files))

	# 5. Desktop stage(), first with a package that links a library: purr copies it beside the game it builds, and the
	# game doesn't start without it. Windows alone: elsewhere a library is linked by the name it was built with
	if here == "windows":
		var wrong := _add_package()
		var with_library := PurrExport.stage() if wrong == "" else {"folder": "", "error": wrong}
		if with_library.error != "":
			failures.append("staging with a package's library failed: " + str(with_library.error))
		elif not "extra.dll" in DirAccess.get_files_at(with_library.folder):
			failures.append("the staged export lacks extra.dll, which a package links: it has %s" % ", ".join(DirAccess.get_files_at(with_library.folder)))
		_remove_package()

	# Then as the project is, which leaves none of it: the folder play_exported.gd runs next
	var staged := PurrExport.stage()
	if staged.error != "":
		failures.append(staged.error)
	else:
		var files := PurrExport._beside(staged.folder)
		files.sort()
		var ext: String = {"Windows": "dll", "macOS": "dylib"}.get(OS.get_name(), "so")
		if not FileAccess.file_exists(str(staged.bundled_files.get("godot.json", ""))):
			failures.append("the staged export has no godot.json for its pack")
		var want := ["made-by", "game." + ext, ("purr_embed.%s" if ext == "dll" else "libpurr_embed.%s") % ext]
		for w in want:
			if not w in files:
				failures.append("the staged export lacks %s: it has %s" % [w, ", ".join(files)])
		for f in files:
			if not f in want and f != "pack":
				failures.append("the staged export has %s, which an exported game doesn't load" % f)
		# What Windows' signtool signs none of goes apart from the libraries, all of it
		var wrong := PurrExport._apart(staged.folder)
		var apart := Array(DirAccess.get_files_at(ProjectSettings.globalize_path(PurrExport.WINDOWS_DATA)))
		if wrong != "" or apart.any(func(f: String) -> bool: return f.ends_with(".dll")) or files.any(func(f: String) -> bool: return not f.ends_with(".dll") and not f in apart):
			failures.append("a Windows export's files beside its libraries: %s%s, of %s" % [wrong, ", ".join(apart), ", ".join(files)])
		# An export has it in its pack, and the player run next has none
		DirAccess.copy_absolute(str(staged.bundled_files["godot.json"]), str(staged.folder).path_join("godot.json"))
		if failures.is_empty():
			print("desktop staged: %s in %s" % [", ".join(files), staged.folder])

	# 6. iOS stage_for(["ios", "arm64"]): writes pure C sources with no Mac/Xcode required
	var ios_staged := PurrExport.stage_for(PackedStringArray(["ios", "arm64"]))
	if ios_staged.error != "":
		failures.append("iOS stage_for failed: " + str(ios_staged.error))
	else:
		var manifest_path := str(ios_staged.get("sources_manifest", ""))
		if not FileAccess.file_exists(manifest_path):
			failures.append("iOS stage_for missing sources.txt at " + manifest_path)
		else:
			var manifest := FileAccess.get_file_as_string(manifest_path)
			if not manifest.begins_with("purr sources 1"):
				failures.append("iOS sources.txt does not start with 'purr sources 1'")
			for req in ["framework\tSecurity", "framework\tCoreFoundation", "game/library.c", "-fno-fast-math", "-ffp-contract=off"]:
				if not (req in manifest):
					failures.append("iOS sources.txt missing '%s'" % req)
		var lib_c := str(ios_staged.get("sources_dir", "")).path_join("game/library.c")
		if not FileAccess.file_exists(lib_c) or not ("purr_host_library" in FileAccess.get_file_as_string(lib_c)):
			failures.append("iOS generated library.c missing purr_host_library at " + lib_c)
		var ios_bundled: Dictionary = ios_staged.get("bundled_files", {})
		for bname in ["godot.json", "made-by", "schema.json"]:
			if not ios_bundled.has(bname) or not FileAccess.file_exists(str(ios_bundled[bname])):
				failures.append("iOS bundled_files missing %s" % bname)
		if not ("NSLocalNetworkUsageDescription" in str(ios_staged.get("plist", ""))):
			failures.append("iOS plist snippet missing NSLocalNetworkUsageDescription")
		print("ios staged: manifest=%s bundled=%s" % [manifest_path, ", ".join(ios_bundled.keys())])

	# 7. Android stage_for(["android", "arm64"]): builds libpurr_game.so with NDK, or reports clear NDK error without it
	var android_staged := PurrExport.stage_for(PackedStringArray(["android", "arm64"]))
	if android_staged.error == "":
		var sos: Array = android_staged.get("shared_objects", [])
		var found_game := false
		for item in sos:
			var so: Dictionary = item
			if str(so.path).ends_with("libpurr_game.so") and FileAccess.file_exists(str(so.path)):
				found_game = true
		if not found_game:
			failures.append("Android stage_for succeeded without libpurr_game.so in shared_objects")
		var ab: Dictionary = android_staged.get("bundled_files", {})
		if not ab.has("godot.json") or not ab.has("made-by"):
			failures.append("Android bundled_files missing godot.json or made-by")
		print("android staged: %d shared objects" % sos.size())
	else:
		var aerr := str(android_staged.error)
		if not ("NDK" in aerr or "android" in aerr.to_lower()):
			failures.append("Android stage_for returned unexpected error: " + aerr)
		else:
			print("android stage_for (no NDK installed): reported cleanly")

	# ...which says to accept Google's license in the preset, where purr's own message names a variable
	if PurrExport._android_variables(true).get("PURR_ACCEPT_ANDROID_LICENSE") != "1" or PurrExport._android_variables(false).has("PURR_ACCEPT_ANDROID_LICENSE"):
		failures.append("only a preset that accepts the Android license should tell purr so")
	var without_ndk := PurrBuild.new()
	without_ndk.diagnostics.append({"file": "", "line": 0, "col": 0, "severity": "error", "code": "", "message": "Purr: no NDK",
		"notes": ["to accept the license, set PURR_ACCEPT_ANDROID_LICENSE=1", "another"]})
	var without_ndk_said := PurrExport._build_error(without_ndk)
	if not without_ndk_said.ends_with("error: Purr: no NDK\n    note: %s\n    note: another" % PurrExport.LICENSE_NOTE):
		failures.append("an Android export with no NDK should say how to accept the license in the preset, and said: " + without_ndk_said)

	# 8. Web script injection + PurrWebSimulation bridge + stage_for(["web"])
	var sample_html := "<!DOCTYPE html><html><head><title>Test</title></head><body></body></html>"
	var injected := PurrExport.inject_web_script(sample_html)
	if not ("<script src=\"purr-game.js\"></script>\n</head>" in injected):
		failures.append("inject_web_script failed to insert script before </head>: " + injected)
	var injected_twice := PurrExport.inject_web_script(injected)
	if injected_twice != injected:
		failures.append("inject_web_script is not idempotent")
	if PurrExport.inject_web_script("<html><body>no head</body></html>") != "":
		failures.append("inject_web_script should return empty string when </head> is missing")

	var web_sim := PurrWebSimulation.new()
	if not web_sim.exported():
		failures.append("PurrWebSimulation.exported() should be true")
	if web_sim.abi() != PurrWebSimulation.EMBED_ABI:
		failures.append("PurrWebSimulation.abi() mismatch")
	if web_sim.is_running():
		failures.append("PurrWebSimulation.is_running() should be false before open()")
	if not web_sim.input_key(KEY_W, 0, true):
		failures.append("PurrWebSimulation.input_key(KEY_W) should return true")
	# Let go of again before the frame: pressed in it all the same, as the mouse's button and the pad's (purr_embed_input)
	web_sim.input_key(KEY_W, 0, false)
	web_sim.input_mouse_press(MOUSE_BUTTON_RIGHT)
	web_sim.input_pad_press(JOY_BUTTON_X)
	var said: PackedByteArray = web_sim._input
	var pressed := [said[22 >> 3], said[724 + (22 >> 3)], said.decode_u32(740), said.decode_u32(744)]
	if said.size() != 748 or pressed != [0, 1 << (22 & 7), 1 << 1, 1 << 2]:
		failures.append("PurrWebSimulation should say W, the right mouse button and the pad's X were pressed, none held: %s of %d bytes" % [pressed, said.size()])
	web_sim.input_mouse(100.0, 200.0, 1, false)
	web_sim.input_motion(1.0, -2.0, 0.0, 1.0)
	web_sim.input_text(65)
	web_sim.input_axes(0.5, -0.5)
	if web_sim.open("res://.purr-export", PackedStringArray(), 0, ""):
		failures.append("PurrWebSimulation.open() should fail outside web runtime")
	elif web_sim.last_error() == "":
		failures.append("PurrWebSimulation.open() failure should populate last_error()")
	web_sim.free()

	var web_staged := PurrExport.stage_for(PackedStringArray(["web"]))
	if web_staged.error == "":
		var js_path := str(web_staged.get("web_script", ""))
		if not FileAccess.file_exists(js_path):
			failures.append("Web stage_for missing purr-game.js at " + js_path)
		var wb: Dictionary = web_staged.get("bundled_files", {})
		if not wb.has("godot.json") or not wb.has("made-by"):
			failures.append("Web bundled_files missing godot.json or made-by")
		print("web staged: %s" % js_path)
	else:
		var werr := str(web_staged.error)
		if not ("web" in werr.to_lower() or "wasi" in werr.to_lower() or "wasm" in werr.to_lower()):
			failures.append("Web stage_for returned unexpected error: " + werr)
		else:
			print("web stage_for (no web/wasi runtime installed): reported cleanly")

	for f in failures:
		printerr("FAIL: " + f)
	quit(0 if failures.is_empty() else 1)
