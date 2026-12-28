## What the script editor does for `#@simulate` and the other attributes (PurrGDAttributes), which are comments to Godot:
## offers them as they're typed, with the signals, fields and functions that go in their brackets, and shows them in the
## colour of Godot's own annotations.
@tool
class_name PurrMarkHelp
extends RefCounted

const STAGES := ["Stages.TICK", "Stages.ANIMATION", "Stages.PHYSICS"]
const HIGHLIGHTER := "GDScriptSyntaxHighlighter"   # the class of Godot's own, the only one that is painted over
const HELPED := &"purr_marks"   # a view's meta: what is connected to it


## The scripts open in the editor, also those opened since
func refresh() -> void:
	for code: CodeEdit in PurrLineTints.open_codes().values():
		if not code.has_meta(HELPED):
			var offer := _offer.bind(code)
			code.code_completion_requested.connect(offer)
			code.set_meta(HELPED, offer)
		if code.syntax_highlighter != null and code.syntax_highlighter.is_class(HIGHLIGHTER):
			var painted := _Painted.new()
			painted.under = code.syntax_highlighter
			code.syntax_highlighter = painted


func clear() -> void:
	for code: CodeEdit in PurrLineTints.open_codes().values():
		if code.has_meta(HELPED):
			code.code_completion_requested.disconnect(code.get_meta(HELPED))
			code.remove_meta(HELPED)
		if code.syntax_highlighter is _Painted:
			code.syntax_highlighter = code.syntax_highlighter.under


func _offer(code: CodeEdit) -> void:
	var words := offered(code.text, code.get_caret_line(), code.get_caret_column())
	for word: Array in words:
		code.add_code_completion_option(word[0], word[1], word[2])
	if not words.is_empty():
		code.update_code_completion_options(false)


## What can be written at a place of a script's text, in one of its attributes: [[its CodeEdit.CodeCompletionKind, what
## is shown, what is written]], none anywhere else
static func offered(text: String, line: int, column: int) -> Array:
	var lines := text.split("\n")
	var typed := lines[line].substr(0, column)
	if not typed.strip_edges().begins_with("#@"):
		return []
	var written: String = typed.strip_edges().substr(1)
	if written.contains("#"):
		return []   # its comment
	var opens := written.rfind("(")
	if opens > written.rfind(")"):
		return _inside(written.substr(0, opens).get_slice("@", written.count("@")), written.substr(opens + 1), text, lines, line)
	var last := written.rfind("@")
	if not written.substr(last + 1).is_empty() and not written.substr(last + 1).is_valid_ascii_identifier():
		return []
	var its := _below(lines, line)
	var has := PackedStringArray()   # those the line has already
	for one in lines[line].strip_edges().get_slice("#", 1).split("@").slice(1):
		has.append(one.strip_edges().get_slice("(", 0).get_slice(" ", 0).get_slice(",", 0))
	var out := []
	for name: String in PurrGDAttributes.KNOWN:
		var kind: String = PurrGDAttributes.KNOWN[name][0]
		if its != "" and its != kind or kind == PurrGDAttributes.FIELD and (name in PurrGDAttributes.OF_INPUT) != _is_input(text):
			continue
		if last > 0:
			if has.has(name) and not name in PurrGDAttributes.MANY or not PurrGDAttributes.WITH.get(name, []).any(func(run: String) -> bool: return has.has(run)):
				continue
		elif PurrGDAttributes.WITH.has(name):
			continue
		var takes: bool = PurrGDAttributes.KNOWN[name][1] != ""
		out.append([CodeEdit.KIND_PLAIN_TEXT, "@%s%s" % [name, "(…)" if takes else ""], name + ("(" if takes else "")])
	return out


# What the brackets of `name` take, where `given` is in them already
static func _inside(name: String, given: String, text: String, lines: PackedStringArray, line: int) -> Array:
	var out := []
	var of := given.strip_edges().get_slice(".", 0) if given.contains(".") else ""
	var add := func(kind: int, word: String) -> void: out.append([kind, word, word.trim_prefix(of + ".") if of != "" else word])
	match name:
		"on":
			if of != "":
				for one in _signals_of(of):
					add.call(CodeEdit.KIND_SIGNAL, "%s.%s" % [of, one])
				return out
			if not PurrGDParser.read_header(text).extends == "SimulatedSystem":
				for one in _named(text, "signal") + _script_signals(_base_of(text)):
					if one != "tick" and not out.any(func(o: Array) -> bool: return o[1] == one):
						add.call(CodeEdit.KIND_SIGNAL, one)
			for one in ["Simulated.player_joined", "Simulated.player_left", "Chunks.loading", "Chunks.unloading"]:
				add.call(CodeEdit.KIND_SIGNAL, one)
			for autoload in _events():
				for one in _signals_of(autoload):
					add.call(CodeEdit.KIND_SIGNAL, "%s.%s" % [autoload, one])
		"on_changed":
			for one in _named(text, "var"):
				if not one.begins_with("_"):
					add.call(CodeEdit.KIND_MEMBER, one)
			var base := _base_of(text)
			while base != null and not base.resource_path.begins_with("res://addons/purr/"):
				for one in _named(base.source_code, "var") if base is GDScript else PackedStringArray():
					if not one.begins_with("_"):
						add.call(CodeEdit.KIND_MEMBER, one)
				base = base.get_base_script()
		"after", "before":
			var own := ""
			for i in range(line + 1, lines.size()):
				if lines[i].contains("func "):
					own = lines[i].get_slice("func ", 1).get_slice("(", 0).strip_edges()
					break
			for one in _named(text, "func"):
				if one != own and not one in ["_ready", "_init", "_process", "_input", "_unhandled_input"]:
					add.call(CodeEdit.KIND_FUNCTION, one)
			for one in STAGES:
				add.call(CodeEdit.KIND_CONSTANT, one)
	return out if of == "" else out.filter(func(o: Array) -> bool: return o[1].begins_with(of + "."))


