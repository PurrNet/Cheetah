## The interpreter and editor modes are shared with the other hosts (purr/embed.h).
extends CanvasLayer

const SAVE_PATH := "user://cheetah-console-v1.txt"

const ACCENT := Color("82ebcd")
const MUTED := Color("abc0d5")
const TEXT := Color("e7eef6")
const DIVIDER := Color("314150")
const MONO := ["Consolas", "Menlo", "DejaVu Sans Mono", "Liberation Mono", "Courier New"]

var opened := false
var _game: Object
var _field := LineEdit.new()
var _log := ScrollContainer.new()
var _entries := VBoxContainer.new()
var _characters := 0
var _hint := RichTextLabel.new()
var _panel := PanelContainer.new()
var _footer := HFlowContainer.new()
var _prompt := PanelContainer.new()
var _bold := SystemFont.new()
var _notice := Label.new()
var _timer := Timer.new()
var _previous: Control
var _mouse := Input.MOUSE_MODE_VISIBLE
var _path := SAVE_PATH


# Same measurements and colors as the browser panel in web/packages/cheetah/src/console.ts.
func _box(color: Color, radius: int, x: int, y: int) -> StyleBoxFlat:
	var style := StyleBoxFlat.new()
	style.bg_color = color
	style.set_corner_radius_all(radius)
	style.content_margin_left = x
	style.content_margin_right = x
	style.content_margin_top = y
	style.content_margin_bottom = y
	return style


func _label(words: String, color: Color, bold := false) -> Label:
	var label := Label.new()
	label.text = words
	label.add_theme_font_size_override("font_size", 12)
	label.add_theme_color_override("font_color", color)
	if bold:
		label.add_theme_font_override("font", _bold)
	label.vertical_alignment = VERTICAL_ALIGNMENT_CENTER
	return label


func _section(stack: VBoxContainer, style: StyleBoxFlat, content: Control) -> void:
	var section := PanelContainer.new()
	section.add_theme_stylebox_override("panel", style)
	section.add_child(content)
	stack.add_child(section)


func _header(stack: VBoxContainer) -> void:
	var style := _box(Color.TRANSPARENT, 0, 14, 8)
	style.border_color = DIVIDER
	style.border_width_bottom = 1
	var header := HBoxContainer.new()
	header.add_theme_constant_override("separation", 12)
	_section(stack, style, header)
	header.add_child(_label("CHEETAH", ACCENT, true))
	var title := _label("DEV CONSOLE", MUTED, true)
	title.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	header.add_child(title)
	var close := Button.new()
	close.text = "×"
	close.flat = true
	close.focus_mode = Control.FOCUS_NONE
	close.custom_minimum_size = Vector2(24, 24)
	close.add_theme_font_size_override("font_size", 18)
	close.add_theme_color_override("font_color", MUTED)
	close.add_theme_color_override("font_hover_color", Color.WHITE)
	for state in ["normal", "hover", "pressed"]:
		close.add_theme_stylebox_override(state, StyleBoxEmpty.new())
	close.tooltip_text = "Close console"
	close.pressed.connect(toggle)
	header.add_child(close)


func _input_row(stack: VBoxContainer) -> void:
	var margin := _box(Color.TRANSPARENT, 0, 12, 0)
	margin.content_margin_top = 8
	_section(stack, margin, _prompt)
	var frame := _box(Color("1b2938"), 5, 12, 8)
	frame.border_color = Color("586c80")
	frame.set_border_width_all(1)
	_prompt.add_theme_stylebox_override("panel", frame)
	var row := HBoxContainer.new()
	row.add_theme_constant_override("separation", 8)
	_prompt.add_child(row)
	var arrow := _label(">", ACCENT)
	arrow.add_theme_font_size_override("font_size", 14)
	row.add_child(arrow)
	_field.placeholder_text = "Enter a command"
	_field.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_field.custom_minimum_size.y = 21
	_field.add_theme_color_override("font_color", Color.WHITE)
	_field.add_theme_color_override("caret_color", Color.WHITE)
	_field.add_theme_color_override("font_placeholder_color", Color("9cacbc"))
	for state in ["normal", "focus"]:
		_field.add_theme_stylebox_override(state, StyleBoxEmpty.new())
	_field.text_submitted.connect(_submit)
	_field.text_changed.connect(_suggest)
	_field.focus_entered.connect(func() -> void: frame.border_color = ACCENT)
	_field.focus_exited.connect(func() -> void: frame.border_color = Color("586c80"))
	_field.keep_editing_on_text_submit = true
	row.add_child(_field)
	_prompt.gui_input.connect(func(event: InputEvent) -> void:
		if event is InputEventMouseButton and event.pressed:
			_field.grab_focus()
	)


