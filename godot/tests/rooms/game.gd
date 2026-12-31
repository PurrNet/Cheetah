## The game consensus_rooms.mjs plays, an autoload: opens, joins and leaves as <TEST_PLAY>.game.do says, and
## <TEST_PLAY>.game says how the match goes.
extends Node

const Files := preload("files.gd")

var _files := Files.new("game")
var _said := PackedStringArray()
var _notices := PackedStringArray()
var _own := ""   # How the join of its own match went, "" till it's known
var _left := ""   # Why it was last out of a match, or couldn't join one
var _chat := []   # What Godot's own @rpc said beside the match, and who (CheetahMultiplayerPeer)


@rpc("any_peer", "call_local")
func _say(text: String) -> void:
	_chat.append("%d %s" % [multiplayer.get_remote_sender_id(), text])


func _join_own(room: String) -> void:
	_own = ""
	var went := await Session.join_async(room)
	_own = "in %s" % went.room if went.ok else "%d %s" % [went.reason, went.message]


func _ready() -> void:
	multiplayer.multiplayer_peer = CheetahMultiplayerPeer.new()
	(get_node("/root/Purr") as PurrRunner).logged.connect(func(kind: int, text: String) -> void:
		if kind == PurrRunner.Log.PROBLEM:
			_said.append(text)
		elif kind == PurrRunner.Log.NOTICE:
			_notices.append(text))
	Session.disconnected.connect(func(reason: Session.Reason, message: String) -> void: _left = "%d %s" % [reason, message])
	# Which mode a game reads: its own, or the project's
	assert(PurrRunner.hosting_of(PurrRunner.HostingMode.SINGLE_PLAYER) == PurrRunner.HostingMode.SINGLE_PLAYER)
	assert(PurrRunner.hosting_of(PurrRunner.HostingMode.PROJECT_SETTING) == int(ProjectSettings.get_setting(PurrRunner.HOSTING_SETTING, PurrRunner.HOSTING_DEFAULT)) + 1)


func _process(_delta: float) -> void:
	var runner := get_node("/root/Purr") as PurrRunner
	if runner.error != "":
		_files.say({"tick": 0, "error": runner.error})
		return
	if runner.packet == null or get_tree().current_scene == null:
		return
	var order := _files.order()
	match order.get("do", ""):
		"open":
			_said.clear()
			_notices.clear()
			Session.open(0, order.get("code", ""))
		"join":
			Session.join(order.port)
		"connect":   # A port of this computer's nobody hosts on
			Session.connect_to("127.0.0.1", order.port)
		"own":
			_join_own(runner.status.room)
		"word":   # What this player says at the door (start_flags.mjs), then joins its own match
			load("res://door.gd").word = order.word
			_join_own(runner.status.room)
		"start":
			_said.clear()
			Session.start()
		"chat":
			_say.rpc(order.text)
		"leave":
			Session.leave()
		"pause":
			runner.pause()
		"resume":
			runner.resume()
		"quit":
			get_tree().quit()
	var status := runner.status
	_files.say({"frames": Engine.get_process_frames(), "me": status.player, "tick": runner.packet.tick, "verified": status.verified_tick, "state": status.state, "server": status.server,
		"consensus": status.consensus, "room": status.room, "region": Session.region, "reason": status.reason, "problems": _said, "notices": _notices, "own": _own, "chat": _chat, "peer": multiplayer.get_unique_id(), "peers": Array(multiplayer.get_peers()), "left": _left,
		"lobby": str(get_tree().current_scene.get_node("Lobby").get_instance_id()),
		"ticks": get_tree().current_scene.get_node("Lobby").ticks, "beats": get_tree().current_scene.get_node("Lobby").beats, "players": get_tree().current_scene.get_node("Lobby").players})
