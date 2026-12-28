## The game consensus_rooms.mjs plays, an autoload: opens, joins and leaves as <TEST_PLAY>.game.do says, and
## <TEST_PLAY>.game says how the match goes.
extends Node

const Files := preload("files.gd")

var _files := Files.new("game")
var _said := PackedStringArray()
var _notices := PackedStringArray()


func _ready() -> void:
	(get_node("/root/Purr") as PurrRunner).logged.connect(func(kind: int, text: String) -> void:
		if kind == PurrRunner.Log.PROBLEM:
			_said.append(text)
		elif kind == PurrRunner.Log.NOTICE:
			_notices.append(text))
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
			Session.open()
		"join":
			Session.join(order.port)
		"start":
			_said.clear()
			Session.start()
		"leave":
			Session.leave()
		"quit":
			get_tree().quit()
	var status := runner.status
	_files.say({"frames": Engine.get_process_frames(), "me": status.player, "tick": runner.packet.tick, "verified": status.verified_tick, "state": status.state, "server": status.server,
		"consensus": status.consensus, "room": status.room, "reason": status.reason, "problems": _said, "notices": _notices,
		"ticks": get_tree().current_scene.get_node("Lobby").ticks, "beats": get_tree().current_scene.get_node("Lobby").beats, "players": get_tree().current_scene.get_node("Lobby").players})
