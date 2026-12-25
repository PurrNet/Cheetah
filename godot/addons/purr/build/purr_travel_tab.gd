## The debugger's Time Travel tab: pause the match, step it a tick at a time, drag through the ticks kept, go on from
## one, and save or open a recording, as Unity's Time Travel window does. The game does it (purr_travel.gd); other
## players' machines never stop for it.
@tool
class_name PurrTravelTab
extends VBoxContainer

const KEEP_SETTING := "cheetah/time_travel/keep_seconds"
const KEEP_SECONDS := 10.0   # as Unity's runner keeps

var session: EditorDebuggerSession
## Says a word to the game
var say := func(what: String, data: Array) -> void:
	if session and session.is_active():
		session.send_message(PurrTravel.NAME + ":" + what, data)
## The buttons, by what they do
var buttons := {}
var bar: _Bar
var note: Label
var _where: Label
var _keep: SpinBox
var _state := {}   # the match's, as last told; {} with no game playing
var _files: EditorFileDialog


func _init() -> void:
	name = "Time Travel"
	var row := HBoxContainer.new()
	add_child(row)
	_button(row, "pause", "Pause", "Pauses at the latest tick. Other players keep playing.", _pause)
	_button(row, "back", "Back", "Shows the previous tick.", func() -> void: say.call("show", [int(_state.shown) - 1]))
	_button(row, "step", "Step", "Shows the next tick, or runs one at the latest.", func() -> void: say.call("step", []))
	_button(row, "continue", "Continue From Here", "Resumes the match from this tick and drops the later ones, for every player.",
		func() -> void: say.call("continue", []))
	row.add_child(VSeparator.new())
	_button(row, "save", "Save Recording...", "Saves the match from its start as a .purrrec file.", _choose.bind(true))
	_button(row, "open", "Open Recording...", "Replays a .purrrec file and checks that this build gives the same results.", _choose.bind(false))
	_button(row, "end", "Back to the Match", "Closes the recording and returns to the paused match.", func() -> void: say.call("end", []))
	_where = Label.new()
	_where.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_where.clip_text = true
	row.add_child(_where)
	var label := Label.new()
	label.text = "Keep"
	row.add_child(label)
	_keep = SpinBox.new()
	_keep.suffix = "s"
	_keep.max_value = 120.0
	_keep.tooltip_text = "How many seconds of the match to keep. 0 turns time travel off."
	var settings := EditorInterface.get_editor_settings()
	_keep.value = float(settings.get_setting(KEEP_SETTING)) if settings.has_setting(KEEP_SETTING) else KEEP_SECONDS
	_keep.value_changed.connect(_kept)
	row.add_child(_keep)
	bar = _Bar.new()
	bar.chosen.connect(_chosen)
	add_child(bar)
	note = Label.new()
	note.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	add_child(note)
	_show("")


func _button(row: Container, key: String, text: String, tip: String, pressed: Callable) -> void:
	var b := Button.new()
	b.text = text
	b.tooltip_text = tip
	b.pressed.connect(pressed)
	row.add_child(b)
	buttons[key] = b


## A game began to play: it keeps what the tab says
func started() -> void:
	_state = {}
	say.call("keep", [_keep.value])


## The game stopped
func stopped() -> void:
	_state = {}
	_show("")


## What the game said of its match: `PurrRunner.travel()`'s, and what it couldn't do
func take(state: Dictionary, problem: String) -> void:
	_state = state
	_show(problem)


func _show(problem: String) -> void:
	var s: int = _state.get("state", PurrTravel.State.OFF)
	var shows := s > PurrTravel.State.NONE
	var paused: bool = shows and _state.paused
	var replay: bool = shows and _state.replaying
	buttons.pause.disabled = not _can(PurrTravel.Can.PAUSE)
	buttons.pause.text = "Resume" if paused else "Pause"
	buttons.pause.tooltip_text = "Resumes from the latest tick." if paused and not replay else "Plays the recording." if paused \
		else "Pauses at the latest tick. Other players keep playing."
	buttons.back.disabled = not _can(PurrTravel.Can.BACK)
	buttons.step.disabled = not _can(PurrTravel.Can.STEP)
	buttons.continue.disabled = not _can(PurrTravel.Can.CONTINUE)
	buttons.save.disabled = not _can(PurrTravel.Can.SAVE)
	buttons.open.disabled = not _can(PurrTravel.Can.OPEN)
	buttons.open.visible = not replay
	buttons.end.disabled = not replay
	buttons.end.visible = replay
	bar.show_state(_state if shows else {})
	_where.text = _state.get("words", "")
	note.text = problem if problem != "" else _said(s)
	note.visible = note.text != ""


