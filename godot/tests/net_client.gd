## The second machine of net_host.gd: finds the host on the LAN and joins it on Godot's UDP (or its room through the
## relay), holds D once its body is there, and
## writes what it saw to user://net_client.json for the host to check. Meanwhile it sends the host packets beside the match,
## which come back to it.
## With `migrate` after `relay`: once it's playing it says so (user://net_client_ready), the host leaves, and this
## machine must take the match over (host migration, the demo's Project Settings > Cheetah > Host Migration): the server
## now, the same player, its body still there, ticks going on.
## Either way it joins from the match it plays by itself, which the join ends with nothing said: Session.disconnected
## stays quiet.
extends SceneTree

const Kit := preload("res://tests/test_kit.gd")
const RESULT := "user://net_client.json"
const READY := "user://net_client_ready"
const LIMIT_MS := 45000

var migrate := false
var ready_at := -1              # when it said it was playing, for the host to leave
var player_before := 0
var took_over_tick := -1

var frames := 0
var joined := false
var joined_address := ""
var holding_since := -1
var confirmed_at_hold := 0
var heard := {}                 # what Target1, already in the host's match, said on this machine since it asked to join
var finding := false            # `-- find`: listening for hosts
var found: Array[String] = []   # ...and the rooms host_found said
var gone: Array[String] = []    # what Session.disconnected said, which nothing here should make it say
var joining: Session._Result     # how the join went, once Session.join_async says
var met := []                   # who was there as it did
var left := []                  # who left since
var told := []                  # what Session's other events said since it asked to join
var sent := 0                   # the packets it sent beside the match, and the numbers of those that came back
var back: Array[int] = []
var wrong := []                 # ...with something else in them than it sent
var game := preload("res://tests/peer_game.gd").new()   # Godot's own @rpc beside the match (SessionMultiplayerPeer)


func _initialize() -> void:
	if "relay" in OS.get_cmdline_user_args():
		ProjectSettings.set_setting(PurrRunner.HOSTING_SETTING, 0)   # The room it joins is a Player Hosted one
	game.name = "PeerGame"
	root.add_child(game)
	get_multiplayer().multiplayer_peer = SessionMultiplayerPeer.new()
	get_multiplayer().connected_to_server.connect(func() -> void:
		game.chat.rpc("hello")
		game.set_ready.rpc_id(1))
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))
	Session.start()


func _process(_delta: float) -> bool:
	frames += 1
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _write(["the client's runner failed: " + runner.error], runner)
	if not runner.disconnected.is_connected(_gone):
		runner.disconnected.connect(_gone)
	# It joins from a match of its own, which the join replaces
	if not joined and runner.simulation and not runner.status.get("server", false):
		if Time.get_ticks_msec() > 20000:
			return _write(["the client never played a match of its own to join from: status %s" % runner.status], runner)
		return false
	if not joined and runner.simulation:
		# `-- find` on Godot's UDP, the host found on the LAN (here 127.0.0.1); `-- <room code> relay` on Purr's rooms
		var args := OS.get_cmdline_user_args()
		var port: String = args[0] if args.size() > 0 else "find"
		if port == "find":
			runner.bind_address = "127.0.0.1"
			if not finding:
				finding = true
				if not runner.find_hosts():
					return _write(["the client couldn't listen for hosts: the error above says why"], runner)
				runner.host_found.connect(func(room: String) -> void: found.append(room))
			if Time.get_ticks_msec() > 20000 and runner.hosts_found.is_empty():
				return _write(["no host found on the LAN in 20 s (heard %s)" % str(found)], runner)
			if runner.hosts_found.is_empty():
				return false
			if found != runner.hosts_found:
				return _write(["host_found said %s, and hosts_found says %s" % [str(found), str(runner.hosts_found)]], runner)
			runner.find_hosts(false)
			port = found[0].get_slice(":", 1)
		var through_relay := args.size() > 1 and args[1] == "relay"
		migrate = args.size() > 2 and args[2] == "migrate"
		runner.bind_address = "127.0.0.1"
		runner.godot_network = not through_relay
		var address := port if through_relay else "127.0.0.1:" + port
		joined_address = address
		joined = true
		Session.connected.connect(func() -> void: told.append("connected with %d" % Session.players.size()))
		Session.player_joined.connect(func(player: int) -> void: told.append("joined %d" % player))
		Session.host_changed.connect(func(here: bool) -> void: told.append("host %s" % here))
		_join(address)
		var target := current_scene.get_node_or_null("Target1")
		if target:
			for sig in ["spawned", "shown", "hidden"]:
				heard[sig] = 0
				target.connect(sig, func() -> void: heard[sig] += 1)
	var mine: Array = Simulated.find_all(Player).filter(func(b: Player) -> bool: return b.is_owner)
	var verified: int = runner.status.get("verified_tick", 0)
	if joining != null and not joining.ok:
		return _write(["Session.join_async said the join failed: %s" % joining.message], runner)
	if holding_since < 0 and joining != null and mine.size() == 1 and Simulated.find_all(Player).size() == 2:
		if joining.room != joined_address or met.size() != 2 or told != ["connected with 2"]:
			return _write(["joined '%s', Session.join_async gave the room '%s' with players %s there, and Session's events said %s" % [
				joined_address, joining.room, met, told]], runner)
		var room := Session.room
		if room != joined_address:
			return _write(["guest joined '%s' but read room '%s'" % [joined_address, room]], runner)
		Kit.press(KEY_D, true)
		holding_since = Time.get_ticks_msec()
		confirmed_at_hold = verified
		Session.subscribe(NetPacket, _answered)
	if holding_since >= 0 and ready_at < 0:
		var packet := NetPacket.new()
		packet.number = sent + 1
		packet.sound.resize(120)
		packet.sound.fill(packet.number % 256)
		packet.body = mine[0]
		if sent < 50 and Session.send_packet(packet):
			sent += 1
	# Two seconds of D held, with the server confirming ticks meanwhile
	if holding_since >= 0 and Time.get_ticks_msec() - holding_since > 2000 and verified > confirmed_at_hold + 30:
		# (one may be lost on its way, and those sent before the host's machine said what it hears go nowhere)
		if back.is_empty() or not wrong.is_empty():
			return _write(["sent the host %d packets, and %d came back, wrong ones %s" % [sent, back.size(), wrong]], runner)
		var me: int = runner.status.player
		if game.events != ["to server", "peer 1"] or game.multiplayer.get_unique_id() != me or game.heard != [[me, "hello"], ["start", 1]]:
			return _write(["beside the match, Godot's multiplayer said %s to the peer %d, and its RPCs %s" % [game.events, game.multiplayer.get_unique_id(), game.heard]], runner)
		if not migrate:
			return _write([], runner)
		if ready_at < 0:
			ready_at = Time.get_ticks_msec()
			player_before = int(runner.status.get("player", 0))
			FileAccess.open(READY, FileAccess.WRITE).close()
	if ready_at >= 0:
		var status: Dictionary = runner.status
		if int(status.get("state", 0)) == 0:
			return _write(["the host left and the match ended here, not changing hands: reason %d, \"%s\"" % [
				int(status.get("reason", -1)), status.get("message", "")]], runner)
		if status.get("server", false) and took_over_tick < 0:
			took_over_tick = verified
		# The match goes on here: a second of ticks run as its server
		if took_over_tick >= 0 and verified > took_over_tick + 30:
			var other: int = met[0] if met[0] != player_before else met[1]
			if told != ["connected with 2", "host true"] or left != [other] or Session.players != [player_before]:
				return _write(["this machine took the match over, and Session's events said %s, the players %s left and %s are in it" % [told, left, Session.players]], runner)
			if not game.multiplayer.is_server() or game.events != ["to server", "peer 1", "no server"]:
				return _write(["the host left, and Godot's multiplayer said %s and has the server %s" % [game.events, game.multiplayer.is_server()]], runner)
			return _write([], runner)
		if Time.get_ticks_msec() - ready_at > 30000:
			return _write(["the host left 30 s ago and this machine didn't take the match over: status %s" % status], runner)
		return false
	if Time.get_ticks_msec() > LIMIT_MS:
		return _write(["no match in %d ms: %d bodies (%d mine), verified tick %d, status %s" % [LIMIT_MS,
			Simulated.find_all(Player).size(), mine.size(), verified, runner.status]], runner)
	return false


