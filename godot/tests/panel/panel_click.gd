## The Cheetah panel, clicked as a developer clicks it, in a real editor with no window (run.cmake, MODE=panel): a
## simulated script with a problem is typed into the script editor and saved with its Save (Ctrl+Alt+S), the Purr
## plugin checks it and lists the problem, and a double-click on its row, sent as the mouse's events to the editor's
## window, must open the script in the script editor at the problem's line. A scene saved is checked as a script is.
@tool
extends EditorPlugin

const Kit := preload("res://tests/test_kit.gd")
const BROKEN := "res://panel_broken.gd"
const SOURCE := "class_name PanelBroken\nextends SimulatedIdentity\n\nvar ok := 1.0\n\n#@simulate\nfunc _step(_delta: float) -> void:\n\tok += missing\n\nfunc _process(_delta: float) -> void:\n\tself.ok += 1.0\n"
const LINE := 11        # local write, PGD0099
const LIMIT_MS := 60000
const NOTES := "res://notes.txt"   # its tab comes before the scripts': they're in the order of their names
const GODOT_LINE := 8   # an unknown name, which is an error of Godot's own too
const FILE_TIME_MS := 1100   # a file written again after this has another modified time
const LONG := "res://panel_long.gd"
const PLAIN := "res://panel_plain.gd"
const PLAIN_SOURCE := "extends Node3D\n\n\nfunc _process(delta):\n\trotate_y(delta)\n"
const LONG_LINE := 300
const SYSTEM_LINES := {"Long_Tick": LONG_LINE, "Other_Tick": 2, "Gone_Tick": 3}   # each profiled system's, in LONG

var _step := 0
var _wait := 0
var _start := 0
var _addon := {}   # when each of the addon's scripts was last written
var _row: TreeItem
var _tree: Tree
var _api: GDScript
var _saved_at: int
var _profile: PurrProfileTab
var _godot_checks := 0
var _build: PurrBuild
var _tints := PurrLineTints.new()
const SCALE := "res://libs/live"
const COUNT := 256


func _enter_tree() -> void:
	_start = Time.get_ticks_msec()
	_addon = Kit.addon_times()
	resource_saved.connect(func(r: Resource) -> void: print("panel test: the editor saved ", r.resource_path))
	# A save from code (ResourceSaver.save) isn't one the editor tells its plugins of: the test saves as a developer does


