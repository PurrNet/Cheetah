## Project > Tools > Cheetah: Schedule...: the order a tick's systems run in, and why, as Unity's Schedule window shows it.
## A double-click opens a system's script at its line. It's read again after each build.
@tool
class_name PurrScheduleWindow
extends Window

var tree: Tree
var _summary: Label
var _packages: CheckButton
var _built := -1   # schedule.json's time, as read
var _since := 0.0


func _init() -> void:
	title = "Cheetah Schedule"
	size = Vector2i(900, 600)
	visible = false
	close_requested.connect(hide)
	var back := Panel.new()
	back.set_anchors_preset(Control.PRESET_FULL_RECT)
	add_child(back)
	var box := VBoxContainer.new()
	box.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT, Control.PRESET_MODE_MINSIZE, 8)
	add_child(box)
	var bar := HBoxContainer.new()
	box.add_child(bar)
	_summary = Label.new()
	_summary.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	_summary.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_summary.tooltip_text = "A system starts once everything it runs after is done. Systems of one stage can run at once."
	_summary.mouse_filter = Control.MOUSE_FILTER_STOP
	bar.add_child(_summary)
	_packages = CheckButton.new()
	_packages.text = "Show packages"
	_packages.tooltip_text = "Also lists the systems of physics and other packages, and the ones the build adds."
	_packages.toggled.connect(func(_on: bool) -> void: show_schedule(PurrSchedule.of()))
	bar.add_child(_packages)
	tree = Tree.new()
	tree.size_flags_vertical = Control.SIZE_EXPAND_FILL
	tree.hide_root = true
	tree.columns = 3
	tree.column_titles_visible = true
	for c in 3:
		tree.set_column_title(c, ["System", "Stage", "Runs"][c])
		tree.set_column_expand(c, c == 0)
	tree.set_column_custom_minimum_width(1, 70)
	tree.set_column_custom_minimum_width(2, 150)
	tree.item_activated.connect(_open)
	box.add_child(tree)


func open() -> void:
	_built = -1
	popup_centered()


func _process(delta: float) -> void:
	_since += delta
	if not visible or (_built >= 0 and _since < 0.5):
		return
	_since = 0.0
	var built := int(FileAccess.get_modified_time(PurrSchedule.FILE)) if FileAccess.file_exists(PurrSchedule.FILE) else 0
	if built != _built:
		_built = built
		show_schedule(PurrSchedule.of())


func show_schedule(schedule: Dictionary) -> void:
	tree.clear()
	if schedule.is_empty():
		_summary.text = "Build the game to see its schedule: press Play, or Project > Tools > Cheetah: Build."
		return
	_summary.text = schedule.summary.trim_prefix("src: ")
	var root := tree.create_item()
	for s in schedule.systems:
		if s.package and not _packages.button_pressed:
			continue
		var row := tree.create_item(root)
		row.set_text(0, s.name + ("   %s:%d" % [s.path.get_file(), s.line] if s.path != "" else ""))
		row.set_text(1, str(s.stage))
		row.set_text(2, s.how.trim_prefix("(").trim_suffix(")"))
		row.set_metadata(0, {"path": s.path, "line": s.line})
		_lines(row, s.lines)
		row.collapsed = s.package
	for section in schedule.sections:
		var row := tree.create_item(root)
		row.set_text(0, section.title)
		_lines(row, section.lines)
		row.collapsed = true


# A line opens what it names, and its system's place where it names nothing of the game's
func _lines(row: TreeItem, lines: Array) -> void:
	for line in lines:
		var sub := tree.create_item(row)
		sub.set_text(0, line.text)
		sub.set_tooltip_text(0, line.text)
		sub.set_metadata(0, {"path": line.path, "line": line.line} if line.path != "" else row.get_metadata(0))


func _open() -> void:
	var item := tree.get_selected()
	var at = item.get_metadata(0) if item else null
	if not at is Dictionary or at.path == "" or not ResourceLoader.exists(at.path):
		return
	var res := load(at.path)
	if res is Script:
		EditorInterface.edit_script(res, maxi(at.line, 1))
		EditorInterface.set_main_screen_editor("Script")
