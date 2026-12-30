## The addon's telemetry (runtime/purr_telemetry.gd) against a purrnet.dev of this test's own on 127.0.0.1: what an event
## has, which matches count and what carries them, and that nothing is sent where it's turned off, with no window, on CI
## and in a browser. That a match is counted once is session_calls.gd's.
extends SceneTree

const Kit := preload("test_kit.gd")
const Telemetry := preload("res://addons/purr/runtime/purr_telemetry.gd")

var server := TCPServer.new()
var connections := []   # [{peer, text}]
var events := []        # What came, parsed
var failures := PackedStringArray()


func _initialize() -> void:
	if server.listen(0, "127.0.0.1") != OK:
		printerr("FAIL: the test's server couldn't listen on 127.0.0.1")
		quit(1)
		return
	Telemetry.endpoint = "http://127.0.0.1:%d/api/telemetry/event" % server.get_local_port()
	_run()


func _process(_delta: float) -> bool:
	while server.is_connection_available():
		connections.append({"peer": server.take_connection(), "text": ""})
	for one in connections.duplicate():
		var peer: StreamPeerTCP = one.peer
		peer.poll()
		if peer.get_available_bytes() > 0:
			one.text += peer.get_utf8_string(peer.get_available_bytes())
		var body: String = one.text.get_slice("\r\n\r\n", 1) if "\r\n\r\n" in one.text else ""
		var event: Variant = JSON.parse_string(body) if body.ends_with("}") else null
		if event != null:
			events.append({"line": one.text.get_slice("\r\n", 0), "is": event})
			peer.put_data("HTTP/1.1 200 OK\r\nContent-Length: 2\r\nConnection: close\r\n\r\n{}".to_utf8_buffer())
			connections.erase(one)
	return false


func _run() -> void:
	await process_frame
	DirAccess.remove_absolute(ProjectSettings.globalize_path(Telemetry.INSTALLATION))
	_check(not Telemetry.on(), "nothing is sent with no window, as here")
	Telemetry.started(root)
	for each: Array in [[false, false, "", true], [true, false, "", false], [false, true, "", false], [false, false, "true", false], [false, false, "True", false], [false, false, "false", true]]:
		_check(Telemetry.may_send(each[0], each[1], each[2]) == each[3], "headless %s, web %s, CI '%s': sends %s" % each)

	Telemetry.tested = true
	ProjectSettings.set_setting(Telemetry.SETTING, false)
	Telemetry.started(root)
	ProjectSettings.set_setting(Telemetry.SETTING, null)   # On where nothing is saved
	Telemetry.started(root)
	var late: String = await Kit.until("the project's start", func() -> bool: return events.size() > 0)
	paused = true   # A menu's pause doesn't hold it
	Telemetry.connection(root, "Consensus", 3)
	late += await Kit.until("the match", func() -> bool: return events.size() > 1)
	paused = false
	_check(late == "", late)
	if late == "":
		_check(events[0].line == "POST /api/telemetry/event HTTP/1.1", "posted: " + events[0].line)
		var first: Dictionary = events[0]["is"]
		var second: Dictionary = events[1]["is"]
		var id: String = first.installation_id
		_check(RegEx.create_from_string("^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$").search(id) != null, "a random id: " + id)
		_check(second.installation_id == id, "the same one each time")
		var engine: String = Engine.get_version_info().string
		var config := ConfigFile.new()
		config.load("res://addons/purr/plugin.cfg")
		var version: String = config.get_value("plugin", "version")
		first.metadata.erase("os")
		_same(first, {"installation_id": id, "event_type": "cheetah_project_start", "source": "editor",
			"metadata": {"cheetah_version": version, "godot_version": engine}})
		_same(second, {"installation_id": id, "event_type": "cheetah_connection", "source": "editor",
			"metadata": {"cheetah_version": version, "godot_version": engine, "transport": "Consensus", "player_count": 3.0}})

	# Godot's network, consensus, server, players, room
	for each: Array in [[false, 2, false, 1, "", "Consensus"], [false, 0, false, 0, "", ""], [false, 0, true, 1, "", ""], [true, 0, true, 1, "", ""],
			[true, 0, true, 1, "127.0.0.1:7000", "Godot"], [false, 0, true, 1, "ABC234", "PurrLay"], [false, 0, false, 2, "", "Direct"],
			[false, 0, false, 2, "play.example.com:5001/1", "Direct"]]:
		var said: String = Telemetry.transport_of(each[0], each[1], each[2], each[3], each[4])
		_check(said == each[5], "%s is carried by '%s'" % [each, said])

	Telemetry.endpoint = "http://127.0.0.1:1/"   # Nobody there: the game hears nothing of it
	Telemetry.started(root)
	late = await Kit.until("a request that failed to go", func() -> bool: return root.find_children("*", "HTTPRequest", true, false).is_empty())
	_check(late == "", late)
	_check(events.size() == 2, "nothing else was sent: %s" % [events])
	for f in failures:
		printerr("FAIL: " + f)
	if failures.is_empty():
		print("ok: telemetry says what the page says, and nothing where it's off")
	quit(0 if failures.is_empty() else 1)


func _same(is_: Dictionary, should: Dictionary) -> void:
	_check(is_ == should, "sent %s, and should be %s" % [is_, should])


func _check(holds: bool, what: String) -> void:
	if not holds:
		failures.append(what)
