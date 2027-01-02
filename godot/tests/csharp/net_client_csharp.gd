## Client process for net_csharp.gd (live 2-process Godot 4 .NET multiplayer on DemoCSharp).
extends SceneTree

const Kit := preload("res://tests/test_kit.gd")
const RESULT := "user://net_cs_client.json"
const READY := "user://net_cs_client_ready"
const LIMIT_MS := 45000

var migrate := false
var ready_at := -1
var player_before := 0
var took_over_tick := -1
var joined := false
var joined_address := ""
var finding := false
var found: Array[String] = []
var holding_since := -1
var confirmed_at_hold := 0
var helper: Node
var talk: Node
var numbers: Array[int] = []   # Of GDScript's packets, that came back


func _initialize() -> void:
	if "relay" in OS.get_cmdline_user_args():
		ProjectSettings.set_setting(PurrRunner.HOSTING_SETTING, 0)   # The room it joins is a Player Hosted one
	var hscript = load("res://tests/csharp/CSharpTestHelper.cs")
	if hscript != null:
		helper = Node.new()
		helper.set_script(hscript)
		root.add_child(helper)
	talk = load("res://tests/csharp/PacketsTalk.cs").new()
	root.add_child(talk)
	change_scene_to_file(ProjectSettings.get_setting("application/run/main_scene"))


func _process(_delta: float) -> bool:
	var runner := root.get_node_or_null("Purr") as PurrRunner
	if runner == null or current_scene == null:
		return false
	if runner.error != "":
		return _write(["C# client runner failed: " + runner.error], runner)

	if not joined and runner.simulation != null:
		var args := OS.get_cmdline_user_args()
		var port: String = args[0] if args.size() > 0 else "find"
		if port == "find":
			runner.bind_address = "127.0.0.1"
			if not finding:
				finding = true
				if not runner.find_hosts():
					return _write(["C# client could not start LAN discovery"], runner)
				runner.host_found.connect(func(room: String) -> void: found.append(room))
			if Time.get_ticks_msec() > 20000 and runner.hosts_found.is_empty():
				return _write(["no host found on LAN in 20 s"], runner)
			if runner.hosts_found.is_empty():
				return false
			runner.find_hosts(false)
			port = runner.hosts_found[0].get_slice(":", 1)
		var through_relay := args.size() > 1 and args[1] == "relay"
		migrate = args.size() > 2 and args[2] == "migrate"
		runner.bind_address = "127.0.0.1"
		runner.godot_network = not through_relay
		var address := port if through_relay else "127.0.0.1:" + port
		joined_address = address
		if not bool(helper.call("JoinRoom", address)):
			return _write(["C# client could not request JOIN"], runner)
		joined = true

	current_scene.get_node("Camera").position.x = 5.0   # on the side of the client's banner (Banner.cs)

	var players := _players(current_scene)
	var mine := _my_player(players)
	var verified: int = int(runner.status.get("verified_tick", 0))

	if holding_since < 0 and mine != null and players.size() == 2:
		var room := str(helper.call("JoinedRoom"))
		if room != joined_address:
			return _write(["guest joined '%s' but read room '%s'" % [joined_address, room]], runner)
		Kit.press(KEY_D, true)
		holding_since = Time.get_ticks_msec()
		confirmed_at_hold = verified
		talk.call("HearAsClient")
		Session.subscribe(NetPacket, func(_sender: int, packet: NetPacket) -> void: numbers.append(packet.number if packet.body == mine else -1))
	if holding_since >= 0 and ready_at < 0:
		talk.call("Say", mine)
		var packet := NetPacket.new()
		packet.number = 7
		packet.body = mine
		Session.send_packet(packet)

	if holding_since >= 0 and not migrate:
		helper.call("SendTally", current_scene.get_node("Arena"), true)

	if holding_since >= 0 and ready_at < 0 and verified > confirmed_at_hold + 30 and Time.get_ticks_msec() - holding_since > 1500:
		var talked := str(talk.call("Failure"))
		if talked != "":
			return _write([talked], runner)
		if numbers.is_empty() or numbers.any(func(number: int) -> bool: return number != 7):
			return _write(["GDScript's packets came back as %s" % [numbers]], runner)
	if holding_since >= 0 and verified > confirmed_at_hold + 30:
		if not migrate:
			var arena := current_scene.get_node_or_null("Arena")
			var saw_restart := arena != null and int(arena.call("GetRestartViewCount")) >= 1 \
				and mine != null and int(mine.call("GetRestartLocalCount")) >= 1
			if saw_restart and Time.get_ticks_msec() - holding_since > 1500 and _tally_failure(runner).is_empty():
				var ages := ages_of(current_scene)
				if ages[0] != ages[2] or ages[1] != ages[3] or ages[1] <= ages[0]:
					return _write(["the client's hunter and banner are predicted here, so ahead of the host's, which aren't: %s" % [ages]], runner)
				return _write([], runner)
		else:
			if ready_at < 0 and Time.get_ticks_msec() - holding_since > 1500:
				ready_at = Time.get_ticks_msec()
				player_before = int(runner.status.get("player", 0))
				FileAccess.open(READY, FileAccess.WRITE).close()

	if ready_at >= 0:
		var st: Dictionary = runner.status
		if int(st.get("state", 0)) == 0:
			return _write(["host left and match ended instead of migrating: reason=%d" % int(st.get("reason", -1))], runner)
		if st.get("server", false) and took_over_tick < 0:
			took_over_tick = verified
		if took_over_tick >= 0 and verified > took_over_tick + 30:
			return _write([], runner)
		if Time.get_ticks_msec() - ready_at > 30000:
			return _write(["host left 30 s ago and client did not take over: %s" % str(st)], runner)
		return false

	if Time.get_ticks_msec() > LIMIT_MS:
		var arena := current_scene.get_node_or_null("Arena")
		if not migrate and arena != null and not _tally_failure(runner).is_empty():
			return _write([_tally_failure(runner)], runner)
		return _write(["timed out after %d ms (players=%d, mine=%s, verified=%d, restart_view=%d, status=%s)" % [
			LIMIT_MS, players.size(), str(mine != null), verified,
			int(arena.call("GetRestartViewCount")) if arena else -1, str(runner.status)]], runner)
	return false