func _process(_delta: float) -> void:
	if Time.get_ticks_msec() - _start > LIMIT_MS:
		_finish("FAIL: the panel test didn't finish in %d ms, at step %d" % [LIMIT_MS, _step])
		return
	if _wait > 0:
		_wait -= 1
		return
	match _step:
		0:
			# The editor is up when its filesystem has been scanned once
			if EditorInterface.get_resource_filesystem().is_scanning():
				return
			# Godot 4.8's window is 64 by 64 with no display, and what lies past its edge hears no mouse
			var window := EditorInterface.get_base_control().get_window()
			window.size = window.size.max(Vector2i(1024, 600))
			# A text file before the scripts there, opened as a double-click in the FileSystem dock opens it
			_write(NOTES, "Notes\n")
			EditorInterface.get_resource_filesystem().update_file(NOTES)
			EditorInterface.get_file_system_dock().navigate_to_path(NOTES)
			_wait = 5
			_step = 16
		16:
			(EditorInterface.get_file_system_dock().find_children("", "Tree", true, false)[0] as Tree).item_activated.emit()
			if EditorInterface.get_script_editor().get_open_script_editors().size() != 1:
				_finish("FAIL: %s didn't open in the script editor" % NOTES)
				return
			# A simulated script, opened in the script editor, its text typed in and saved with the editor's Save
			# (Ctrl+Alt+S): the editor tells its plugins, and the Cheetah plugin checks it
			var f := FileAccess.open(BROKEN, FileAccess.WRITE)
			f.store_string("class_name PanelBroken\nextends SimulatedIdentity\n")
			f.close()
			EditorInterface.get_resource_filesystem().update_file(BROKEN)
			EditorInterface.edit_script(load(BROKEN), 1, 0)
			EditorInterface.set_main_screen_editor("Script")
			_wait = 5
			_step = 10
		10:
			if EditorInterface.get_script_editor().get_open_script_editors()[0].is_class(PurrLineTints.SCRIPT_VIEW):
				_finish("FAIL: %s should be open before %s in the script editor" % [NOTES, BROKEN])
				return
			var code := EditorInterface.get_script_editor().get_current_editor().get_base_editor() as CodeEdit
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
				_finish("FAIL: there's no Cheetah panel in the editor: the Cheetah plugin didn't add it")
				return
			var dock := docks[0] as Control
			# The PurrNet project's link is on the panel, where a project with nothing but the Purr autoload reaches it
			var link := ""
			for b in dock.find_children("", "Button", true, false):
				if (b as Button).text in ["Sign In & Link Free Project", "Link Free Project", "Unlink"]:
					link = (b as Button).text
			if link == "":
				# The panel attaches its optional row once the initial script scan settles.
				if Time.get_ticks_msec() - _start > LIMIT_MS - 1000:
					_finish("FAIL: the Cheetah panel has no PurrNet project link (Sign In & Link Free Project, or the linked project's Unlink)")
				return
			_tree = dock.find_children("", "Tree", true, false)[0] as Tree
			_row = _find_row(_tree.get_root())
			if _row == null or _find_row(_tree.get_root(), GODOT_LINE, "PGD0134") == null:
				return                               # the check runs purr: wait for its row
			make_bottom_panel_item_visible(dock)
			_wait = 10
			_step = 2
		2:
			var rect := _tree.get_item_area_rect(_row, 1)
			if rect.size == Vector2.ZERO:
				_finish("FAIL: the problem's row has no place on the screen")
				return
			var at := _tree.get_global_transform_with_canvas() * rect.get_center()
			# The row is the developer's to click only where nothing lies over it: the toast of the problem did, while
			# the list was the panel's last two rows, and took the clicks with the script left where it was
			var window := EditorInterface.get_base_control().get_viewport()
			var move := InputEventMouseMotion.new()
			move.position = at
			move.global_position = at
			window.push_input(move)
			var over := window.gui_get_hovered_control()
			if over != _tree:
				_finish("FAIL: the problem's row, at %s, is under %s, which takes its clicks: the list needs room above the editor's toasts (PurrDock._init)" % [
					at, "%s %s" % [over.get_class(), EditorInterface.get_base_control().get_path_to(over)] if over else "nothing"])
				return
			for double in [false, true]:
				_click(at, true, double)
				_click(at, false, false)
			_wait = 10
			_step = 3
		3:
			var editor := EditorInterface.get_script_editor()
			var current := editor.get_current_script()
			if current == null or current.resource_path != BROKEN:
				_finish("FAIL: the double-click opened %s, not %s" % [current.resource_path if current else "no script", BROKEN])
				return
			var code := editor.get_current_editor().get_base_editor() as CodeEdit
			if code.get_caret_line() != LINE - 1:
				_finish("FAIL: the script opened at line %d, not the problem's line %d" % [code.get_caret_line() + 1, LINE])
				return
			if code.get_line_background_color(LINE - 1).a <= 0.0 or code.get_line_background_color(LINE - 2).a > 0.0:
				_finish("FAIL: the problem's line %d should be tinted in the script editor, and no other: line %d is %s, line %d %s" % [
					LINE, LINE, code.get_line_background_color(LINE - 1), LINE - 1, code.get_line_background_color(LINE - 2)])
				return
			# Godot checks an edited text itself a moment later, and clears every line's background: first with a line
			# added above and not saved, then with it taken back
			PurrLineTints._validated(editor.get_current_editor()).connect(func() -> void: _godot_checks += 1)
			code.set_caret_line(0)
			code.set_caret_column(0)
			code.insert_text_at_caret("\n")
			_step = 14
		14:
			if _godot_checks < 1:
				return
			var code := EditorInterface.get_script_editor().get_current_editor().get_base_editor() as CodeEdit
			if code.get_line_background_color(LINE - 1).a > 0.0:
				_finish("FAIL: line %d is tinted, and the problem's line moved down with an edit since the check" % LINE)
				return
			_godot_checks = 0
			code.undo()
			_step = 15
		15:
			if _godot_checks < 1:
				return
			var code := EditorInterface.get_script_editor().get_current_editor().get_base_editor() as CodeEdit
			if code.get_line_background_color(LINE - 1).a <= 0.0:
				_finish("FAIL: the problem's line %d lost its tint when Godot checked the script itself" % LINE)
				return
			_step = 17 if EditorInterface.get_script_editor().has_method("reload_open_files") else 19   # Not in Godot 4.4
		17:
			_write_outside("\n" + SOURCE)
			_step = 18
		18:
			if _godot_checks < 1:
				return
			if _tinted() != []:
				_finish("FAIL: lines %s are tinted, and the script changed outside Godot since the check" % [_tinted()])
				return
			_write_outside(SOURCE)
			_step = 19
		19:
			if _godot_checks < 1:
				return
			if _tinted() != [GODOT_LINE, LINE]:
				_finish("FAIL: lines %d and %d should be tinted in the text that was checked, and are %s" % [GODOT_LINE, LINE, _tinted()])
				return
			# An action added to the InputMap (Project Settings > Input Map) is checked again: the panel's rows come back
			_tree.clear()
			ProjectSettings.set_setting("input/panel_test_jump", {"deadzone": 0.5, "events": []})
			_step = 4
		4:
			if _find_row(_tree.get_root()) == null:
				return                               # the check runs purr: wait for its row
			# So is a scene as it's saved
			EditorInterface.open_scene_from_path(ProjectSettings.get_setting("application/run/main_scene"))
			_wait = 5
			_step = 24
		24:
			_tree.clear()
			EditorInterface.save_scene()
			_step = 25
		25:
			if _find_row(_tree.get_root()) == null:
				return
			# Write externally, with no editor notification or manual recheck.
			_save_library("OldName")
			_step = 5
		5:
			if not FileAccess.file_exists("res://PanelLibrary.purr.gd"):
				return
			_api = load("res://PanelLibrary.purr.gd")
			if not _api.has_method("old_name"):
				_finish("FAIL: the new library has no old_name")
				return
			_save_library("NewName")
			_step = 6
		6:
			if not _api.has_method("new_name") or _api.has_method("old_name"):
				return
			print("Library refresh in %d ms" % [Time.get_ticks_msec() - _saved_at])
			_step = 7
		7:
			if not _removed("res://panel.purr", "res://PanelLibrary.purr.gd"):
				return
			# Package-only project. The last of 256 files changes repeatedly while
			# the editor is live. No scripts, project settings or user resources are saved.
			DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(SCALE))
			_write(SCALE.path_join("purr.packages"), "package LiveRules\n")
			for i in COUNT:
				_write(SCALE.path_join("rule%d.purr" % i),
					"namespace LiveRules; int Rule%d(int value) { return value; }" % i)
			_write("res://purr.packages", "./libs/live\n")
			_saved_at = Time.get_ticks_msec()
			_step = 8
		8:
			if not FileAccess.file_exists("res://LiveRules.purr.gd"):
				return
			var api := FileAccess.get_file_as_string("res://LiveRules.purr.gd")
			if api.count("static func ") != COUNT:
				_finish("FAIL: package generated %d of %d helpers" % [api.count("static func "), COUNT])
				return
			print("Package of %d files first imported in %d ms" % [COUNT, Time.get_ticks_msec() - _saved_at])
			_saved_at = Time.get_ticks_msec()
			for i in 12:
				_write(SCALE.path_join("rule%d.purr" % [COUNT - 1]),
					"namespace LiveRules; int Revised%d() { return 1; }" % [100 + i])
			_step = 9
		9:
			var api := FileAccess.get_file_as_string("res://LiveRules.purr.gd")
			if not api.contains("revised_111("):
				return
			if api.contains("rule_255(") or api.count("static func ") != COUNT:
				_finish("FAIL: stale names after consecutive package edits")
				return
			print("Live package refresh after 12 rapid saves in %d ms" % [Time.get_ticks_msec() - _saved_at])
			_step = 11
		11:
			if not _removed("res://purr.packages", "res://LiveRules.purr.gd"):
				return
			var wrong := _travel_tab()
			if wrong != "":
				_finish("FAIL: the Time Travel tab: " + wrong)
				return
			wrong = _profile_shows()
			if wrong != "":
				_finish("FAIL: the profiler tab: " + wrong)
				return
			# An ordinary script, open in the script editor, made simulated from its window
			_write(PLAIN, PLAIN_SOURCE)
			EditorInterface.get_resource_filesystem().update_file(PLAIN)
			EditorInterface.edit_script(load(PLAIN), 1, 0)
			_wait = 5
			_step = 30
		30:
			var code := EditorInterface.get_script_editor().get_current_editor().get_base_editor() as CodeEdit
			var purr := get_tree().root.find_children("*", "EditorPlugin", true, false).filter(func(n: Node) -> bool: return n.has_method("_make_simulated"))[0] as EditorPlugin
			code.insert_text_at_caret("# typed\n")
			purr._make_simulated(PackedStringArray([PLAIN]))
			if purr._port.visible:
				_finish("FAIL: Make Simulated opened on a script with changes that aren't saved")
				return
			code.undo()
			purr._make_simulated(PackedStringArray([PLAIN]))
			var window: ConfirmationDialog = purr._port
			if not window.visible or window.get_ok_button().disabled or not window.changes.get_parsed_text().contains("+ extends SimulatedIdentity"):
				_finish("FAIL: Make Simulated's window should show the change, and has: %s" % window.changes.get_parsed_text())
				return
			if FileAccess.get_file_as_string(PLAIN) != PLAIN_SOURCE:
				_finish("FAIL: Make Simulated wrote %s before Apply" % PLAIN)
				return
			window.get_ok_button().pressed.emit()
			var text := FileAccess.get_file_as_string(PLAIN)
			if not text.contains("#@simulate\nfunc _update(") or code.text != text or not _tints.unsaved().is_empty():
				_finish("FAIL: Apply should write %s and show it in its open editor, saved. On the disk:\n%s\nIn the editor:\n%s" % [PLAIN, text, code.text])
				return
			_profile = _profile_tab()
			_wait = 5
			_step = 12
		12:
			var names := _profile._tree.get_root().get_child(0).get_children().map(func(r: TreeItem) -> String: return r.get_text(0).get_slice(" ", 0))
			if names != ["Long_Tick", "Other_Tick"]:
				_finish("FAIL: the profiler tab's rows should be Long_Tick and Other_Tick, the slowest first, and are %s" % [names])
				return
			var row := _profile._tree.get_root().get_child(0).get_child(0)
			var at := _profile._tree.get_global_transform_with_canvas() * _profile._tree.get_item_area_rect(row, 0).get_center()
			# The game's numbers come four times a second: one lands in the middle of the double-click, and turns the order
			for double in [false, true]:
				_click(at, true, double)
				_profiled(_profile, {"Long_Tick": 3.0, "Other_Tick": 6.0})
				_click(at, false, false)
			if row.get_index() != 1 or _profile._tree.get_selected() != row:
				_finish("FAIL: the profiler tab's row should be second now, still selected, and is at %d, with %s selected" % [
					row.get_index(), _profile._tree.get_selected()])
				return
			_wait = 10
			_step = 13
		13:
			_profile.queue_free()
			var editor := EditorInterface.get_script_editor()
			var current := editor.get_current_script()
			if not editor.is_visible_in_tree() or current == null or current.resource_path != LONG:
				_finish("FAIL: a double-click on the profiler tab's row should show %s in the Script screen: that's %s, with %s" % [
					LONG, "shown" if editor.is_visible_in_tree() else "hidden", current.resource_path if current else "no script"])
				return
			var code := editor.get_current_editor().get_base_editor() as CodeEdit
			if code.get_caret_line() != LONG_LINE - 1 or code.get_first_visible_line() > LONG_LINE - 1 or code.get_last_full_visible_line() < LONG_LINE - 1:
				_finish("FAIL: the profiler tab's row is line %d, and the script opened at line %d, showing %d to %d" % [
					LONG_LINE, code.get_caret_line() + 1, code.get_first_visible_line() + 1, code.get_last_full_visible_line() + 1])
				return
			EditorInterface.set_plugin_enabled("purr", false)
			_wait = 5
			_step = 20
		20:
			if _tinted() != [] or _broken_code().get_line_background_color(GODOT_LINE - 1).a <= 0.0:
				_finish("FAIL: with the plugin off, lines %s are tinted, and Godot's own error at line %d is %s" % [
					_tinted(), GODOT_LINE, _broken_code().get_line_background_color(GODOT_LINE - 1)])
				return
			if not EditorInterface.get_script_editor().has_method("reload_open_files"):   # Godot 4.4
				_step = 23
				return
			# A check reads the script, which then changes outside Godot before its problems are shown
			_build = PurrBuild.new()
			_build.run(false)
			_write_outside("\n" + SOURCE)
			_step = 21
		21:
			if _godot_checks < 1:
				return
			_tints.show(_build.diagnostics, _build.texts)
			if _tinted() != []:
				_finish("FAIL: lines %s are tinted, and the script changed after the check read it" % [_tinted()])
				return
			_write_outside(SOURCE)
			_step = 22
		22:
			if _godot_checks < 1:
				return
			if _tinted() != [GODOT_LINE, LINE]:
				_finish("FAIL: lines %d and %d should be tinted in the text the check read, and are %s" % [GODOT_LINE, LINE, _tinted()])
				return
			_step = 23
		23:
			_finish("ok: the Cheetah panel listed %s:%d, a double-click opened the script there with the line tinted, and an InputMap change and a saved scene checked again" % [BROKEN, LINE])


