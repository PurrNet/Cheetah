## What the script editor does for the attributes (`#@simulate`), in a real editor with no window (run.cmake, MODE=marks):
## what it offers as they are typed, their colours, and Project > Tools > Cheetah: Update Scripts, which writes the old
## calls as attributes in the scripts that are open, with what isn't saved of them, and in those that aren't.
@tool
extends EditorPlugin

const LIMIT_MS := 90000
const OPEN := "res://marks_open.gd"
const SHUT := "res://marks_shut.gd"
const UNUSED := "debug/gdscript/warnings/unused_signal"

# (With the line ends the script editor has, however this file was checked out)
static var OLD := """class_name %s
extends SimulatedIdentity

signal damaged(amount: int)

var hp := 3


func _ready() -> void:
	Simulated.on(tick, _move)   # every tick
	Simulated.on(damaged, _on_damaged)
	Simulated.local(damaged, _flash)


func _move(delta: float) -> void:
	position.x += delta


func _on_damaged(amount: int) -> void:
	hp -= amount


func _flash(_amount: int) -> void:
	pass
""".replace("\r\n", "\n")

static var NEW := """class_name %s
extends SimulatedIdentity

signal damaged(amount: int)

var hp := 3


#@simulate   # every tick
func _move(delta: float) -> void:
	position.x += delta


#@on(damaged)
func _on_damaged(amount: int) -> void:
	hp -= amount


#@on(damaged) @local
func _flash(_amount: int) -> void:
	pass
""".replace("\r\n", "\n")

const UNSAVED := "\n\nfunc unsaved() -> int:\n\treturn 1\n"

const TYPING := """class_name MarksTyped
extends MarksShut

var heat := 0.0
var _seen := 0


%s
func _burn(_delta: float) -> void:
	heat += 1.0


func _cool() -> void:
	pass
"""

const FIELD_OF := "class_name MarksTyped\nextends SimulatedIdentity\n\n%s\nvar aim := Vector3.ZERO\n"
const INPUT := "class_name MarksInput\nextends SimulatedInput\n\n%s\nvar look := Vector2.ZERO\n"
const SYSTEM := "class_name MarksSystem\nextends SimulatedSystem\n\n\n%s\nstatic func _burn(_delta: float) -> void:\n\tpass\n"

# [the script, the attribute line with the caret at `|`, what must be offered, what must not be]
const OFFERS := [
	[TYPING, "#@|", ["@simulate", "@on(…)", "@on_changed(…)", "@command", "@view_call", "@should_predict"], ["@local", "@after(…)", "@position", "@absolute"]],
	[TYPING, "#@si|", ["@simulate"], ["@position"]],
	[TYPING, "#@should_predict @|", [], ["@after(…)", "@local", "@dev"]],
	[TYPING, "#@simulate @|", ["@after(…)", "@before(…)"], ["@local", "@simulate", "@sender", "@on(…)"]],
	[TYPING, "#@on(damaged) @|", ["@local", "@verified", "@after(…)"], ["@sender", "@simulate"]],
	[TYPING, "#@on(damaged) @local @|", ["@verified"], ["@local"]],
	[TYPING, "#@command @|", ["@with_ownership", "@sender", "@secret", "@dev", "@local"], ["@after(…)", "@verified"]],
	[TYPING, "#@on(|", ["damaged", "spawned", "destroyed", "Simulated.player_joined", "Chunks.loading", "MarksEvents.round_over"], ["tick"]],
	[TYPING, "#@on(Simulated.|", ["Simulated.player_joined", "Simulated.player_left"], ["damaged", "Chunks.loading"]],
	[TYPING, "#@on(MarksEvents.|", ["MarksEvents.round_over"], ["damaged"]],
	[TYPING, "#@on_changed(|", ["heat", "hp"], ["_seen"]],
	[TYPING, "#@simulate @after(|", ["_cool", "Stages.PHYSICS"], ["_burn"]],
	[TYPING, "#@simulate   # of mine @|", [], ["@simulate", "@after(…)"]],
	[TYPING, "# a comment @|", [], ["@simulate"]],
	[FIELD_OF, "#@|", ["@position", "@rotation"], ["@simulate", "@absolute", "@on(…)", "@should_predict"]],
	[INPUT, "#@|", ["@absolute", "@dont_extrapolate", "@accumulate"], ["@simulate", "@position"]],
	[SYSTEM, "#@|", ["@simulate", "@should_predict"], ["@position"]],
	[SYSTEM, "#@on(MarksShut.|", ["MarksShut.damaged"], ["damaged"]],
]

