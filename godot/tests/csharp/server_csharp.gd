## Live dedicated server test on DemoCSharp: builds a native server via PurrBuild.run(true, false, program),
## starts it on 127.0.0.1 (--anonymous --udp-only), connects from Godot 4 .NET client, and verifies
## 60 confirmed ticks, 1 owned C# Player body, and 0 resyncs.
extends SceneTree

const PORT := 45939
const LIMIT_MS := 90000

var server_pid := -1
var program := ""
var phase := 0
var at := 0
var helper: Node


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() != 1:
		_finish("FAIL: server_csharp.gd requires -- <server_output_path>")
		return
	program = args[0]
	var build := PurrBuild.new()
	var started := Time.get_ticks_msec()
	if not build.run(true, false, program):
		var said := build.output.strip_edges()
		for d in build.diagnostics:
			said += "\n" + str(d)
		_finish("FAIL: C# dedicated server build failed:\n" + said)
		return
	var exe := program + (".exe" if OS.get_name() == "Windows" else "")
	if not FileAccess.file_exists(exe):
		_finish("FAIL: server binary not found at " + exe)
		return
	print("C# server: built in %d ms" % (Time.get_ticks_msec() - started))
	server_pid = OS.create_process(exe, ["--anonymous", "--udp-only", "--port", str(PORT), "--frames", "60000"])
	if server_pid <= 0:
		_finish("FAIL: couldn't launch server " + exe)
		return
	var hscript = load("res://tests/csharp/CSharpTestHelper.cs")
	if hscript != null:
		helper = Node.new()
		helper.set_script(hscript)
		root.add_child(helper)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	if phase < 0:
		return true
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if Time.get_ticks_msec() > LIMIT_MS:
		return _finish("FAIL: C# dedicated server test timed out after %d s (phase=%d, status=%s)" % [
			LIMIT_MS / 1000, phase, str(runner.status if runner else {})])
	if runner and runner.error != "":
		return _finish("FAIL: " + runner.error)
	if runner == null or runner.packet == null:
		return false

	var status: Dictionary = runner.status
	match phase:
		0:
			if not runner.request(PurrRunner.Request.CONNECT, "127.0.0.1/0", PORT):
				return _finish("FAIL: runner.request(CONNECT) failed")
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
			var mine := int(helper.call("OwnerPlayerCount")) if helper != null else 0
			if mine != 1:
				return _finish("FAIL: expected 1 owned C# Player on dedicated server, got %d" % mine)
			if int(status.get("resyncs", 0)) != 0 or int(status.get("world_resends", 0)) != 0:
				return _finish("FAIL: dedicated server resynced: " + str(status))
			print("ok: C# dedicated server: joined match %s, %d ticks confirmed, 1 owned player, 0 resyncs" % [
				str(status.get("room", "?")), verified - at])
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