func _broken_code() -> CodeEdit:
	return PurrLineTints._script_views()[0].get_base_editor() as CodeEdit


# BROKEN's lines with a tint of Cheetah's
func _tinted() -> Array:
	var code := _broken_code()
	return range(1, code.get_line_count() + 1).filter(
		func(line: int) -> bool: return code.get_line_background_color(line - 1) in [PurrLineTints.ERROR, PurrLineTints.WARNING])


# BROKEN written by another program, and read again as Godot does when its window is entered
func _write_outside(text: String) -> void:
	OS.delay_msec(FILE_TIME_MS)
	_write(BROKEN, text)
	_godot_checks = 0
	EditorInterface.get_script_editor().call("reload_open_files")


# The debugger's profiler tab (purr_profile_tab.gd) over the 3D screen, with a system of a script too long to show whole
func _profile_tab() -> PurrProfileTab:
	_write(LONG, "extends Node\n" + "# A line\n".repeat(LONG_LINE * 2))
	EditorInterface.get_resource_filesystem().update_file(LONG)
	EditorInterface.set_main_screen_editor("3D")
	var tab := PurrProfileTab.new()
	EditorInterface.get_base_control().add_child(tab)
	tab.size = Vector2(900, 300)
	# Then the order turns round, and one is in the game no more
	_profiled(tab, {"Gone_Tick": 9.0, "Other_Tick": 6.0, "Long_Tick": 3.0})
	_profiled(tab, {"Long_Tick": 6.0, "Other_Tick": 3.0})
	return tab


