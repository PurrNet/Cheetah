## A dedicated server built by purr alone (Project > Tools > Cheetah: Build Dedicated Server...):
## the demo's match built as a server program, which this Godot game joins on this machine (127.0.0.1) as a player
## would, and plays: its body is there, its ticks are confirmed by the server, and nothing was sent again.
## `-- <program>`: where the server is built (no extension), a folder the test owns.
extends SceneTree

const PORT := 45937
const LIMIT_MS := 90000

var server_pid := -1
var program := ""
var phase := 0
var at := 0


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() != 1:
		_finish("FAIL: server2d.gd takes where to build the server: -- <program>")
		return
	program = args[0]
	var build := PurrBuild.new()
	var started := Time.get_ticks_msec()
	if not build.run(true, false, program):   # debug, as the Play build this game runs: release is an export's
		var said := build.output.strip_edges()
		for d in build.diagnostics:
			said += "\n" + str(d)
		_finish("FAIL: the dedicated server didn't build:\n" + said)
		return
	var exe := program + (".exe" if OS.get_name() == "Windows" else "")
	if not FileAccess.file_exists(exe):
		_finish("FAIL: purr said it built the server, and there's no %s" % exe)
		return
	print("--- server: built in %d ms" % (Time.get_ticks_msec() - started))
	# PURR_HIDDEN, which the test runs with, binds it to 127.0.0.1 alone; --frames ends it if this test doesn't
	server_pid = OS.create_process(exe, ["--anonymous", "--udp-only", "--port", str(PORT), "--frames", "60000"])
	if server_pid <= 0:
		_finish("FAIL: couldn't start " + exe)
		return
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	if phase < 0:
		return true
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if Time.get_ticks_msec() > LIMIT_MS:
		return _finish("FAIL: no match on the dedicated server in %d s: phase %d, status %s" % [LIMIT_MS / 1000, phase,
			runner.status if runner else {}])
	if runner and runner.error != "":
		return _finish("FAIL: " + runner.error)
	if runner == null or runner.packet == null:
		return false
	var status: Dictionary = runner.status
	match phase:
		0:
			# Match 0: the server makes a match, and this machine is its first player
			if not runner.request(PurrRunner.Request.CONNECT, "127.0.0.1/0", PORT):
				return _finish("FAIL: the runner couldn't ask to connect: the error above says why")
			phase = 1
		1:
			if status.get("server", false) or int(status.get("state", 0)) != 2:
				return false
			at = int(status.get("verified_tick", 0))
			phase = 2
		2:
			var verified := int(status.get("verified_tick", 0))
			if verified < at + 60:
				return false
			var mine: Array = Simulated.find_all(Player).filter(func(b: Player) -> bool: return b.is_owner)
			if mine.size() != 1:
				return _finish("FAIL: %d bodies of this machine's on the dedicated server's match" % mine.size())
			if int(status.get("resyncs", 0)) != 0 or int(status.get("world_resends", 0)) != 0:
				return _finish("FAIL: the server sent its world again: %s" % status)
			print("--- server: joined match %s, %d ticks confirmed by the server, no resync" % [status.get("room", "?"), verified - at])
			return _finish("")
	return false


func _finish(failure: String) -> bool:
	if server_pid > 0:
		OS.kill(server_pid)
	phase = -1
	if failure != "":
		printerr(failure)
	quit(1 if failure != "" else 0)
	return true
