## A developer at this editor (shared_play.mjs): plays the game, saves a simulated script, answers the dialog, as
## <TEST_PLAY>.editor.do says; and <TEST_PLAY>.editor says what they see.
@tool
extends EditorPlugin

const Files := preload("files.gd")
const RemoteInspector := preload("inspector.gd")

var _files := Files.new("editor")
var _inspector := RemoteInspector.new()
var _typed := true
var _purr: Node   # the Cheetah plugin
var _playing := false   # In a Play's build, during which a Godot .NET runs frames of the editor: no order is taken in them
var _stopped := ""   # what the debugger stopped the game at: a script's error, which the game itself doesn't print then


func _ready() -> void:
	for debugger in EditorInterface.get_base_control().find_children("*", "ScriptEditorDebugger", true, false):
		debugger.connect(&"breaked", func(stopped: bool, _goes_on: bool, why: String, _has_stack: bool) -> void:
			_stopped = why if stopped else "")


func _process(_delta: float) -> void:
	if _purr == null:
		for node in get_parent().get_children():
			if node.get_script() != null and node.get_script().resource_path == "res://addons/purr/plugin.gd":
				_purr = node
		return
	var dialog: AcceptDialog = _purr._edits._dialog
	var order := {} if _playing else _files.order()
	match order.get("do", ""):
		"play":
			_stopped = ""
			_say(dialog)   # ...before the build: the last Play's stop isn't this one's
			_playing = true
			EditorInterface.play_main_scene()
			_playing = false
			# A check begins between the build and the game's start, as a changed setting starts one
			_purr._run_async(false)
		"save":
			var f := FileAccess.open(order.script, FileAccess.WRITE)
			f.store_string(order.text)
			f.close()
			_purr._saved(ResourceLoader.load(order.script, "", ResourceLoader.CACHE_MODE_REPLACE))
		"press":
			for button: Button in dialog.find_children("*", "Button", true, false):
				if button.text == order.button:
					button.pressed.emit()
		"look":
			_inspector.look(order.ids)
		"type":
			_typed = _inspector.type(order.property, str_to_var(order.value))
		"stop":
			EditorInterface.stop_playing_scene()
		"quit":
			EditorInterface.stop_playing_scene()
			get_tree().quit()
	_say(dialog)


func _say(dialog: AcceptDialog) -> void:
	_files.say({
		"ready": not EditorInterface.get_resource_filesystem().is_scanning() and _purr._bg_thread == null,
		"playing": EditorInterface.is_playing_scene(),
		"asks": dialog != null and dialog.visible,
		"says": _purr._dock._note.text,
		"stopped": _stopped,
		"typed": _typed,
		"inspector": _inspector.says(),
	})
