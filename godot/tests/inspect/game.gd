## The game inspect.mjs plays, an autoload: opens, joins, leaves and pauses a match as <TEST_PLAY>.game.do says, and
## <TEST_PLAY>.game says what its nodes have.
extends Node

const Files := preload("files.gd")
const FIELDS := ["health", "speed", "speed_in", "open", "open_in", "words", "words_in", "home", "home_in", "mood", "mood_in", "marks", "marks_in",
	"prices", "prices_in", "friends_in", "chosen", "nobody_in", "strength", "strength_in", "steps", "heard", "was", "_mine"]

var _files := Files.new("game")
var _busy := false


func _process(_delta: float) -> void:
	if _busy:   # Godot looks for the editor's messages every 2048 lines of a game's scripts too
		var until := Time.get_ticks_msec() + 10
		while Time.get_ticks_msec() < until:
			pass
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
		"start":
			Session.start()
		"busy":
			_busy = true
		"pause":
			runner.pause()
		"resume":
			runner.resume()
		"quit":
			get_tree().quit()
	var nodes := {}
	for path: String in ["Keeper", "Other", "Keeper/Shield"]:
		var node := get_tree().current_scene.get_node(path)
		var its := {}
		for field: String in FIELDS:
			if field in node:
				its[field] = var_to_str(node.get(field))
		if "friends" in node:
			its["friends"] = ",".join(node.friends.map(func(friend: Node) -> String: return str(friend.name)))
		nodes[path] = {"id": str(node.get_instance_id()), "has": its}
	_files.say({"tick": runner.packet.tick, "state": runner.status.state, "server": runner.status.server, "paused": runner.travel().get("state", 0) == PurrTravel.State.PAUSED, "nodes": nodes})
