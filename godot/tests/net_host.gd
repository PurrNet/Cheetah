## Two machines in one match, on Godot's own UDP and this machine alone (127.0.0.1): this process opens the arena's
## match and starts a second Godot (net_client.gd) that finds it on the LAN, joins it and holds D. Each says what it saw: two bodies, one
## its own, the client's ticks confirmed by the server with no resync, and the client's body moving right on the host
## as its player steers it there. The packets the client sends beside the match come back to it alone.
## With `-- relay <node> <relay_local.mjs> <relay.mjs> <port>`, the same on Purr's own rooms (the runner's
## godot_network off): this process starts a relay on 127.0.0.1:<port> (PURR_RELAY names it, from run.cmake), opens a
## room once the relay takes connections, and the client joins the room's code.
## With `migrate` after them: this host leaves once the client plays, and the client must take the match over
## (net_client.gd says what it checks).
## `-- purrlay kill`: the same on PurrLay itself (the default network: the internet, so not a ctest), and the host's
## process is killed rather than leaving, as a crash would. Nobody is left to report: the client writes
## user://net_client.json, and whoever ran it reads it.
extends SceneTree

const PORT := 45871
const RESULT := "user://net_client.json"
const READY := "user://net_client_ready"
const LIMIT_MS := 60000

var migrate := false
var left_match := false
var purrlay_kill := false   # `-- purrlay kill`

var frames := 0
var opened := false
var client := -1
var client_start := 0.0
var client_moved := 0.0
var joined := []            # Simulated.player_joined, as this machine ran the tick
var joined_verified := []   # ...and its verified copy
var left := []              # Simulated.player_left
var told := []              # what Session's events said
var result := {}            # the client's, once it said it was done: then it's stopped, and the host waits for it to leave
var left_by := 0
var relay := []             # relay mode: [node, relay_local.mjs, relay.mjs, port]
var relay_pid := -1
var answered := false       # it sent a packet back in the last frame
var relay_up := false       # it took a connection
var probe: StreamPeerTCP
var first: CheetahMultiplayerPeer
var game := preload("res://tests/peer_game.gd").new()   # Godot's own @rpc beside the match (CheetahMultiplayerPeer)


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() == 2 and args[0] == "purrlay" and args[1] == "kill":
		purrlay_kill = true
		migrate = true
		relay = ["", "", "", "0"]   # Purr's rooms, on no relay of the test's
		relay_up = true
	elif args.size() >= 5 and args[0] == "relay":
		relay = args.slice(1, 5)
		migrate = args.size() > 5 and args[5] == "migrate"
		relay_pid = OS.create_process(relay[0], [relay[1], relay[2], relay[3]])
		if relay_pid < 0:
			printerr("FAIL: host: couldn't start the relay with %s" % relay[0])
			quit(1)
			return
	if not relay.is_empty():
		ProjectSettings.set_setting(PurrRunner.HOSTING_SETTING, 0)   # The rooms here are Player Hosted ones
	Simulated.local(Simulated.player_joined, func(p: int) -> void: joined.append(p))
	Simulated.verified(Simulated.player_joined, func(p: int) -> void: joined_verified.append(p))
	Simulated.local(Simulated.player_left, func(p: int) -> void: left.append(p))
	Session.player_joined.connect(func(p: int) -> void: told.append("joined %d of %d" % [p, Session.players.size()]))
	Session.player_left.connect(func(p: int) -> void: told.append("left %d of %d" % [p, Session.players.size()]))
	Session.room_changed.connect(func(room: String) -> void: told.append("room " + room))
	Session.subscribe(NetPacket, func(sender: int, packet: NetPacket) -> void: Session.send_packet(packet, sender))
	game.name = "PeerGame"
	root.add_child(game)
	set_multiplayer(SceneMultiplayer.new(), ^"/root/PeerGame/Spawns")
	first = CheetahMultiplayerPeer.new()   # The newer one takes its place, though it's still in use
	get_multiplayer(^"/root/PeerGame/Spawns").multiplayer_peer = first
	get_multiplayer().multiplayer_peer = CheetahMultiplayerPeer.new()
	DirAccess.remove_absolute(ProjectSettings.globalize_path(RESULT))
	DirAccess.remove_absolute(ProjectSettings.globalize_path(READY))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()
	Session.subscribe(NetPacket, func(_sender: int, _packet: NetPacket) -> void: answered = true)