func _can(what: PurrTravel.Can) -> bool:
	return int(_state.get("can", 0)) & what != 0


func _said(s: int) -> String:
	if _state.is_empty():
		return "Play the game to use time travel."
	if s == PurrTravel.State.OFF:
		return "Set Keep above 0 to keep ticks."
	return _state.note


func _pause() -> void:
	say.call("resume" if _state.get("paused", false) else "pause", [])


func _chosen(tick: int) -> void:
	if not _state.get("paused", true):
		say.call("pause", [])
	say.call("show", [tick])


func _kept(seconds: float) -> void:
	EditorInterface.get_editor_settings().set_setting(KEEP_SETTING, seconds)
	say.call("keep", [seconds])


func _choose(save: bool) -> void:
	if _files == null:
		_files = EditorFileDialog.new()
		_files.access = EditorFileDialog.ACCESS_FILESYSTEM
		_files.add_filter("*.purrrec", "Match recording")
		_files.file_selected.connect(func(path: String) -> void:
			say.call("save" if _files.file_mode == EditorFileDialog.FILE_MODE_SAVE_FILE else "open", [path]))
		add_child(_files)
	_files.file_mode = EditorFileDialog.FILE_MODE_SAVE_FILE if save else EditorFileDialog.FILE_MODE_OPEN_FILE
	_files.title = "Save the match's recording" if save else "Replay a recording"
	if save:
		_files.current_file = "match.purrrec"
	_files.popup_file_dialog()


## The ticks kept, as a bar with the tick shown marked: clicked or dragged, it asks for another
class _Bar extends Control:
	signal chosen(tick: int)
	var _state := {}
	var _dragging := false

	func _init() -> void:
		custom_minimum_size = Vector2(100, 28)
		mouse_default_cursor_shape = Control.CURSOR_HSIZE
		tooltip_text = "Drag to show an earlier tick."

	func show_state(state: Dictionary) -> void:
		_state = state
		queue_redraw()

	## The tick at `x`, inside what's kept
	func tick_at(x: float) -> int:
		var first := int(_state.get("first", 0))
		var last := int(_state.get("last", 0))
		return first + roundi(clampf(x / maxf(size.x, 1.0), 0.0, 1.0) * (last - first))

	func _x(tick: int) -> float:
		var first := int(_state.first)
		return size.x * clampf(float(tick - first) / maxf(int(_state.last) - first, 1.0), 0.0, 1.0)

	func _draw() -> void:
		draw_rect(Rect2(Vector2.ZERO, size), get_theme_color(&"dark_color_2", &"Editor"))
		if _state.is_empty():
			return
		var accent := get_theme_color(&"accent_color", &"Editor")
		# Ticks before `kept` are made again from the match's start as they're shown: a little slower to reach
		var kept := _x(int(_state.kept))
		draw_rect(Rect2(0, 0, kept, size.y), Color(accent, 0.12))
		draw_rect(Rect2(kept, 0, size.x - kept, size.y), Color(accent, 0.3))
		if int(_state.differs) != 0:
			draw_rect(Rect2(_x(int(_state.differs)) - 1, 0, 2, size.y), get_theme_color(&"error_color", &"Editor"))
		var head := int(_state.last if int(_state.state) == PurrTravel.State.LIVE else _state.shown)
		draw_rect(Rect2(clampf(_x(head) - 1, 0, size.x - 3), 0, 3, size.y), get_theme_color(&"warning_color", &"Editor"))

	func _gui_input(event: InputEvent) -> void:
		if _state.is_empty():
			return
		if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_LEFT:
			_dragging = event.pressed
			if _dragging:
				chosen.emit(tick_at(event.position.x))
			accept_event()
		elif event is InputEventMouseMotion and _dragging:
			chosen.emit(tick_at(event.position.x))
			accept_event()
