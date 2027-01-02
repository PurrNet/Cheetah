## Live 2-process Godot 4 .NET multiplayer test on DemoCSharp (host + client):
## - Loopback UDP with LAN discovery (`godot_network = true`, `127.0.0.1`)
## - Local PurrLay relay (`-- relay <node> <relay_local.mjs> <relay.mjs> <port>` + optional `migrate`)
## Verifies both C# Player bodies spawn, client D movement replicates to host, host Arena.Restart() [Command]
## replicates to client ([On<Restarted>, Local] + View(() => ...)), and ticks stay verified with 0 resyncs. The packets
## the client sends beside the match, C#'s and GDScript's, come back to it (PacketsTalk.cs). Of the hunters and the banners
## the client predicts the ones [ShouldPredict] says yes to for its player, and no other (Hunter.cs, Banner.cs).
extends SceneTree

const PORT := 45881
const RESULT := "user://net_cs_client.json"
const READY := "user://net_cs_client_ready"
const LIMIT_MS := 60000
const Client := preload("res://tests/csharp/net_client_csharp.gd")

var migrate := false
var left_match := false
var opened := false
var client := -1
var client_start := 0.0
var client_moved := 0.0
var sent_restart := false
var restart_at := -1
var result := {}
var relay := []
var relay_pid := -1
var relay_up := false
var probe: StreamPeerTCP
var helper: Node


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() >= 5 and args[0] == "relay":
		relay = args.slice(1, 5)
		ProjectSettings.set_setting(PurrRunner.HOSTING_SETTING, 0)   # The rooms here are Player Hosted ones
		migrate = args.size() > 5 and args[5] == "migrate"
		relay_pid = OS.create_process(relay[0], [relay[1], relay[2], relay[3]])
		if relay_pid < 0:
			printerr("FAIL: C# host: couldn't start relay with %s" % relay[0])
			quit(1)
			return
	var hscript = load("res://tests/csharp/CSharpTestHelper.cs")
	if hscript != null:
		helper = Node.new()
		helper.set_script(hscript)
		root.add_child(helper)
	var talk: Node = load("res://tests/csharp/PacketsTalk.cs").new()
	root.add_child(talk)
	talk.call("HearAsHost")
	Session.subscribe(NetPacket, func(sender: int, packet: NetPacket) -> void: Session.send_packet(packet, sender))
	DirAccess.remove_absolute(ProjectSettings.globalize_path(RESULT))
	DirAccess.remove_absolute(ProjectSettings.globalize_path(READY))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _finish(["C# host runner failed: " + runner.error])

	if not relay.is_empty() and not relay_up:
		if probe == null:
			probe = StreamPeerTCP.new()
			probe.connect_to_host("127.0.0.1", int(relay[3]))
		probe.poll()
		match probe.get_status():
			StreamPeerTCP.STATUS_CONNECTED:
				relay_up = true
				probe.disconnect_from_host()
			StreamPeerTCP.STATUS_ERROR, StreamPeerTCP.STATUS_NONE:
				probe = null
		if Time.get_ticks_msec() > 15000 and not relay_up:
			return _finish(["relay did not listen on 127.0.0.1:%s in 15 s" % relay[3]])

	if not opened and runner.simulation != null and runner.packet != null and runner.packet.tick > 5 and (relay.is_empty() or relay_up):
		runner.bind_address = "127.0.0.1"
		runner.godot_network = relay.is_empty()
		if not runner.request(PurrRunner.Request.OPEN, "", 0 if not relay.is_empty() else PORT):
			return _finish(["C# host could not open match"])
		opened = true

	if opened and client < 0 and runner.status.get("open", false) and runner.status.get("room", "") != "":
		var room: String = runner.status.room
		var tail := ([room, "relay"] + (["migrate"] if migrate else [])) if not relay.is_empty() else [str(PORT)]
		client = OS.create_process(OS.get_executable_path(), ["--headless", "--path",
			ProjectSettings.globalize_path("res://"), "--script", "res://tests/csharp/net_client_csharp.gd", "--"] + tail)
		if client < 0:
			return _finish(["couldn't start C# client Godot process"])
		print("C# host: open at %s, client started (pid %d)" % [room, client])

	current_scene.get_node("Camera").position.x = -5.0   # on the host's banner's side, and the client's on the other

	# Track remote client player movement (+X) and send Arena.Restart() once it has moved
	for p in _players(current_scene):
		if not bool(p.call("GetIsOwner")):
			if client_start == 0.0:
				client_start = p.global_position.x
			var delta_x := p.global_position.x - client_start
			if delta_x > client_moved:
				client_moved = delta_x

	if not migrate and not sent_restart and client_moved >= 1.0:
		var hud := current_scene.get_node_or_null("Hud")
		if hud != null:
			hud.call("OnRestartPressed")
			sent_restart = true
			restart_at = Time.get_ticks_msec()

	if migrate and client > 0:
		if not left_match and FileAccess.file_exists(READY):
			left_match = true
			if not runner.request(PurrRunner.Request.LEAVE):
				return _finish(["C# host could not leave match"])
		if FileAccess.file_exists(RESULT) and FileAccess.get_file_as_string(RESULT).ends_with("}"):   # (else it is being written)
			var r = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
			if typeof(r) == TYPE_DICTIONARY and r.get("done", false):
				var failures := []
				for f in r.get("failures", []):
					failures.append("client: " + str(f))
				if not left_match:
					failures.append("host: client finished before host left")
				return _finish(failures, "ok: C# host migration over relay: client took over, verified_tick=%d, resyncs=%d" % [
					int(r.get("verified_tick", 0)), int(r.get("resyncs", 0))])
		if Time.get_ticks_msec() > LIMIT_MS:
			return _finish(["C# migrate client timed out after %d ms (left=%s)" % [LIMIT_MS, str(left_match)]])
		return false

	if FileAccess.file_exists(RESULT) and FileAccess.get_file_as_string(RESULT).ends_with("}"):   # (else it is being written)
		var r = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
		if typeof(r) == TYPE_DICTIONARY and r.get("done", false):
			var failures := []
			for f in r.get("failures", []):
				failures.append("client: " + str(f))
			var total := int(helper.call("PlayerCount")) if helper != null else _players(current_scene).size()
			var mine := int(helper.call("OwnerPlayerCount")) if helper != null else 0
			if total != 2:
				failures.append("host: expected 2 C# Players, found %d" % total)
			if mine != 1:
				failures.append("host: expected 1 owned C# Player, found %d" % mine)
			if client_moved < 1.0:
				failures.append("host: client held D and moved %.2f on host" % client_moved)
			if not sent_restart:
				failures.append("host: Arena.Restart() command was never sent")
			var ages := Client.ages_of(current_scene)
			if ages.any(func(age: int) -> bool: return age != ages[0]):
				failures.append("host: it runs the match, so it has each hunter and banner as old as the others: %s" % [ages])
			if helper != null:
				var arena := current_scene.get_node("Arena")
				var failure := str(helper.call("TallyFailure", arena, int(r.get("player", 0)), true))
				if not failure.is_empty():
					failures.append("host: " + failure)
			var where := " over local PurrLay (%s)" % runner.status.get("room", "") if not relay.is_empty() else " over loopback UDP"
			return _finish(failures, "ok: C# 2-process multiplayer%s: verified_tick=%d, resyncs=%d, client moved +%.2f, Restart command replicated" % [
				where, int(r.get("verified_tick", 0)), int(r.get("resyncs", 0)), client_moved])

	if Time.get_ticks_msec() > LIMIT_MS:
		return _finish(["C# net test timed out after %d ms (host tick=%d, players=%d, moved=%.2f, sent_restart=%s)" % [
			LIMIT_MS, runner.packet.tick if runner.packet else 0, _players(current_scene).size(), client_moved, str(sent_restart)]])
	return false


func _players(scene: Node) -> Array[Node3D]:
	var out: Array[Node3D] = []
	for c in scene.get_children():
		if c is Node3D and c.has_method(&"GetIsOwner"):
			out.append(c as Node3D)
	return out


func _finish(failures: Array, ok := "") -> bool:
	if client > 0:
		OS.kill(client)
	if relay_pid > 0:
		OS.kill(relay_pid)
	if failures.is_empty():
		print(ok)
		quit(0)
	else:
		for f in failures:
			printerr("FAIL: " + f)
		quit(1)
	return true
