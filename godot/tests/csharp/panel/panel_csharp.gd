## Headless Godot 4 .NET editor (-e) test for PurrDock C# diagnostics:
## Creates and saves a broken simulated C# script (`res://PanelBrokenCs.cs`) in the script editor
## and verifies PurrDock surfaces the PCS/PGC diagnostic at `res://PanelBrokenCs.cs` on the exact line.
@tool
extends EditorPlugin

const Kit := preload("res://tests/test_kit.gd")
const BROKEN := "res://PanelBrokenCs.cs"
const SOURCE := "using Godot;\nusing PurrNet.Cheetah;\n\npublic partial class PanelBrokenCs : SimulatedIdentity\n{\n    public int Count;\n\n    [Simulate]\n    void Step()\n    {\n        GetNode(Count.ToString());\n    }\n}\n"
const LINE := 11
const LIMIT_MS := 60000

var _step := 0
var _wait := 0
var _start := 0
var _addon := {}   # when each of the addon's scripts was last written
var _row: TreeItem
var _tree: Tree
var _library: String
var _saved_at: int
const LIBRARY := "res://Combat.purr"
const API := "res://PurrShared.g.cs"


func _enter_tree() -> void:
	_start = Time.get_ticks_msec()
	_addon = Kit.addon_times()
	resource_saved.connect(func(r: Resource) -> void: print("panel_csharp: saved ", r.resource_path))


func _process(_delta: float) -> void:
	if Time.get_ticks_msec() - _start > LIMIT_MS:
		_finish("FAIL: C# panel test timed out after %d ms at step %d" % [LIMIT_MS, _step])
		return
	if _wait > 0:
		_wait -= 1
		return
	match _step:
		0:
			if EditorInterface.get_resource_filesystem().is_scanning():
				return
			var docks := EditorInterface.get_base_control().find_children("Cheetah", "PurrDock", true, false)
			if docks.is_empty():
				_finish("FAIL: no Cheetah panel in editor")
				return
			_tree = docks[0].find_children("", "Tree", true, false)[0] as Tree
			_library = FileAccess.get_file_as_string(LIBRARY)
			_save_library("namespace Combat; struct Stats {")
			_step = 20
		20:
			if not _error_at(LIBRARY):
				return
			if not FileAccess.get_file_as_string(API).contains(" CalculateDamage("):
				_finish("FAIL: a malformed edit removed the last valid C# declarations")
				return
			_save_library(_library.replace("CalculateDamage", "UpdatedDamage"))
			_step = 21
		21:
			var api := FileAccess.get_file_as_string(API)
			if not api.contains(" UpdatedDamage(") or api.contains(" CalculateDamage("):
				return
			print("Godot C# external library rename in %d ms" % [Time.get_ticks_msec() - _saved_at])
			_step = 22
		22:
			if not _error_at("res://Target.cs"):
				return
			_save_library(_library)
			_step = 23
		23:
			if not FileAccess.get_file_as_string(API).contains(" CalculateDamage(") or _error_at("res://Target.cs"):
				return
			var game := PurrBuild.SOURCE.path_join("game.purr")
			if not FileAccess.file_exists(game) or not FileAccess.get_file_as_string(game).contains("Combat.CalculateDamage("):
				return
			print("ok: Godot C# editor recovered a malformed file, a stale call and the repaired lowering")
			EditorInterface.open_scene_from_path("res://arena.tscn")
			_wait = 5
			_step = 24
		24:
			# A scene saved after a check that lowered the match, whose scripts the next check runs. (Godot goes on with its
			# frames as it saves, and so with this: it waits)
			_wait = LIMIT_MS
			EditorInterface.mark_scene_as_unsaved()
			var saved := EditorInterface.save_scene()
			_wait = 0
			if saved != OK:
				_finish("FAIL: could not save the scene (%s)" % error_string(saved))
				return
			_step = 25
		25:
			var f := FileAccess.open(BROKEN, FileAccess.WRITE)
			f.store_string("using Godot;\nusing PurrNet.Cheetah;\n\npublic partial class PanelBrokenCs : SimulatedIdentity { }\n")
			f.close()
			EditorInterface.get_resource_filesystem().update_file(BROKEN)
			var sc := load(BROKEN)
			if sc == null:
				_finish("FAIL: could not load " + BROKEN)
				return
			EditorInterface.edit_script(sc, 1, 0)
			EditorInterface.set_main_screen_editor("Script")
			_wait = 5
			_step = 10
		10:
			var cur_ed := EditorInterface.get_script_editor().get_current_editor()
			if cur_ed == null or cur_ed.get_base_editor() == null:
				_finish("FAIL: no script editor open for " + BROKEN)
				return
			var code := cur_ed.get_base_editor() as CodeEdit
			code.text = SOURCE
			code.grab_focus()
			var key := InputEventKey.new()
			key.keycode = KEY_S
			key.physical_keycode = KEY_S
			key.ctrl_pressed = true
			key.alt_pressed = true
			for pressed in [true, false]:
				key.pressed = pressed
				EditorInterface.get_base_control().get_viewport().push_input(key.duplicate())
			_step = 1
		1:
			var docks := EditorInterface.get_base_control().find_children("Cheetah", "PurrDock", true, false)
			if docks.is_empty():
				_finish("FAIL: no Cheetah panel in editor")
				return
			var dock := docks[0] as Control
			_tree = dock.find_children("", "Tree", true, false)[0] as Tree
			_row = _find_row(_tree.get_root())
			if _row == null:
				return
			make_bottom_panel_item_visible(dock)
			_wait = 10
			_step = 2
		2:
			var meta: Dictionary = _row.get_metadata(0)
			var diag_code := str(meta.get("code", ""))
			if not diag_code.begins_with("PCS") and not diag_code.begins_with("PGC"):
				_finish("FAIL: expected PCS/PGC diagnostic code for %s:%d, got %s" % [BROKEN, LINE, str(meta)])
				return
			var rect := _tree.get_item_area_rect(_row, 1)
			if rect.size == Vector2.ZERO:
				_finish("FAIL: diagnostic row has zero area rect")
				return
			var at := _tree.get_global_transform_with_canvas() * rect.get_center()
			for double in [false, true]:
				_click(at, true, double)
				_click(at, false, false)
			_wait = 10
			_step = 3
		3:
			var editor := EditorInterface.get_script_editor()
			var current := editor.get_current_script()
			if current == null or current.resource_path != BROKEN:
				_finish("FAIL: double-click opened %s instead of %s" % [current.resource_path if current else "none", BROKEN])
				return
			var code := editor.get_current_editor().get_base_editor() as CodeEdit
			if code.get_caret_line() != LINE - 1:
				_finish("FAIL: caret opened at line %d instead of %d" % [code.get_caret_line() + 1, LINE])
				return
			if code.get_line_background_color(LINE - 1) != PurrLineTints.ERROR:
				_finish("FAIL: the problem's line %d should be tinted, and is %s" % [LINE, code.get_line_background_color(LINE - 1)])
				return
			var meta: Dictionary = _row.get_metadata(0)
			_finish("ok: PurrDock surfaced %s at %s:%d and double-click navigated to line %d" % [
				str(meta.get("code", "")), BROKEN, LINE, LINE])


