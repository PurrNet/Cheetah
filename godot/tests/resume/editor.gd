## A developer at this editor (resume.mjs): plays, stops, changes a setting and discards the saved match, as
## <TEST_PLAY>.editor.do says; and <TEST_PLAY>.editor says what they see.
@tool
extends EditorPlugin

const Files := preload("files.gd")

var _files := Files.new("editor")
var _purr: Node   # the Cheetah plugin


func _process(_delta: float) -> void:
	if _purr == null:
		for node in get_parent().get_children():
			if node.get_script() != null and node.get_script().resource_path == "res://addons/purr/plugin.gd":
				_purr = node
		return
	var order := _files.order()
	match order.get("do", ""):
		"play":
			if "told" in _purr._debugger:
				_purr._debugger.told = ""
			EditorInterface.play_main_scene()
		"stop":
			EditorInterface.stop_playing_scene()
		"set":
			ProjectSettings.set_setting(order.name, order.to)
			ProjectSettings.save()
		"discard":
			_purr._discard_saved_match()
		"quit":
			EditorInterface.stop_playing_scene()
			get_tree().quit()
	_files.say({
		"ready": not EditorInterface.get_resource_filesystem().is_scanning() and _purr._bg_thread == null,
		"playing": EditorInterface.is_playing_scene(),
		"told": _purr._debugger.get("told"),
	})