func _process(_delta: float) -> bool:
	frames += 1
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	# An answer on Godot's UDP goes in the frame it's said in, though the match's own datagrams went before it
	if answered and relay.is_empty() and not runner.simulation.network_out().is_empty():
		return _finish(["host: a packet sent after the match's frame waited for the next one"])
	answered = false
	if runner.error != "":
		return _finish(["the host's runner failed: " + runner.error])
	# Relay mode: the relay is up once it takes a connection on its port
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
				probe = null   # not listening yet: again next frame
		if Time.get_ticks_msec() > 15000 and not relay_up:
			return _finish(["the relay didn't listen on 127.0.0.1:%s in 15 s" % relay[3]])
	if not opened and runner.simulation and runner.packet and runner.packet.tick > 5 and (relay.is_empty() or relay_up):
		runner.bind_address = "127.0.0.1"
		runner.godot_network = relay.is_empty()
		if not runner.request(PurrRunner.Request.OPEN, "", 0 if not relay.is_empty() else PORT):
			return _finish(["the host couldn't open its match: the error above says why"])
		opened = true
	# What Session.room says is what a player types to join: the address Godot's network listens on, or the room's code
	if opened and client < 0 and runner.status.get("open", false) and runner.status.get("room", "") != "":
		var room: String = runner.status.room
		if relay.is_empty() and room != "127.0.0.1:%d" % PORT:
			return _finish(["host: the room says \"%s\", and the match listens on 127.0.0.1:%d" % [room, PORT]])
		if not relay.is_empty() and ":" in room:
			return _finish(["host: on the relay the room should be a code to join, and says \"%s\"" % room])
		# On Godot's UDP the client is told nothing: it finds the host on the LAN
		var tail := ([room, "relay"] + (["migrate"] if migrate else [])) if not relay.is_empty() else ["find"]
		client = OS.create_process(OS.get_executable_path(), ["--headless", "--path",
			ProjectSettings.globalize_path("res://"), "--script", "res://tests/net_client.gd", "--"] + tail)
		if client < 0:
			return _finish(["couldn't start the second Godot"])
		print("host: open at %s, client started (pid %d)" % [runner.status.get("room", ""), client])
	# The client's body is the one that isn't this machine's
	for body: Player in Simulated.find_all(Player):
		if not body.is_owner:
			if client_start == 0.0:
				client_start = body.global_position.x
			client_moved = body.global_position.x - client_start
	# Migrate: this host leaves once the client plays, and the client's result is the test's
	if migrate and client > 0:
		if not left_match and FileAccess.file_exists(READY):
			left_match = true
			if purrlay_kill:
				print("host: the client plays: killing this host's process (pid %d)" % OS.get_process_id())
				OS.kill(OS.get_process_id())
				return true
			if not runner.request(PurrRunner.Request.LEAVE):
				return _finish(["host: couldn't leave its match: the error above says why"])
		if FileAccess.file_exists(RESULT):
			var r = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
			if typeof(r) == TYPE_DICTIONARY and r.get("done", false):
				var failures := []
				for f in r.get("failures", []):
					failures.append("client: " + str(f))
				if not left_match:
					failures.append("host: the client finished before this host left")
				return _finish(failures, "ok: the host left and the client took the match over, its ticks confirmed to %d with %d resyncs" % [
					r.get("verified_tick", 0), r.get("resyncs", 0)])
		if Time.get_ticks_msec() > LIMIT_MS:
			return _finish(["the client said nothing in %d ms (the host %s)" % [LIMIT_MS, "left" if left_match else "never left: the client never said it was playing"]])
		return false
	if not result.is_empty():
		if (not left.is_empty() and told.size() > 2 and game.events.size() > 1) or Time.get_ticks_msec() > left_by:
			return _check(runner, result)
		return false
	if FileAccess.file_exists(RESULT):
		var r = JSON.parse_string(FileAccess.get_file_as_string(RESULT))
		if typeof(r) == TYPE_DICTIONARY and r.get("done", false):
			# Bodies counted while both are in; then the client goes, and the host hears its player leave
			result = r
			var bodies := Simulated.find_all(Player)
			result["bodies"] = [bodies.size(), bodies.filter(func(b: Player) -> bool: return b.is_owner).size()]
			OS.kill(client)
			client = 0   # stopped: not -1, which would start another
			left_by = Time.get_ticks_msec() + 40000   # (Godot's ENet gives a silent peer up after 5 to 30 s)
			return false
	if Time.get_ticks_msec() > LIMIT_MS:
		return _finish(["the client said nothing in %d ms (host at tick %d, %d bodies)" % [LIMIT_MS,
			runner.packet.tick if runner.packet else 0, Simulated.find_all(Player).size()]])
	return false


func _check(runner: PurrRunner, r: Dictionary) -> bool:
	var failures := []
	for f in r.get("failures", []):
		failures.append("client: " + str(f))
	var bodies: Array = r.bodies
	# Each player joined once, heard as predicted and as verified; the client's left once it was stopped
	var me: int = runner.status.get("player", -1)
	var sorted := joined.duplicate()
	sorted.sort()
	if sorted.size() != 2 or not me in sorted or joined_verified.size() != 2 or not me in joined_verified:
		failures.append("host: Simulated.player_joined named %s and its verified copy %s, and two players joined, the host's %d among them" % [str(joined), str(joined_verified), me])
	elif left.size() != 1 or left[0] == me or not left[0] in joined:
		failures.append("host: the client was stopped, and Simulated.player_left named %s in 40 s (joined: %s)" % [str(left), str(joined)])
	else:
		var should := ["room " + str(runner.status.get("room", "")), "joined %d of 2" % left[0], "left %d of 1" % left[0]]
		if told != should:
			failures.append("host: Session's events said %s, and should have said %s" % [told, should])
	if not left.is_empty() and (not game.multiplayer.is_server() or game.events != ["peer %d" % left[0], "peer %d gone" % left[0]] or not [left[0], "hello"] in game.heard):
		failures.append("host: beside the match, Godot's multiplayer said %s, and its RPCs %s" % [game.events, game.heard])
	if bodies[0] != 2:
		failures.append("host: the match has %d bodies, and two players are in it" % bodies[0])
	if bodies[1] != 1:
		failures.append("host: %d bodies are the host's, and one is" % bodies[1])
	if client_moved < 1.0:
		failures.append("host: the client held D and its body moved %.2f to the right here" % client_moved)
	var where := " in the relay's room %s" % runner.status.get("room", "") if not relay.is_empty() else ""
	return _finish(failures, "ok: two machines, one match%s: the client's ticks confirmed to %d with %d resyncs, its body moved %.1f right on the host; players %s joined, %s left" % [
		where, r.get("verified_tick", 0), r.get("resyncs", 0), client_moved, str(joined), str(left)])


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