# The tab shows what the game says of the span chosen: its sentences, and each row's columns as they come, a view's of a
# frame and a system that didn't run among them. What a pause leaves is the game's (tests/test_profile_window.c)
func _profile_shows() -> String:
	var tab := PurrProfileTab.new()
	EditorInterface.get_base_control().add_child(tab)
	var rows := {"systems": [["Player._step", 1.5], ["Idle._step", 0.0]], "views": [["Player._process", 0.25]]}
	tab.take([_measured("second", "Rollbacks: none", rows), _measured("five", "", rows), _measured("all", "", rows)])
	tab._show()
	var wrong := ""
	if tab._summary.text != "second\nRollbacks: none":
		wrong = "it should say `second` and then `Rollbacks: none`, and says: " + tab._summary.text
	tab._span.select(2)
	tab._show()
	if tab._summary.text != "all":
		wrong = "Since Clear should say `all`, and says: " + tab._summary.text
	var heads := tab._tree.get_root().get_children()
	var words := func(row: TreeItem) -> Array: return range(1, 6).map(func(c: int) -> String: return row.get_text(c))
	if heads[0].get_child_count() != 2 or words.call(heads[0].get_child(1)) != ["0.0 a", "0.0 b", "0.0 c", "0.0 d", "0.0 e"] \
			or words.call(heads[1].get_child(0)) != ["0.25 a", "0.25 b", "0.25 c", "0.25 d", "0.25 e"]:
		wrong = "a row should have the columns the game gave it, one that didn't run too"
	tab.take([PackedByteArray(), PackedByteArray(), PackedByteArray()])
	if tab._spans.is_empty():
		wrong = "a game with nothing measured yet should leave the last numbers"
	tab.queue_free()
	return wrong


