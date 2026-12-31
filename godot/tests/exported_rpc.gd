## Added to a project's copy as an autoload (export_players.mjs), for its exports with the feature `rpc`: two such players
## are in one match on Godot's UDP, with the code a game has for Godot's own multiplayer beside it (CheetahMultiplayerPeer).
## RPC_ROLE=host opens the match on 127.0.0.1; the other joins it from there, or from an Android emulator, says what its
## RPCs, spawner and synchronizer did and how long an RPC took there and back, and leaves, which the host has to hear.
extends Node

const PORT := 45871
const ECHOES := 100

var host := OS.get_environment("RPC_ROLE") == "host"
var game := preload("res://tests/peer_game.gd").new()
var asked := false
var came := {}       # What came back of each echo: how many microseconds after it was sent
var bytes := PackedByteArray()
var back := PackedByteArray()
var step := 0
var sent := 0
var first_frame := 0     # The frame the echoes began at, and when that was
var first_at := 0


func _enter_tree() -> void:
	if not OS.has_feature("rpc"):   # exported_match.gd has the others
		set_process(false)
		queue_free()
		return
	RenderingServer.render_loop_enabled = false
	Engine.max_fps = 60
	get_tree().node_added.connect(func(node: Node) -> void:
		if node is PurrRunner:
			node.arguments = PackedStringArray(["--start", "--seed", "7"]))


func _ready() -> void:
	if not OS.has_feature("rpc"):
		return
	game.name = "PeerGame"
	get_tree().root.add_child.call_deferred(game)
	multiplayer.multiplayer_peer = CheetahMultiplayerPeer.new()
	multiplayer.peer_disconnected.connect(func(id: int) -> void:
		if host:
			_say("the host heard peer %d leave" % id, true))
	multiplayer.connected_to_server.connect(func() -> void:
		game.chat.rpc("hello")
		game.set_ready.rpc_id(1))
	bytes.resize(20000)
	for i in bytes.size():
		bytes[i] = i * 7 % 251


func _process(_delta: float) -> void:
	var runner := get_node_or_null("/root/Purr") as PurrRunner
	if Time.get_ticks_msec() > (150000 if host else 90000):
		return _say("no end in time, at step %d: peers %s, %s, %s, %d echoes, status %s" % [step, multiplayer.get_peers(), game.events, game.heard.size(), came.size(), runner.status if runner else {}], false)
	if runner == null or runner.packet == null or runner.packet.tick < 6:
		return
	if runner.error != "":
		return _say("the runner failed: " + runner.error, false)
	if not asked:
		asked = true
		runner.godot_network = true
		if host:
			runner.bind_address = "127.0.0.1"
			if not runner.request(PurrRunner.Request.OPEN, "", PORT):
				return _say("the host couldn't open its match", false)
			game.score = 5
			game.spawn(42)
			print("#rpc host")
		else:
			var phone := OS.has_feature("android")   # 10.0.2.2: an emulator's name for the 127.0.0.1 of what runs it
			if not phone:
				runner.bind_address = "127.0.0.1"
			_join("%s:%d" % ["10.0.2.2" if phone else "127.0.0.1", PORT])
	if host:
		return
	if step == 0 and game.heard.size() >= 2 and game.score == 5 and game.spawned() == [42]:
		if game.multiplayer.is_server() or game.events != ["to server", "peer 1"] or game.heard[0][1] != "hello" or game.heard[1] != ["start", 1]:
			return _say("Godot's multiplayer said %s and its RPCs %s" % [game.events, game.heard], false)
		step = 1
		send_back.rpc_id(1, bytes)
	elif step == 1 and not back.is_empty():
		if back != bytes:
			return _say("20 KB came back changed, %d bytes" % back.size(), false)
		step = 2
	elif step == 2 and sent < ECHOES and Engine.get_process_frames() % 3 == 0:
		if sent == 0:
			first_frame = Engine.get_process_frames()
			first_at = Time.get_ticks_usec()
		sent += 1
		echo.rpc_id(1, sent, Time.get_ticks_usec())
	elif step == 2 and came.size() == ECHOES:
		var took := came.values()
		took.sort()
		if came.keys() != range(1, ECHOES + 1):
			return _say("echoes came back out of order: %s" % str(came.keys()), false)
		_say("a guest on %s: join, @rpc, 20 KB, spawner and synchronizer; an RPC there and back in %.0f ms (median), %.0f ms (nine in ten) at %.0f frames a second, ping %s ms" % [
			OS.get_name(), took[ECHOES / 2] / 1000.0, took[ECHOES * 9 / 10] / 1000.0,
			(Engine.get_process_frames() - first_frame) * 1000000.0 / (Time.get_ticks_usec() - first_at), runner.status.ping_ms], true)


func _join(address: String) -> void:
	var joining: Session._Result = await Session.join_async(address)
	if not joining.ok:
		_say("the join failed: " + joining.message, false)


@rpc("any_peer")
func send_back(what: PackedByteArray) -> void:
	have_back.rpc_id(multiplayer.get_remote_sender_id(), what)


@rpc("any_peer")
func have_back(what: PackedByteArray) -> void:
	back = what


@rpc("any_peer")
func echo(number: int, at: int) -> void:
	echoed.rpc_id(multiplayer.get_remote_sender_id(), number, at)


@rpc("any_peer")
func echoed(number: int, at: int) -> void:
	came[number] = Time.get_ticks_usec() - at


func _say(what: String, ok: bool) -> void:
	print(("#rpc ok: " if ok else "#rpc FAIL: ") + what)
	set_process(false)
	get_tree().quit(0 if ok else 1)
