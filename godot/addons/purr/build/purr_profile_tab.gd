## The debugger's Cheetah tab: where the match's time goes while the game plays, each system of a tick and each view of a
## frame, slowest first, at the script line it came from. Record turns the game's profiler on (purr_profile.gd); the
## rows and the sentences are the match's own (purr/profile_window.h), sent four times a second for the last second, the
## last five, and since Clear. They stay while the game is paused, with Record off and once it ended, until another one
## plays.
@tool
class_name PurrProfileTab
extends VBoxContainer

const RECORD_SETTING := "cheetah/profiler/record"
const ROW := &"row"   # an item's meta: the system or view it shows
const PARTS := {"systems": "Systems (per tick)", "views": "Views (per frame)"}   # what a read lists, each under its heading

var session: EditorDebuggerSession:
	set(value):
		session = value
		session.breaked.connect(func(_can_debug: bool) -> void: _say_state())
		session.continued.connect(_say_state)
		session.stopped.connect(_say_state)
var _state: Label   # which numbers these are, where they aren't the game's as it runs
var _record: CheckButton
var _span: OptionButton
var _summary: Label
var _tree: Tree
var _spans: Array = []      # what the match gave last, each of PurrProfile.SPANS as PurrProfile.read has it
var _places := {}           # where each system and view is written now, by its name (PurrSchedule.places)
var _places_of := 0         # ...and the time of the schedule that says it


func _init() -> void:
	name = "Cheetah"
	var bar := HBoxContainer.new()
	add_child(bar)
	_record = CheckButton.new()
	_record.text = "Record"
	_record.tooltip_text = "Times each system and view while the game plays. Nothing is timed when this is off, and the numbers stay as they are."
	_record.button_pressed = EditorInterface.get_editor_settings().get_setting(RECORD_SETTING) \
		if EditorInterface.get_editor_settings().has_setting(RECORD_SETTING) else true
	_record.toggled.connect(_recording)
	bar.add_child(_record)
	_span = OptionButton.new()
	for text in ["Last second", "Last 5 seconds", "Since Clear"]:
		_span.add_item(text)
	_span.item_selected.connect(func(_i: int) -> void: _show())
	bar.add_child(_span)
	var clear := Button.new()
	clear.text = "Clear"
	clear.pressed.connect(func() -> void:
		if session and session.is_active():
			session.send_message(PurrProfile.NAME + ":" + PurrProfile.CLEAR, [])
		_spans.clear()
		_show()
		_say_state())
	bar.add_child(clear)
	_state = Label.new()
	bar.add_child(_state)
	_summary = Label.new()
	_summary.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	add_child(_summary)
	_tree = Tree.new()
	_tree.size_flags_vertical = Control.SIZE_EXPAND_FILL
	_tree.hide_root = true
	_tree.columns = 6
	for c in 6:
		_tree.set_column_title(c, ["Name", "ms", "%", "ms a run", "Last ms", "Runs"][c])
		_tree.set_column_expand(c, c == 0)
		if c > 0:
			_tree.set_column_custom_minimum_width(c, 90)
	_tree.column_titles_visible = true
	_tree.item_activated.connect(_open)
	add_child(_tree)
	visibility_changed.connect(func() -> void:
		if is_visible_in_tree():
			_show())


## Record as the tab has it, said to the game again: a session that starts (another Play) records from its start
func started() -> void:
	_spans.clear()
	_say_state()
	_show()
	if session:
		session.toggle_profiler(PurrProfile.NAME, _record.button_pressed)


## What the game sent: its numbers over each of PurrProfile.SPANS
func take(spans: Array) -> void:
	var read := spans.map(PurrProfile.read)
	if read.size() != PurrProfile.SPANS.size() or read.any(func(r: Dictionary) -> bool: return r.is_empty()):
		return
	var same: bool = not _spans.is_empty() and _spans[0].number == read[0].number
	_spans = read
	_say_state()
	if not same and is_visible_in_tree():
		_show()


func _recording(on: bool) -> void:
	EditorInterface.get_editor_settings().set_setting(RECORD_SETTING, on)
	if session and session.is_active():
		session.toggle_profiler(PurrProfile.NAME, on)
	_say_state()


func _say_state() -> void:
	_state.text = "" if _spans.is_empty() \
		else "Last Play" if not session or not session.is_active() \
		else "Record is off" if not _record.button_pressed \
		else "Paused" if session.is_breaked() or _spans[0].state == 1 else ""


func _show() -> void:
	if _spans.is_empty():
		_tree.clear()
		_summary.text = ""
		return
	_place()
	var read: Dictionary = _spans[_span.selected]
	_summary.text = read.summary
	if read.cost != "":
		_summary.text += "\n" + read.cost
	var heads := _heads()
	for part: String in PARTS:
		var rows: Array = read[part]
		var items := _items(heads.pop_front(), rows)
		for i in rows.size():
			var r: Dictionary = rows[i]
			var item := items[i]
			var at: Dictionary = _places.get(r.name, {"path": PurrLineMap.res_path(r.file), "line": r.line})
			item.set_text(0, r.name + ("   %s:%d" % [at.path.get_file(), at.line] if at.path != "" else ""))
			item.set_metadata(0, at)
			item.set_tooltip_text(0, "%s:%d" % [at.path, at.line] if at.path != "" else r.name)
			for c in r.words.size():
				item.set_text(c + 1, r.words[c])
				item.set_text_alignment(c + 1, HORIZONTAL_ALIGNMENT_RIGHT)


# The places as the last build or check has them: the build that plays has those it was made with
func _place() -> void:
	var made := int(FileAccess.get_modified_time(PurrSchedule.FILE)) if FileAccess.file_exists(PurrSchedule.FILE) else 0
	if made != _places_of:
		_places_of = made
		_places = PurrSchedule.places()


# The item of each of PARTS' headings, made with the first read
func _heads() -> Array[TreeItem]:
	if _tree.get_root() == null:
		var root := _tree.create_item()
		for heading: String in PARTS.values():
			_tree.create_item(root).set_text(0, heading)
	return _tree.get_root().get_children()


# An item under `head` for each row, in their order. A row keeps its item from one read to the next: a double-click
# opens the one its first click selected
func _items(head: TreeItem, rows: Array) -> Array[TreeItem]:
	var had := {}
	for item in head.get_children():
		had[item.get_meta(ROW)] = item
	var items: Array[TreeItem] = []
	var named := {}
	for r: Dictionary in rows:
		named[r.name] = named.get(r.name, 0) + 1
		var key := "%s %d" % [r.name, named[r.name]]   # a function connected twice is two rows
		var item: TreeItem = had.get(key)
		had.erase(key)
		if item == null:
			item = _tree.create_item(head, items.size())
			item.set_meta(ROW, key)
		elif item.get_index() != items.size():
			item.move_before(head.get_child(items.size()))
		items.append(item)
	for gone: TreeItem in had.values():
		gone.free()
	return items


func _open() -> void:
	var item := _tree.get_selected()
	var at = item.get_metadata(0) if item else null
	if not at is Dictionary or String(at.path) == "":
		return
	var res := load(at.path) if String(at.path).begins_with("res://") else null
	if res is Script:
		EditorInterface.set_main_screen_editor("Script")
		EditorInterface.edit_script(res, max(int(at.line), 1))