# What the game sends of a span, as platform/include/purr/embed.h lays it out: rows of [name, milliseconds]
var _number := 0
func _measured(summary: String, cost: String, rows: Dictionary) -> PackedByteArray:
	var to := StreamPeerBuffer.new()
	var text := func(s: String) -> void:
		to.put_u16(s.to_utf8_buffer().size())
		to.put_data(s.to_utf8_buffer())
	_number += 1
	for n in [1, _number, 0, 20, 4, 2, 60]:
		to.put_u32(n)
	for n in [1.0, 30.0, 10.0, 8.0, 9.0]:
		to.put_double(n)
	for s in [summary, cost, "Highest bar: 2.00 ms a tick"]:
		text.call(s)
	to.put_u32(1)
	to.put_double(2.0)
	for part in ["systems", "views"]:
		to.put_u32(rows[part].size())
		for r in rows[part]:
			to.put_double(r[1])
			to.put_double(0.5)
			to.put_u32(SYSTEM_LINES.get(r[0], 0))
			to.put_u32(1)
			text.call(r[0])
			text.call(LONG if r[0] in SYSTEM_LINES else "")
			for c in "abcde":
				text.call("%s %s" % [r[1], c])
	return to.data_array


# A read lands in the tab: the milliseconds each system took
func _profiled(tab: PurrProfileTab, took: Dictionary) -> void:
	var names := took.keys()
	names.sort_custom(func(a: String, b: String) -> bool: return took[a] > took[b])
	var bytes := _measured("", "", {"systems": names.map(func(n: String) -> Array: return [n, took[n]]), "views": []})
	tab.take([bytes, bytes, bytes])
	tab._show()