# The ticks the host's hunter, the client's, the host's banner and the client's have here
static func ages_of(scene: Node) -> Array:
	return ["HostsHunter", "GuestsHunter", "HostsBanner", "GuestsBanner"].map(func(called: String) -> int: return scene.get_node(called).call("GetAge"))


func _tally_failure(runner: PurrRunner) -> String:
	return str(helper.call("TallyFailure", current_scene.get_node("Arena"), int(runner.status.get("player", 0)), false))


func _players(scene: Node) -> Array[Node3D]:
	var out: Array[Node3D] = []
	for c in scene.get_children():
		if c is Node3D and c.has_method(&"GetIsOwner"):
			out.append(c as Node3D)
	return out


func _my_player(players: Array[Node3D]) -> Node3D:
	for p in players:
		if bool(p.call("GetIsOwner")):
			return p
	return null


func _write(failures: Array, runner: PurrRunner) -> bool:
	var players := _players(current_scene)
	var mine_count := 0
	for p in players:
		if bool(p.call("GetIsOwner")):
			mine_count += 1
	if failures.is_empty() and migrate:
		if mine_count != 1:
			failures.append("after migration expected 1 owned player, got %d" % mine_count)
		if int(runner.status.get("player", 0)) != player_before:
			failures.append("player id changed during migration (%d -> %d)" % [player_before, int(runner.status.get("player", 0))])
		if int(runner.status.get("resyncs", 0)) != 0:
			failures.append("expected 0 resyncs during migration, got %d" % int(runner.status.get("resyncs", 0)))
	elif failures.is_empty():
		if players.size() != 2:
			failures.append("expected 2 players on client, got %d" % players.size())
		if mine_count != 1:
			failures.append("expected 1 owned player on client, got %d" % mine_count)
		if runner.status.get("server", false):
			failures.append("client reported server=true")
		if int(runner.status.get("resyncs", 0)) != 0:
			failures.append("expected 0 resyncs, got %d" % int(runner.status.get("resyncs", 0)))
	var f := FileAccess.open(RESULT, FileAccess.WRITE)
	f.store_string(JSON.stringify({
		"done": true,
		"player": int(runner.status.get("player", 0)),
		"failures": failures,
		"verified_tick": int(runner.status.get("verified_tick", 0)),
		"resyncs": int(runner.status.get("resyncs", 0)),
	}))
	f.close()
	quit(0)
	return true