var _step := 0
var _wait := 0
var _start := 0


func _enter_tree() -> void:
	_start = Time.get_ticks_msec()


func _process(_delta: float) -> void:
	if Time.get_ticks_msec() - _start > LIMIT_MS:
		return _finish("FAIL: the test didn't finish in %d ms, at step %d" % [LIMIT_MS, _step])
	if _wait > 0:
		_wait -= 1
		return
	match _step:
		0:
			if EditorInterface.get_resource_filesystem().is_scanning():
				return
			for path: String in [OPEN, SHUT]:
				_write(path, OLD % path.get_file().get_basename().to_pascal_case())
				EditorInterface.get_resource_filesystem().update_file(path)
			_step = 4
		4:
			if not ProjectSettings.get_global_class_list().any(func(c: Dictionary) -> bool: return c.path == SHUT):
				return
			var wrong := _offers()
			if wrong != "":
				return _finish("FAIL: " + wrong)
			# The script that is open, and a line typed in it as a developer types it
			EditorInterface.edit_script(load(OPEN), 1, 0)
			EditorInterface.set_main_screen_editor("Script")
			_wait = 10
			_step = 1
		1:
			var code := _code()
			if code == null:
				return
			code.grab_focus()
			var line := code.get_line_count() - 1
			code.insert_text("\n\n\nfunc unsaved(_delta: float) -> void:\n\tpass\n", line, code.get_line(line).length())
			code.set_caret_line(line + 2)
			code.set_caret_column(0)
			for c in "#@sim":
				_type(c)
			_wait = 5
			_step = 2
		2:
			var code := _code()
			code.request_code_completion(true)
			var given := code.get_code_completion_options().map(func(o: Dictionary) -> String: return o.display_text)
			if given != ["@simulate"]:
				return _finish("FAIL: `#@sim` should be offered `@simulate` alone, and has %s" % [given])
			code.confirm_code_completion()
			var its := code.get_line(code.get_caret_line())
			if its != "#@simulate":
				return _finish("FAIL: what was offered for `#@sim` should make the line `#@simulate`, not `%s`" % its)
			var wrong := _colors(code)
			if wrong != "":
				return _finish("FAIL: " + wrong)
			# The old calls, with an edit that isn't saved
			code.text = OLD % "MarksOpen" + UNSAVED
			ProjectSettings.set_setting(UNUSED, 1)
			var tool := _tools("Cheetah: Update Scripts")
			if tool.is_empty():
				return _finish("FAIL: there's no Project > Tools > Cheetah: Update Scripts")
			tool[0].index_pressed.emit(tool[1])
			_wait = 5
			_step = 3
		3:
			var code := _code()
			if code.text != NEW % "MarksOpen" + UNSAVED:
				return _finish("FAIL: Update Scripts left the open script as:\n" + code.text)
			if _read(OPEN) != OLD % "MarksOpen":
				return _finish("FAIL: Update Scripts wrote the open script's file, which is its Save's to write:\n" + _read(OPEN))
			if _read(SHUT) != NEW % "MarksShut":
				return _finish("FAIL: Update Scripts left the script that isn't open as:\n" + _read(SHUT))
			if (load(SHUT) as GDScript).source_code != NEW % "MarksShut":
				return _finish("FAIL: the script that isn't open would open as it was before Update Scripts")
			if int(ProjectSettings.get_setting(UNUSED)) != 0:
				return _finish("FAIL: Update Scripts should turn %s off: Godot would warn of a signal that only `#@on(...)` names" % UNUSED)
			code.undo()
			if code.text != OLD % "MarksOpen" + UNSAVED:
				return _finish("FAIL: one Undo should take Update Scripts back, and left:\n" + code.text)
			code.redo()
			if code.text != NEW % "MarksOpen" + UNSAVED:
				return _finish("FAIL: Redo should do Update Scripts again, and left:\n" + code.text)
			# Its Save (Ctrl+Alt+S), as which Godot also reads the state of every script view
			var key := InputEventKey.new()
			key.keycode = KEY_S
			key.physical_keycode = KEY_S
			key.ctrl_pressed = true
			key.alt_pressed = true
			for pressed in [true, false]:
				key.pressed = pressed
				EditorInterface.get_base_control().get_viewport().push_input(key.duplicate())
			_step = 5
		5:
			if _read(OPEN) != NEW % "MarksOpen" + UNSAVED:
				return
			var wrong := _colors(_code())
			if wrong != "":
				return _finish("FAIL: once the script is saved, " + wrong)
			_finish("ok: the script editor offers %d places their attributes, colours them, and Update Scripts wrote the old calls as attributes, open or not" % OFFERS.size())