func _save_library(text: String) -> void:
	_saved_at = Time.get_ticks_msec()
	var f := FileAccess.open(LIBRARY, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _error_at(path: String) -> bool:
	if _tree.get_root() == null:
		return false
	for row in _tree.get_root().get_children():
		var d = row.get_metadata(0)
		if d is Dictionary and d.get("severity", "") == "error" and d.get("file", "") == path:
			return true
	return false


func _find_row(item: TreeItem) -> TreeItem:
	if item == null:
		return null
	for row in item.get_children():
		var d = row.get_metadata(0)
		if d is Dictionary and str(d.get("file", "")).to_lower() == BROKEN.to_lower() and int(d.get("line", 0)) == LINE:
			return row
	return null


func _click(at: Vector2, pressed: bool, double: bool) -> void:
	var e := InputEventMouseButton.new()
	e.button_index = MOUSE_BUTTON_LEFT
	e.pressed = pressed
	e.double_click = double
	e.position = at
	e.global_position = at
	e.button_mask = MOUSE_BUTTON_MASK_LEFT if pressed else 0
	EditorInterface.get_base_control().get_viewport().push_input(e)


func _finish(result: String) -> void:
	set_process(false)
	var written: String = Kit.addon_written(_addon)
	if result.begins_with("ok") and written != "":
		result = "FAIL: " + written
	(print if result.begins_with("ok") else printerr).call(result)
	EditorInterface.get_base_control().get_tree().quit(0 if result.begins_with("ok") else 1)
