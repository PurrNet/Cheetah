## The game that editor plays, an autoload: starts a match or opens it as <TEST_PLAY>.game.do says, and <TEST_PLAY>.game
## says how far its Counter is.
extends Node

const Files := preload("files.gd")

var _files := Files.new("game")
var _first := -1   # the Counter's steps as this Play first showed them


func _process(_delta: float) -> void:
	var runner := get_node("/root/Purr") as PurrRunner
	if get_tree().current_scene == null:
		return
	var order := _files.order()
	match order.get("do", ""):
		"start":
			Session.start()
		"open":
			runner.bind_address = "127.0.0.1"
			runner.godot_network = true
			runner.request(PurrRunner.Request.OPEN, "", order.port)
	var counter := get_tree().current_scene.get_node("Counter")
	var steps := int(_of(counter, "steps"))
	if _first < 0 and steps > 0:
		_first = steps
	_files.say({"pid": OS.get_process_id(), "first": _first, "steps": steps, "mark": _of(counter, "mark"), "begins": _of(counter, "begins"),
		"open": runner.status.get("open", false), "state": runner.status.get("state", 0)})


func _of(node: Node, field: String) -> Variant:
	var its: Variant = node.get(field)
	return its if its != null else node.get(field.capitalize())