func _offers() -> String:
	for one: Array in OFFERS:
		var mark: String = one[1]
		var text: String = one[0] % mark.replace("|", "")
		var line := text.substr(0, text.find(mark.get_slice("|", 0))).count("\n")
		var given := PurrMarkHelp.offered(text, line, mark.find("|")).map(func(o: Array) -> String: return o[1])
		for want: String in one[2]:
			if not want in given:
				return "`%s` should be offered `%s`, and has %s" % [mark, want, given]
		for not_this: String in one[3]:
			if not_this in given:
				return "`%s` shouldn't be offered `%s`, and has %s" % [mark, not_this, given]
	return ""


# The colours the script editor gives `#@on(damaged) @local   # mine`, and a comment's line
func _colors(code: CodeEdit) -> String:
	const LINE := "#@on(damaged) @local   # mine"
	code.text = "extends Node\n%s\n# only a comment\n" % LINE
	var settings := EditorInterface.get_editor_settings()
	var mark: Color = settings.get_setting("text_editor/theme/highlighting/gdscript/annotation_color")
	var comment: Color = settings.get_setting("text_editor/theme/highlighting/comment_color")
	var plain: Color = settings.get_setting("text_editor/theme/highlighting/text_color")
	var shown := code.syntax_highlighter.get_line_syntax_highlighting(1)
	for want: Array in [["#@on", mark], ["damaged", plain], ["local", mark], ["# mine", comment]]:
		var is_now := _color_at(shown, LINE.find(want[0]))
		if is_now != want[1]:
			return "`%s` of `%s` should be %s in the script editor, and is %s" % [want[0], LINE, want[1], is_now]
	if _color_at(code.syntax_highlighter.get_line_syntax_highlighting(2), 3) != comment:
		return "a comment that is no attribute should keep a comment's colour"
	return ""


func _color_at(shown: Dictionary, column: int) -> Color:
	var its := Color.TRANSPARENT
	for at: int in shown:
		if at <= column:
			its = shown[at].get("color", Color.TRANSPARENT)
	return its


func _code() -> CodeEdit:
	var view := EditorInterface.get_script_editor().get_current_editor()
	return view.get_base_editor() as CodeEdit if view else null


# A key of the keyboard, as the editor's window has it
func _type(c: String) -> void:
	var key := InputEventKey.new()
	key.unicode = c.unicode_at(0)
	for pressed in [true, false]:
		key.pressed = pressed
		EditorInterface.get_base_control().get_viewport().push_input(key.duplicate())


# [the menu that has the item, the item's index], [] for none
func _tools(item: String) -> Array:
	for menu: PopupMenu in EditorInterface.get_base_control().find_children("", "PopupMenu", true, false):
		for i in menu.item_count:
			if menu.get_item_text(i) == item:
				return [menu, i]
	return []


func _read(path: String) -> String:
	return FileAccess.get_file_as_string(path).replace("\r", "")


func _write(path: String, text: String) -> void:
	var f := FileAccess.open(path, FileAccess.WRITE)
	f.store_string(text)
	f.close()


func _finish(said: String) -> void:
	_step = -1
	set_process(false)
	if said.begins_with("ok"):
		print(said)
	else:
		printerr(said)
	get_tree().quit(0 if said.begins_with("ok") else 1)
