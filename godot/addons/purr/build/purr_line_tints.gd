## The problems' lines in the script editor: each is tinted in the scripts open there, an error red, a warning or a hint
## amber, where the script's text is still the one that was checked.
@tool
class_name PurrLineTints
extends RefCounted

const ERROR := Color(0.9, 0.2, 0.2, 0.25)
const WARNING := Color(0.9, 0.7, 0.1, 0.2)
const SCRIPT_VIEW := "ScriptTextEditor"   # the class of a script's view; a text file's is another
# What a view says after Godot's own check of its text, which clears every line's background: 4.8's, and the one before it
const VALIDATED: Array[StringName] = [&"_validation_updated", &"edited_script_changed"]
const BEFORE := &"purr_before"   # a view's meta: its tinted lines, each with the background it had

var _problems: Array = []
var _texts := {}   # the text of each problem's file when it was checked


## A build's `diagnostics` and `hints`, and its `texts`
func show(problems: Array, texts: Dictionary) -> void:
	_problems = problems
	_texts.clear()
	for p in problems:
		if texts.has(p.file) and not _texts.has(p.file):
			_texts[p.file] = texts[p.file].replace("\r", "")   # as a view has it
	refresh()


## A script opened since is tinted too
func refresh() -> void:
	var scripts := EditorInterface.get_script_editor().get_open_scripts()
	var views := _script_views()
	for i in mini(scripts.size(), views.size()):
		var tint := _tint.bind(views[i], scripts[i])
		var validated := _validated(views[i])
		if not validated.is_connected(tint):
			validated.connect(tint)
		tint.call()


func clear() -> void:
	_problems = []
	for view in _script_views():
		_untint(view.get_base_editor())


func _tint(view: ScriptEditorBase, script: Script) -> void:
	var code := view.get_base_editor() as CodeEdit
	_untint(code)
	if code.text != _texts.get(script.resource_path):   # edited since, here or outside: the lines may have moved
		return
	var before := {}
	for p in _problems:
		var line: int = p.line - 1
		if p.file != script.resource_path or line < 0 or line >= code.get_line_count():
			continue
		if not before.has(line):
			before[line] = code.get_line_background_color(line)
		elif p.severity != "error":   # an error's line stays red
			continue
		code.set_line_background_color(line, ERROR if p.severity == "error" else WARNING)
	code.set_meta(BEFORE, before)


static func _untint(code: CodeEdit) -> void:
	var before: Dictionary = code.get_meta(BEFORE, {})
	for line: int in before:
		if line < code.get_line_count() and code.get_line_background_color(line) in [ERROR, WARNING]:
			code.set_line_background_color(line, before[line])
	code.remove_meta(BEFORE)


## The text editor of each script open in the script editor, by the script's path
static func open_codes() -> Dictionary:
	var out := {}
	var scripts := EditorInterface.get_script_editor().get_open_scripts()
	var views := _script_views()
	for i in mini(scripts.size(), views.size()):
		out[scripts[i].resource_path] = views[i].get_base_editor()
	return out


# In the order of ScriptEditor.get_open_scripts
static func _script_views() -> Array[ScriptEditorBase]:
	return EditorInterface.get_script_editor().get_open_script_editors().filter(
		func(view: ScriptEditorBase) -> bool: return view.is_class(SCRIPT_VIEW))


static func _validated(view: ScriptEditorBase) -> Signal:
	return Signal(view, VALIDATED.filter(view.has_signal)[0])


## The names of the open scripts whose text isn't what is on the disk
func unsaved() -> PackedStringArray:
	var out := PackedStringArray()
	var scripts := EditorInterface.get_script_editor().get_open_scripts()
	var views := _script_views()
	for i in mini(scripts.size(), views.size()):
		var path := scripts[i].resource_path
		if FileAccess.file_exists(path) and (views[i].get_base_editor() as CodeEdit).text != FileAccess.get_file_as_string(path).replace("\r", ""):
			out.append(path.get_file())
	return out


## An open script was written from outside its view: the view has its text now, and one undo takes that back
func reread(path: String) -> void:
	var scripts := EditorInterface.get_script_editor().get_open_scripts()
	var views := _script_views()
	for i in mini(scripts.size(), views.size()):
		if scripts[i].resource_path != path:
			continue
		var code := views[i].get_base_editor() as CodeEdit
		var line := code.get_caret_line()
		code.begin_complex_operation()
		code.select_all()
		code.insert_text_at_caret(FileAccess.get_file_as_string(path).replace("\r", ""))
		code.end_complex_operation()
		code.set_caret_line(mini(line, code.get_line_count() - 1))
		code.tag_saved_version()
