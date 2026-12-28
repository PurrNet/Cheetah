## A dedicated server of the playground (it has no Godot), with the game's authenticator in a program beside it: built,
## started on 127.0.0.1 and joined by this Godot with words it doesn't let in, then with the one it does.
## `-- <program>`: where the server is built (no extension), a folder the test owns. Built again with an authenticator that
## can't start, the build says so and no file names the program. Built from a project that names no authenticator after
## (a GDScript one: the setting), its older program is gone.
## `-- <program> <node> <tools/on_linux.mjs>`: the same with the server built for Linux, and run there.
extends "auth_joins.gd"

const PORT := 45957

var server_pid := -1
var over := false
var program := ""
var on_linux := PackedStringArray()   # Node and the script that run a Linux server, where this is that


func _initialize() -> void:
	crash = "The server couldn't check this player. Try again."
	program = OS.get_cmdline_user_args()[0]
	on_linux = OS.get_cmdline_user_args().slice(1)
	if not _build():
		return
	var game := program + ".auth/game/"
	var csharp := not ResourceLoader.exists(SCRIPT)
	for needed in ["DemoCSharp.dll", "PurrNet.Cheetah.Godot.Api.dll"] if csharp else ["tests/auth/door_auth.gd", "tests/auth/door_ticket.gd", "tests/auth/door_paper.gd", "tests/auth/doorman.gd",
			"tests/auth/door.json", "addons/purr/runtime/purr_authenticator_server.gd", "project.godot"]:
		if not FileAccess.file_exists(game + needed):
			fail("%s isn't beside the server, and the authenticator reaches it" % needed)
			return
	for not_needed in ["tests/auth/auth_server.gd", "playground.tscn", "addons/purr/build/purr_build.gd", "addons/purr/purr.gdextension"]:
		if FileAccess.file_exists(game + not_needed):
			fail("%s is beside the server, and the authenticator doesn't reach it" % not_needed)
			return
	var exe := program + (".exe" if OS.get_name() == "Windows" else "")
	# It doesn't let anyone in by itself: the authenticator is what does (no --anonymous)
	if on_linux.is_empty():
		server_pid = OS.create_process(exe, ["--udp-only", "--port", str(PORT), "--frames", "60000"])
	else:
		starts_until = Time.get_ticks_msec() + 60000
		server_pid = OS.create_process(on_linux[0], [on_linux[1], "--serve", program, str(PORT), "--udp-only", "--frames", "120000"])
	if server_pid <= 0:
		fail("couldn't start " + exe)
		return
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _build() -> bool:
	var said := _built()
	return said == "" or not fail("the dedicated server didn't build:\n" + said)


# "", or why it wasn't
func _built() -> String:
	var build := PurrBuild.new()
	if build.run(true, false, program, "" if on_linux.is_empty() else "linux"):   # debug, as the Play build this game runs
		return ""
	var said := build.output.strip_edges()
	for d in build.diagnostics:
		said += "\n" + str(d.message)
	return "it says nothing" if said == "" else said


# An authenticator that needs a key this machine hasn't
func _shut() -> bool:
	OS.set_environment("DOOR_SHUT", "the door's key isn't here")
	var build := PurrBuild.new()
	var built := build.run(true, false, program, "")
	OS.unset_environment("DOOR_SHUT")
	var said := build.diagnostics.filter(func(d: Dictionary) -> bool: return d.severity == "warning" and d.message.contains("doesn't start here"))
	if not built or said.size() != 1 or not said[0].message.contains("the door's key isn't here"):
		return fail("a server whose authenticator can't start here is built with a warning, and said: %s" % str(build.diagnostics))
	if not FileAccess.file_exists(program + ".authenticator"):
		return fail("a server whose authenticator can't start here has no file that names it, and may start elsewhere")
	return false


# Windows keeps the files of a program that's ending for a moment
func _freed() -> void:
	var until := Time.get_ticks_msec() + 10000
	for file in DirAccess.get_files_at(program + ".auth"):
		while file.ends_with(".exe") and Time.get_ticks_msec() < until and FileAccess.open(program + ".auth/" + file, FileAccess.READ_WRITE) == null:
			OS.delay_msec(20)


func join(_runner: PurrRunner) -> bool:
	return Session.connect_to("127.0.0.1/0", PORT)


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if over or runner == null or current_scene == null or runner.packet == null:
		return over
	if runner.error != "":
		return fail(runner.error)
	if not joins(runner) or over:
		return over
	_end()
	if not on_linux.is_empty():
		return _done()
	_freed()
	if _shut():
		return true
	if not ResourceLoader.exists(SCRIPT):
		return _done()
	ProjectSettings.set_setting(PurrAuthentication.SETTING, "")
	if not _build():
		return true
	if DirAccess.dir_exists_absolute(program + ".auth") or FileAccess.file_exists(program + ".authenticator"):
		return fail("a server built from a project that names no authenticator still has one beside it")
	return _done()


func _end() -> void:
	OS.kill(server_pid)
	server_pid = -1
	if not on_linux.is_empty():
		OS.execute(on_linux[0], [on_linux[1], "--end", str(PORT)])


func _done() -> bool:
	over = true
	print("ok: the dedicated server's check let in who it should, as one player, and the others read why")
	quit(0)
	return true


func fail(message: String) -> bool:
	over = true
	if server_pid > 0:
		OS.kill(server_pid)
	printerr("FAIL: " + message)
	quit(1)
	return true