# FUNC or FIELD, as the line under the attributes' starts, "" for neither
static func _below(lines: PackedStringArray, line: int) -> String:
	for i in range(line + 1, lines.size()):
		var its := lines[i].strip_edges()
		if its.begins_with("func ") or its.begins_with("static func "):
			return PurrGDAttributes.FUNC
		if its.begins_with("var ") or its.begins_with("static var ") or its.begins_with("@") and its.contains(" var "):
			return PurrGDAttributes.FIELD
		if not its.begins_with("#") and not its.begins_with("@"):
			break
	return ""


# The names a script's own text declares with `word`, also of what isn't saved
static func _named(text: String, word: String) -> PackedStringArray:
	var out := PackedStringArray()
	for hit in RegEx.create_from_string("(?m)^(?:@.*[ \\t])?(?:static[ \\t]+)?%s[ \\t]+(\\w+)" % word).search_all(text):
		out.append(hit.get_string(1))
	return out


static func _is_input(text: String) -> bool:
	return PurrGDParser.read_header(text).extends == "SimulatedInput"


# The script a script's text extends, null for a class of Godot's
static func _base_of(text: String) -> Script:
	var header := PurrGDParser.read_header(text)
	return _script(header.extends_path if header.extends_path != "" else header.extends)


static func _script(name: String) -> Script:
	if name.begins_with("res://"):
		return load(name) as Script if ResourceLoader.exists(name) else null
	for one in ProjectSettings.get_global_class_list():
		if one["class"] == name:
			return load(one.path) as Script
	return null


static func _script_signals(script: Script) -> PackedStringArray:
	var out := PackedStringArray()
	if script == null:
		return out
	for one in script.get_script_signal_list():
		out.append(one.name)
	for one in ["body_entered", "body_exited"]:
		if ClassDB.class_has_signal(script.get_instance_base_type(), one) and not out.has(one):
			out.append(one)
	return out


# The signals `<of>.` has: the whole match's, an events autoload's, or a simulated class's
static func _signals_of(of: String) -> PackedStringArray:
	match of:
		"Simulated": return PackedStringArray(["player_joined", "player_left"])
		"Chunks": return PackedStringArray(["loading", "unloading"])
	if ProjectSettings.has_setting("autoload/" + of):
		var script := load(str(ProjectSettings.get_setting("autoload/" + of)).trim_prefix("*")) as Script
		return PackedStringArray(script.get_script_signal_list().map(func(s: Dictionary) -> String: return s.name)) if script != null else PackedStringArray()
	return PackedStringArray(Array(_script_signals(_script(of))).filter(func(s: String) -> bool: return s != "tick"))


# The autoloads whose signals are the whole match's
static func _events() -> PackedStringArray:
	var out := PackedStringArray()
	for p in ProjectSettings.get_property_list():
		if not p.name.begins_with("autoload/"):
			continue
		var path := str(ProjectSettings.get_setting(p.name)).trim_prefix("*")
		if path.get_extension() == "gd" and FileAccess.file_exists(path) and PurrGDParser.read_header(FileAccess.get_file_as_string(path)).extends == "SimulatedEvents":
			out.append(p.name.trim_prefix("autoload/"))
	return out


# Godot's own colours, with those of an annotation on each `@simulate` of a `#@` line. An EditorSyntaxHighlighter, as the
# script editor takes every one of a script for: it crashes on another kind where it saves the script's state.
class _Painted extends EditorSyntaxHighlighter:
	var under: SyntaxHighlighter

	# Kept in the script's state, and none of the editor's own names, which it would put back in place of this one
	func _get_name() -> String:
		return "GDScript with Cheetah's attributes"

	func _get_line_syntax_highlighting(line: int) -> Dictionary:
		var colors := under.get_line_syntax_highlighting(line)
		var text := get_text_edit().get_line(line)
		if not text.strip_edges().begins_with("#@"):
			return colors
		var settings := EditorInterface.get_editor_settings()
		return painted(text, colors, settings.get_setting("text_editor/theme/highlighting/gdscript/annotation_color"),
			settings.get_setting("text_editor/theme/highlighting/text_color"), settings.get_setting("text_editor/theme/highlighting/symbol_color"))

	func _clear_highlighting_cache() -> void:
		under.clear_highlighting_cache()

	func _update_cache() -> void:
		under.update_cache()

	# The colours of an attribute line's text ({column: {color}}), over those it has as a comment
	static func painted(text: String, colors: Dictionary, attribute: Color, plain: Color, symbol: Color) -> Dictionary:
		var from := text.find("#@")
		var comment: Dictionary = {}
		for at: int in colors:
			if at <= from:
				comment = colors[at]
		var out := {from: {"color": attribute}}
		var depth := 0
		var i := from + 1
		while i < text.length():
			var c := text[i]
			if c == "#":
				out[i] = comment
				break
			if c in ["(", ")", ".", ","]:
				depth += {"(": 1, ")": -1}.get(c, 0)
				out[i] = {"color": symbol}
				out[i + 1] = {"color": plain if depth > 0 else attribute}
			i += 1
		return out
