## The game that editor plays, an autoload: opens, joins and leaves a match as <TEST_PLAY>.game.do says, and
## <TEST_PLAY>.game says how the match goes.
extends Node

const Files := preload("files.gd")

var _files := Files.new("game")
var _reloads := 0


func _ready() -> void:
	(get_node("/root/Purr") as PurrRunner).logged.connect(func(kind: int, _text: String) -> void:
		if kind == PurrRunner.Log.RELOADED:
			_reloads += 1)
	Session.start()   # Alone, whatever the project's start flags say: the test says when it opens and joins


func _process(_delta: float) -> void:
	var runner := get_node("/root/Purr") as PurrRunner
	if runner.packet == null or get_tree().current_scene == null:
		return
	var order := _files.order()
	match order.get("do", ""):
		"open", "join":
			runner.bind_address = "127.0.0.1"
			runner.godot_network = true
			if order.do == "open":
				runner.request(PurrRunner.Request.OPEN, "", order.port)
			else:
				runner.request(PurrRunner.Request.JOIN, "127.0.0.1:%d" % order.port)
		"leave":
			runner.request(PurrRunner.Request.LEAVE)
		"start":
			runner.request(PurrRunner.Request.START)
		"quit":
			get_tree().quit()
	var scene := get_tree().current_scene
	var moved := scene.get_node("Mover" if scene.has_node("Mover") else "Target1") as Node3D
	var status := runner.status
	_files.say({"tick": runner.packet.tick, "verified": status.verified_tick, "state": status.state, "server": status.server,
		"resyncs": status.resyncs, "reloads": _reloads, "x": moved.global_position.x, "held": runner.held_folder != ""})