func _key(keys: String, action: String) -> void:
	var pair := HBoxContainer.new()
	pair.add_theme_constant_override("separation", 7)
	pair.custom_minimum_size.y = 18
	pair.add_child(_label(keys, TEXT, true))
	pair.add_child(_label(action, MUTED))
	_footer.add_child(pair)


func _ready() -> void:
	layer = 120
	var font := SystemFont.new()
	font.font_names = MONO
	_bold.font_names = MONO
	_bold.font_weight = 700
	var theme := Theme.new()
	theme.default_font = font
	theme.default_font_size = 14
	_panel.theme = theme
	_panel.position = Vector2(12, 12)
	var style := _box(Color("101822f7"), 9, 1, 1)
	style.set_border_width_all(1)
	style.border_color = Color("405265")
	style.shadow_color = Color("00000066")
	style.shadow_offset = Vector2(0, 12)
	style.shadow_size = 38
	_panel.add_theme_stylebox_override("panel", style)
	_panel.hide()
	add_child(_panel)
	var stack := VBoxContainer.new()
	stack.add_theme_constant_override("separation", 0)
	_panel.add_child(stack)
	_header(stack)
	theme.set_font("normal_font", "RichTextLabel", font)
	theme.set_font_size("normal_font_size", "RichTextLabel", 14)
	theme.set_constant("line_separation", "RichTextLabel", maxi(0, 21 - font.get_height(14)))
	theme.set_stylebox("normal", "RichTextLabel", StyleBoxEmpty.new())
	theme.set_stylebox("scroll", "VScrollBar", _box(Color("15202e"), 5, 5, 0))
	theme.set_stylebox("grabber", "VScrollBar", _box(Color("586c80"), 4, 4, 4))
	theme.set_stylebox("grabber_highlight", "VScrollBar", _box(Color("92adc6"), 4, 4, 4))
	theme.set_stylebox("grabber_pressed", "VScrollBar", _box(MUTED, 4, 4, 4))
	_log.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	_log.add_theme_stylebox_override("panel", StyleBoxEmpty.new())
	_log.get_v_scroll_bar().changed.connect(_scroll_to_end)
	_entries.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_entries.add_theme_constant_override("separation", 0)
	_entries.minimum_size_changed.connect(_fit)
	_log.add_child(_entries)
	_section(stack, _box(Color.TRANSPARENT, 0, 14, 4), _log)
	_input_row(stack)
	_hint.resized.connect(_fit)
	_hint.add_theme_color_override("default_color", Color("c1d5e7"))
	_section(stack, _box(Color.TRANSPARENT, 0, 15, 8), _hint)

	var footer_style := _box(Color("15202e"), 8, 14, 8)
	footer_style.corner_radius_top_left = 0
	footer_style.corner_radius_top_right = 0
	footer_style.border_width_top = 1
	footer_style.border_color = DIVIDER
	_footer.add_theme_constant_override("h_separation", 16)
	_footer.add_theme_constant_override("v_separation", 3)
	_section(stack, footer_style, _footer)
	_key("Tab / Shift Tab", "cycle")
	_key("↑ ↓", "history")
	_key("Ctrl L", "clear")
	_key("Esc", "close")
	_footer.minimum_size_changed.connect(_fit)
	get_viewport().size_changed.connect(_fit)
	_panel.minimum_size_changed.connect(_panel.reset_size)
	_notice.theme = theme
	_notice.add_theme_stylebox_override("normal", _box(Color("101822ef"), 6, 14, 9))
	_notice.add_theme_color_override("font_color", Color("dcfff5"))
	_notice.position = Vector2(12, 12)
	_notice.text_overrun_behavior = TextServer.OVERRUN_TRIM_ELLIPSIS
	_notice.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_notice.hide()
	add_child(_notice)
	_timer.one_shot = true
	_timer.ignore_time_scale = true
	_timer.timeout.connect(_notice.hide)
	add_child(_timer)


func _fit() -> void:
	var viewport := get_viewport().get_visible_rect().size
	_panel.custom_minimum_size.x = clampf(viewport.x - 24, 0, 780)
	# Reserve the header, prompt, wrapped key guide and margins before allocating scrollable space.
	var fixed := _panel.get_combined_minimum_size().y - _log.custom_minimum_size.y - _hint.custom_minimum_size.y
	var available := maxf(0, viewport.y - 24 - fixed)
	var hint_height := minf(_hint.get_content_height(), floorf(viewport.y * 0.18))
	var log_height := minf(_entries.get_combined_minimum_size().y, floorf(viewport.y * 0.36))
	# Shrink both like the web flex column. A long hint must leave room to read the reply.
	var fraction := minf(1, available / maxf(1, log_height + hint_height))
	_hint.custom_minimum_size.y = ceilf(hint_height * fraction)
	_log.custom_minimum_size.y = minf(log_height, available - _hint.custom_minimum_size.y)