# The debugger's Time Travel tab (purr_travel_tab.gd), told states as the game tells them: which buttons can be
# pressed, what each says to the game, and the tick a click on the bar asks for
func _travel_tab() -> String:
	var tab := PurrTravelTab.new()
	var said: Array = []
	tab.say = func(what: String, data: Array) -> void: said.append([what, data])
	EditorInterface.get_base_control().add_child(tab)
	tab.size = Vector2(900, 200)
	if not tab.buttons.values().all(func(b: Button) -> bool: return b.disabled):
		tab.queue_free()
		return "a button can be pressed with no game playing"
	var live := {"state": PurrTravel.State.LIVE, "first": 100, "kept": 100, "last": 300, "shown": 300, "tick_rate": 60,
		"paused": false, "replaying": false, "playing": false, "followed": 0, "differs": 0, "unreadable": 0, "other_build": 0,
		"background": false, "why": "", "refused": "", "words": "Tick 300", "note": "",
		"can": PurrTravel.Can.PAUSE | PurrTravel.Can.SAVE | PurrTravel.Can.OPEN}
	var wrong := ""
	tab.started()
	tab.take(live, "")
	if tab.buttons.pause.disabled or not tab.buttons.step.disabled or not tab.buttons.continue.disabled:
		wrong = "a live match can be paused, and not stepped or continued"
	tab.buttons.pause.pressed.emit()
	var paused := live.duplicate()
	paused.merge({"state": PurrTravel.State.PAUSED, "paused": true, "shown": 200,
		"can": live.can | PurrTravel.Can.BACK | PurrTravel.Can.STEP | PurrTravel.Can.CONTINUE}, true)
	tab.take(paused, "")
	for key in ["back", "step", "continue", "pause"]:
		if tab.buttons[key].disabled:
			wrong = "%s can't be pressed in a paused match" % key
		tab.buttons[key].pressed.emit()
	if tab.bar.tick_at(tab.bar.size.x / 2.0) != 200 or tab.bar.tick_at(-50.0) != 100 or tab.bar.tick_at(5000.0) != 300:
		wrong = "the bar's middle is tick %d and its ends %d and %d" % [
			tab.bar.tick_at(tab.bar.size.x / 2.0), tab.bar.tick_at(-50.0), tab.bar.tick_at(5000.0)]
	var expected := ["pause", "back", "step", "continue", "resume"]
	var got := said.filter(func(s: Array) -> bool: return s[0] != "keep").map(func(s: Array) -> String:
		return "back" if s[0] == "show" and s[1] == [199] else s[0])
	if wrong == "" and got != expected:
		wrong = "its buttons said %s, not %s" % [got, expected]
	var odd := paused.duplicate()
	odd.merge({"state": PurrTravel.State.REPLAY, "replaying": true, "differs": 150, "note": "Tick 150 gives a different result",
		"can": PurrTravel.Can.PAUSE | PurrTravel.Can.BACK | PurrTravel.Can.STEP | PurrTravel.Can.OPEN}, true)
	tab.take(odd, "")
	if wrong == "" and (tab.note.text != odd.note or not tab.buttons.continue.disabled or tab.buttons.step.disabled):
		wrong = "a recording that differs at tick 150 says '%s'" % tab.note.text
	tab.queue_free()
	return wrong


# On Windows the scanner can still have the input open. Retry the deletion until it actually took
# effect, then wait for the plugin to remove the obsolete declaration on its own.
func _removed(source: String, declaration: String) -> bool:
	if FileAccess.file_exists(source):
		DirAccess.remove_absolute(ProjectSettings.globalize_path(source))
		return false
	return not FileAccess.file_exists(declaration)


func _save_library(method: String) -> void:
	_saved_at = Time.get_ticks_msec()
	_write("res://panel.purr", "namespace PanelLibrary; int %s() { return 1; }" % method)


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _find_row(item: TreeItem, line := LINE, code := "PGD0099") -> TreeItem:
	if item == null:
		return null
	for row in item.get_children():
		var d = row.get_metadata(0)
		if d is Dictionary and d.get("file", "") == BROKEN and int(d.get("line", 0)) == line and d.get("code") == code:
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
