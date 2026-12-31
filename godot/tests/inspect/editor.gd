## A developer at this editor (inspect.mjs): plays the game and changes values of its nodes in the Inspector, as
## <TEST_PLAY>.editor.do says; and <TEST_PLAY>.editor says what they see.
@tool
extends EditorPlugin

const Files := preload("files.gd")
const RemoteInspector := preload("inspector.gd")

var _files := Files.new("editor")
var _inspector := RemoteInspector.new()
var _purr: Node   # the Cheetah plugin
var _typed := true


func _process(_delta: float) -> void:
	if _purr == null:
		for node in get_parent().get_children():
			if node.get_script() != null and node.get_script().resource_path == "res://addons/purr/plugin.gd":
				_purr = node
		return
	var order := _files.order()
	match order.get("do", ""):
		"play":
			EditorInterface.play_main_scene()
		"look":
			_inspector.look(order.ids)
		"type":
			_typed = order.values.all(func(value: String) -> bool: return _inspector.type(order.property, str_to_var(value), order.part))
		"quit":
			EditorInterface.stop_playing_scene()
			get_tree().quit()
	_files.say({
		"ready": not EditorInterface.get_resource_filesystem().is_scanning() and _purr._bg_thread == null,
		"playing": EditorInterface.is_playing_scene(),
		"typed": _typed,
		"inspector": _inspector.says(),
	})