const _KINDS := {
	TYPE_FLOAT: "double", TYPE_INT: "long", TYPE_STRING: "string", TYPE_BOOL: "bool",
	TYPE_VECTOR2: "float2", TYPE_VECTOR3: "float3", TYPE_VECTOR4: "float4",
	TYPE_VECTOR2I: "int2", TYPE_VECTOR3I: "int3", TYPE_VECTOR4I: "int4",
}
var _revision := -1
var _locals := {}
var _managed: Object


func _register(fn: Callable) -> void:
	if not fn.is_valid():
		return
	var obj := fn.get_object()
	var script := (obj if obj is Script else obj.get_script()) as Script
	if script == null:
		return
	var owner := str(script.get_global_name())
	if owner.is_empty():
		owner = script.resource_path.get_file().get_basename()
	var full := owner + "." + str(fn.get_method())
	if _locals.has(full):
		_locals[full].methods.append(fn)
		return
	for method in script.get_script_method_list():
		if method.name != fn.get_method():
			continue
		var signature := full
		var types := []
		for arg in method.args:
			if not _KINDS.has(arg.type):
				push_error("Give each argument of " + full + " a number, bool, String or vector type.")
				return
			signature += " " + str(_KINDS[arg.type]) + " " + str(arg.name)
			types.append(arg.type)
		var error: String = _game.dev_console(signature, 11)
		if not error.is_empty():
			push_error(full + "  " + error)
			return
		_locals[full] = {"methods": [fn], "types": types}
		return


func _sync_locals() -> void:
	var loop := Engine.get_main_loop()
	var revision := int(loop.get_meta(&"_purr_local_revision", 0))
	if revision == _revision:
		return
	_revision = revision
	_game.dev_console("", 12)
	_locals.clear()
	for fn in loop.get_meta(&"_purr_local_commands", []):
		_register(fn)
	if get_parent().has_method(&"_csharp"):
		_managed = get_parent().call(&"_csharp")
	if _managed and _managed.has_method(&"_PurrLocalCommands"):
		for signature in _managed.call(&"_PurrLocalCommands"):
			var error: String = _game.dev_console(signature, 11)
			if not error.is_empty():
				push_error(str(signature) + "  " + error)


func _value(kind: int, word: String) -> Variant:
	match kind:
		TYPE_STRING: return word
		TYPE_INT: return word.to_int()
		TYPE_FLOAT: return word.to_float()
		TYPE_BOOL: return word == "true"
	var v := word.split(",")
	match kind:
		TYPE_VECTOR2: return Vector2(float(v[0]), float(v[1]))
		TYPE_VECTOR3: return Vector3(float(v[0]), float(v[1]), float(v[2]))
		TYPE_VECTOR4: return Vector4(float(v[0]), float(v[1]), float(v[2]), float(v[3]))
		TYPE_VECTOR2I: return Vector2i(int(v[0]), int(v[1]))
		TYPE_VECTOR3I: return Vector3i(int(v[0]), int(v[1]), int(v[2]))
		_: return Vector4i(int(v[0]), int(v[1]), int(v[2]), int(v[3]))


func _invoke(request: String) -> String:
	var words := request.substr(1).split("\n")
	if not _locals.has(words[0]):
		return _managed.call(&"_PurrInvokeLocal", request) if _managed else "!Local command unavailable."
	var entry: Dictionary = _locals[words[0]]
	var chosen := Callable()
	for fn: Callable in entry.methods:
		if not fn.is_valid():
			continue
		var obj := fn.get_object()
		if obj is Node and (not obj.is_inside_tree() or obj.is_queued_for_deletion()):
			continue
		if chosen.is_valid():
			return "!Several active receivers for " + words[0] + ". Keep one active."
		chosen = fn
	if not chosen.is_valid():
		return "!No active receiver for " + words[0] + "."
	var args := []
	for i in entry.types.size():
		args.append(_value(entry.types[i], words[i + 1]))
	var result: Variant = chosen.callv(args)
	return "+" + (result if result is String else "Ran " + str(chosen.get_method()))


func _line(line: String, mode: int) -> String:
	_sync_locals()
	var reply: String = _game.dev_console(line, mode)
	if mode not in [0, 6, 8] or not reply.begins_with("~"):
		return reply
	reply = _invoke(reply)
	if mode == 6 and reply.begins_with("+"):
		_game.dev_console(line, 13)
	return reply if mode == 6 else reply.substr(1)


