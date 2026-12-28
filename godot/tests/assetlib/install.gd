@tool
extends EditorPlugin

## Test-only: in an open editor, the README's install by Godot's own windows: AssetLib > Import..., the zip picked
## ($ASSETLIB_ZIP), Ignore Asset Root ticked, Install pressed, and the plugin ticked. It closes the editor, with 1 and why where a step fails.

const FILE := "res://addons/purr/plugin.cfg"


var _put := false  # Install has put every file in: Godot draws frames between them
var _still := 0   # frames since then in which the editor reads none


func _enter_tree() -> void:
	_install.call_deferred()


# The second half, by frames: the files put in make the editor read its scripts again, which ends any function waiting
func _process(_delta: float) -> void:
	if not _put:
		return
	_still = 0 if EditorInterface.get_resource_filesystem().is_scanning() else _still + 1
	if _still == 60 and not EditorInterface.is_plugin_enabled("purr"):
		var beside := Array(DirAccess.get_directories_at("res://") + DirAccess.get_files_at("res://")).filter(
			func(f: String) -> bool: return not f in ["addons", "project.godot"] and not f.begins_with("."))
		if not beside.is_empty():
			return _fail("the zip put more than the addon in the project: %s" % [beside])
		EditorInterface.set_plugin_enabled("purr", true)
		if not EditorInterface.is_plugin_enabled("purr"):
			return _fail("the plugin can't be ticked")
		ProjectSettings.save()
		_still = 0
	elif _still == 300:
		print("ok: installed from AssetLib > Import... and ticked, with no restart")
		get_tree().quit(0)


func _install() -> void:
	await _quiet()
	var library := _one(EditorInterface.get_base_control(), "EditorAssetLibrary")
	if library == null:
		return
	var picker := _one(library, "EditorFileDialog")
	if picker == null:
		return
	picker.emit_signal(&"file_selected", OS.get_environment("ASSETLIB_ZIP"))
	await _frames(5)
	var installer := _one(library, "EditorAssetInstaller") as ConfirmationDialog
	if installer == null:
		return
	if not installer.visible or installer.get_ok_button().disabled:
		return _fail("Godot's Install window didn't open on the zip")
	var ticks := installer.find_children("*", "CheckBox", true, false).filter(func(c: Node) -> bool: return (c as CheckBox).text.to_lower() == "ignore asset root")   # (Godot 4.5 has it in small letters)
	if ticks.size() != 1:
		return _fail("Godot's Install window has no Ignore Asset Root, which the README says to tick: it has %s" % [
			installer.find_children("*", "CheckBox", true, false).map(func(c: Node) -> String: return (c as CheckBox).text)])
	(ticks[0] as CheckBox).button_pressed = true
	await _frames(2)
	installer.get_ok_button().pressed.emit()
	if not FileAccess.file_exists(FILE):
		return _fail("Install put no %s in the project: %s" % [FILE, DirAccess.get_directories_at("res://")])
	_put = true


# The one node of this class of Godot's under another
func _one(under: Node, type: String) -> Node:
	var found := under.find_children("*", type, true, false)
	if found.is_empty():
		_fail("Godot's editor has no %s" % type)
		return null
	return found[0]


func _frames(count: int) -> void:
	for i in count:
		await get_tree().process_frame


# Until the editor has read the project's files
func _quiet() -> void:
	await _frames(10)
	while EditorInterface.get_resource_filesystem().is_scanning():
		await get_tree().process_frame
	await _frames(10)


func _fail(why: String) -> void:
	printerr("FAIL: " + why)
	get_tree().quit(1)