func _join(address: String) -> void:
	Session.player_left.connect(func(player: int) -> void: left.append(player))
	joining = await Session.join_async(address)
	met = Session.players


func _answered(sender: int, packet: NetPacket) -> void:
	back.append(packet.number)
	if not sender in met or sender == Session._runner().status.player or packet.sound.size() != 120 or packet.sound[7] != packet.number % 256 \
			or packet.body == null or not packet.body.is_owner or packet.number > sent:
		wrong.append([sender, packet.number, packet.sound.size(), packet.body])


func _gone(reason: int, message: String) -> void:
	gone.append("%d \"%s\"" % [reason, message])


func _write(failures: Array, runner: PurrRunner) -> bool:
	if not gone.is_empty():
		failures.append("Session.disconnected said %s, and a join that replaces this machine's own match says nothing" % str(gone))
	var bodies := Simulated.find_all(Player)
	var mine := bodies.filter(func(b: Player) -> bool: return b.is_owner).size()
	if failures.is_empty() and migrate:
		# The host's player left with it: this machine's body is the one left, as the player it was
		if mine != 1:
			failures.append("after taking the match over, %d bodies are this machine's, and one is" % mine)
		if int(runner.status.get("player", 0)) != player_before:
			failures.append("this machine was player %d, and is player %d after taking the match over" % [player_before, int(runner.status.get("player", 0))])
		if int(runner.status.get("resyncs", 0)) != 0:
			failures.append("%d resyncs: the client's world went wrong" % runner.status.resyncs)
	elif failures.is_empty():
		if bodies.size() != 2:
			failures.append("%d bodies, and two players are in the match" % bodies.size())
		if mine != 1:
			failures.append("%d bodies are this machine's, and one is" % mine)
		if runner.status.get("server", false):
			failures.append("the client says it's the server")
		if int(runner.status.get("resyncs", 0)) != 0:
			failures.append("%d resyncs: the client's world went wrong" % runner.status.resyncs)
		# Target1 was in the host's match before this machine joined: it's `shown` here once, and never `spawned` (the
		# arena's; the 2D playground (godot/Demo2D) has none)
		if not heard.is_empty() and (heard.get("shown", 0) != 1 or heard.get("spawned", 0) != 0):
			failures.append("Target1, already in the match it joined, should be heard `shown` once and `spawned` never, and was heard %s" % str(heard))
	var f := FileAccess.open(RESULT, FileAccess.WRITE)
	f.store_string(JSON.stringify({"done": true, "failures": failures, "verified_tick": runner.status.get("verified_tick", 0),
		"resyncs": runner.status.get("resyncs", 0)}))
	f.close()
	quit(0)
	return true