## `opener` is the key that opens the console, which takes no shortcut
func setup(game: Object, opener: int = KEY_NONE) -> void:
	_revision = -1
	_game = game
	_line(OS.get_keycode_string(opener as Key), 14)
	if FileAccess.file_exists(_path):
		var file := FileAccess.open(_path, FileAccess.READ)
		if file and file.get_length() < 4096:
			_line(file.get_as_text(), 10)


func toggle() -> void:
	opened = not opened
	_panel.visible = opened
	_notice.hide()
	if not opened:
		_field.release_focus()
		Input.mouse_mode = _mouse
		if is_instance_valid(_previous):
			_previous.grab_focus()
		return
	_previous = get_viewport().gui_get_focus_owner()
	_mouse = Input.mouse_mode
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	_line("", 7)
	_field.grab_focus()
	_suggest(_field.text)


func _exit_tree() -> void:
	if opened:
		Input.mouse_mode = _mouse


func _suggest(line: String) -> void:
	_hint.text = "Type help for commands or calc to evaluate an expression." if line.is_empty() else _line(line, 1)
	_hint.scroll_to_line(0)
	_fit()


func _append(line: String, reply: String, error := false) -> void:
	var entry := RichTextLabel.new()
	entry.fit_content = true
	entry.scroll_active = false
	entry.selection_enabled = true
	entry.add_theme_stylebox_override("normal", _box(Color.TRANSPARENT, 0, 0, 5))
	entry.add_theme_color_override("default_color", Color("ffb89a") if error else TEXT)
	entry.push_color(Color("92adc6"))
	entry.add_text("> " + line + "\n")
	entry.pop()
	entry.add_text(reply)
	_entries.add_child(entry)
	_characters += entry.get_total_character_count()
	while _entries.get_child_count() > 64 or (_entries.get_child_count() > 1 and _characters > 32768):
		var oldest := _entries.get_child(0) as RichTextLabel
		_characters -= oldest.get_total_character_count()
		_entries.remove_child(oldest)
		oldest.queue_free()
	_scroll_to_end()


func _scroll_to_end() -> void:
	_log.scroll_vertical = ceili(_log.get_v_scroll_bar().max_value)


func _submit(line: String) -> void:
	line = line.strip_edges()
	if line.is_empty():
		return
	var result: String = _line(line, 6)
	var reply := result.substr(1)
	if result.begins_with("="):
		var file := FileAccess.open(_path, FileAccess.WRITE)
		if file:
			file.store_string(_line("", 9))
			file.flush()
		if not file or file.get_error() != OK:
			reply += "\nCould not save shortcuts. Check available storage."
	_append(line, reply, result.begins_with("!"))
	if not result.begins_with("!"):
		_field.clear()
	_suggest(_field.text)


func shortcut(event: InputEventKey) -> bool:
	if not event.pressed or event.get_modifiers_mask() != 0:
		return false
	var focus := get_viewport().gui_get_focus_owner()
	if focus is LineEdit or focus is TextEdit:
		return false
	var key := "F%d" % (event.physical_keycode - KEY_F1 + 1)
	if event.echo:
		return (key + " ") in _line("", 9)
	var reply: String = _line(key, 8)
	if reply.is_empty():
		return false
	_append(key, reply)
	_notice.text = key + "   " + reply.get_slice("\n", 0).left(96)
	var width := _notice.get_theme_font("font").get_string_size(_notice.text, HORIZONTAL_ALIGNMENT_LEFT, -1, 14).x
	_notice.size = Vector2(minf(width + 28, get_viewport().get_visible_rect().size.x * 0.75), 0)
	_notice.show()
	_timer.start(2.6)
	return true


func capture(event: InputEvent) -> bool:
	var key := event as InputEventKey
	if not key:
		return false
	if not key.pressed:
		_suggest(_field.text.left(_field.caret_column))
		return false
	match key.keycode:
		KEY_ESCAPE:
			toggle()
			return true
		KEY_L when key.ctrl_pressed:
			for entry in _entries.get_children():
				_entries.remove_child(entry)
				entry.queue_free()
			_characters = 0
			return true
		KEY_TAB:
			var start := _field.get_selection_from_column() if _field.has_selection() else _field.caret_column
			var end := _field.get_selection_to_column() if _field.has_selection() else _field.caret_column
			var candidate: String = _line(_field.text.left(start), 3 if key.shift_pressed else 2)
			if not candidate.is_empty():
				while end < _field.text.length() and _field.text[end] != " ":
					end += 1
				_field.text = candidate + _field.text.substr(end).lstrip(" ")
				_field.caret_column = candidate.length()
				_suggest(candidate)
			return true
		KEY_UP, KEY_DOWN:
			_field.text = _line(_field.text, 4 if key.keycode == KEY_UP else 5)
			_field.caret_column = _field.text.length()
			_suggest(_field.text)
			return true
	return false
