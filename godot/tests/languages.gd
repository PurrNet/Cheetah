## A project's languages (MODE=lower, in the demo's project, whose simulation is GDScript): simulated C# beside it is
## said, naming both sets of files, and not left out quietly; .purr libraries get bindings for each language the project
## has, and their components' nodes are in the simulation's; what's said where purr-cs isn't beside purr; and the runner of a script's run whose build failed stays quiet.
extends SceneTree

var _failed := 0


func _initialize() -> void:
	_mixed()
	_bindings()
	_missing_purr_cs()
	_quiet_runner.call_deferred()


func _check(what: String, ok: bool, said := "") -> void:
	if ok:
		print("ok: " + what)
	else:
		_failed += 1
		printerr("FAIL: %s%s" % [what, (": " + said) if said != "" else ""])


func _put(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _mixed() -> void:
	var build := PurrBuild.new()
	build.purr_path = OS.get_environment("PURR")
	var found := build.simulated_languages()
	_check("a GDScript game has no simulated C# and no mixing to say", found.cs.is_empty() and build.check_libraries() \
		and build.cs_build == null, build.shared.error)
	# A C# file that's simulated, beside the GDScript simulation (opus's minigolf, the other way around)
	_put("res://MixedSim.cs", "using Godot;\nusing PurrNet.Cheetah;\npublic partial class MixedSim : SimulatedIdentity { }\n")
	# ...and one that's plain (a HUD), which mixes freely
	_put("res://MixedHud.cs", "using Godot;\npublic partial class MixedHud : Control { }\n")
	found = build.simulated_languages()
	_check("the simulated C# is found, the plain C# isn't", found.cs == PackedStringArray(["res://MixedSim.cs"]), str(found.cs))
	_check("the simulated GDScript is found beside it", not found.gd.is_empty() and "res://player.gd" in found.gd, str(found.gd))
	var ok := build.check_libraries()
	var said := build.shared.error
	_check("a project simulated in both languages is refused, not built in one of them", not ok and build.cs_build == null, said)
	_check("...naming both sets of files and what to do", said.contains("res://MixedSim.cs") and said.contains("res://player.gd") \
		and said.contains("simulated GDScript") and said.contains("simulated C#") and said.contains("plain"), said)
	_check("...with no location of its own", not build.publish_libraries(false) and build.diagnostics.size() == 1 \
		and build.diagnostics[0].file == "" and build.diagnostics[0].message == said, str(build.diagnostics))
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://MixedSim.cs"))
	_check("a plain C# HUD beside the GDScript simulation builds", build.check_libraries() and build.cs_build == null, build.shared.error)
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://MixedHud.cs"))
	var many := PackedStringArray()
	for i in 8:
		many.append("res://s%d.gd" % i)
	var listed := PurrBuild.mixed_languages({"gd": many, "cs": PackedStringArray(["res://A.cs"])})
	_check("a long list is cut", listed.contains("res://s4.gd and 3 more") and not listed.contains("res://s5.gd"), listed)


func _bindings() -> void:
	var build := PurrBuild.new()
	var bindings: Dictionary = build._bindings()
	_check("a GDScript project's libraries get GDScript bindings alone", bindings.gd and not bindings.cs and not bindings.nodes, str(bindings))
	# A C# HUD over the GDScript simulation (astra's ctf): the .NET project's C# reaches the libraries too
	_put("res://Mixed.csproj", "<Project Sdk=\"Godot.NET.Sdk/4.7.2\" />\n")
	bindings = build._bindings()
	_check("a .NET project with GDScript of its own gets both bindings", bindings.gd and bindings.cs, str(bindings))
	_check("...and its .purr components' nodes are GDScript, as its simulation is", not bindings.nodes, str(bindings))
	bindings = build._bindings({"gd": PackedStringArray(), "cs": PackedStringArray()})
	_check("a .NET project with no simulated GDScript has them in C#", bindings.nodes and bindings.cs, str(bindings))
	# What purr wrote for them is no simulated script of the project's: alone it would make any project a C# one
	var folder := ProjectSettings.globalize_path(PurrSchema.NODES)
	DirAccess.make_dir_recursive_absolute(folder.path_join("Duel"))
	_put(PurrSchema.NODES.path_join("Duel/DuelPlayer.cs"), "using Godot;\nusing PurrNet.Cheetah;\npublic partial class DuelPlayer : SimulatedComponent { }\n")
	var found := build.simulated_languages()
	_check("a node purr wrote isn't the project's simulated C#", found.cs.is_empty() and "res://player.gd" in found.gd, str(found))
	DirAccess.remove_absolute(folder.path_join("Duel/DuelPlayer.cs"))
	DirAccess.remove_absolute(folder.path_join("Duel"))
	if DirAccess.get_files_at(PurrSchema.NODES).is_empty() and DirAccess.get_directories_at(PurrSchema.NODES).is_empty():
		DirAccess.remove_absolute(folder)
	DirAccess.remove_absolute(ProjectSettings.globalize_path("res://Mixed.csproj"))


func _missing_purr_cs() -> void:
	var said := PurrBuildCSharp.missing_purr_cs("C:/toolchains/purr/0.17.0/bin/purr.exe")
	_check("missing purr-cs says where it's looked for", said.contains("beside purr in C:/toolchains/purr/0.17.0/bin"), said)
	_check("...that every archive has it, and how to get one", said.contains("bin/purr-cs.dll") and said.contains("update the addon") \
		and said.contains("Purr CS Path") and said.contains("PURR_CS"), said)
	var build := PurrBuildCSharp.new()
	_check("...and a build without one says so", not build.compile_scripts("", "", "res://.godot/purr-missing", "res://.godot/purr-missing/src") \
		and build.diagnostics.size() == 1 and build.diagnostics[0].message.contains("isn't beside purr"), str(build.diagnostics))


func _quiet_runner() -> void:
	if not ClassDB.class_exists("PurrSimulation"):
		_check("the extension is loaded", false)
		quit(1)
		return
	var heard := []
	# A build that failed in this process said why: the runner has nothing to add
	Engine.set_meta(PurrBuild.FAILED_MARK, true)
	var runner: PurrRunner = load("res://addons/purr/runtime/purr_runner.gd").new()
	runner.build_folder = "res://.godot/no-build-here"
	runner.failed.connect(func(why: String) -> void: heard.append(why))
	root.add_child(runner)
	_check("after a failed build the runner stays quiet", heard.is_empty() and runner.error != "", str(heard))
	runner.queue_free()
	# ...where none failed, it says what's missing
	Engine.remove_meta(PurrBuild.FAILED_MARK)
	runner = load("res://addons/purr/runtime/purr_runner.gd").new()
	runner.build_folder = "res://.godot/no-build-here"
	runner.failed.connect(func(why: String) -> void: heard.append(why))
	root.add_child(runner)
	_check("with no build failed, the runner says the game isn't built", heard.size() == 1 and heard[0].contains("isn't built") and heard[0].contains("addons/purr/docs/testing.md"), str(heard))
	runner.queue_free()
	await process_frame
	quit(1 if _failed > 0 else 0)
