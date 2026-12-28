## Make Simulated's window: what would change in the chosen scripts, what to check and what is left, before anything is written
@tool
extends ConfirmationDialog

const Port = preload("res://addons/purr/build/purr_port.gd")

signal written(paths: PackedStringArray)   # Apply was pressed: these scripts are others on the disk now

var port: Port
var tree: Tree
var changes: RichTextLabel
var _summary: Label
var _paths: PackedStringArray


func _init() -> void:
	title = "Make Simulated"
	ok_button_text = "Apply"
	min_size = Vector2i(900, 600)
	add_button("Port Again", true, "again").tooltip_text = "Reads the scripts again, as they are now."
	custom_action.connect(func(_action: StringName) -> void: open(_paths))
	confirmed.connect(_apply)
	var box := VBoxContainer.new()
	add_child(box)
	_summary = Label.new()
	_summary.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	box.add_child(_summary)
	var split := HSplitContainer.new()
	split.size_flags_vertical = Control.SIZE_EXPAND_FILL
	box.add_child(split)
	tree = Tree.new()
	tree.hide_root = true
	tree.custom_minimum_size.x = 380
	tree.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	tree.item_selected.connect(_selected)
	tree.item_activated.connect(_open)
	split.add_child(tree)
	changes = RichTextLabel.new()
	changes.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	changes.size_flags_stretch_ratio = 1.6
	changes.selection_enabled = true
	split.add_child(changes)


## Ports the scripts and folders at `paths` and shows what that would change
func open(paths: PackedStringArray) -> void:
	_paths = paths
	port = Port.of_project(paths)
	_show()
	if not visible:
		popup_centered()


func _show() -> void:
	tree.clear()
	changes.clear()
	var changed: PackedStringArray = port.changed()
	get_ok_button().disabled = changed.is_empty()
	_summary.text = "Nothing is written until you press Apply." if not changed.is_empty() else \
		"Nothing to change." if not _paths.is_empty() else "Select scripts or folders in the FileSystem dock, or open a script, then ask again."
	var root := tree.create_item()
	for path in changed:
		var file := tree.create_item(root)
		file.set_text(0, path.trim_prefix("res://"))
		file.set_tooltip_text(0, port.ported.get(path, ""))
		file.set_metadata(0, {"path": path, "line": 1})
		_rows(file, "Check these", port.notes, path, "text")
		_rows(file, "Left for you", port.left, path, "text")
	var others := port.left.filter(func(r: Dictionary) -> bool: return not changed.has(r.path))
	if not others.is_empty():
		_rows(root, "Left for you in other scripts", others, "", "text")
	_rows(root, "Stays as it is", port.skipped, "", "why")
	if not changed.is_empty():
		root.get_first_child().select(0)


func _rows(under: TreeItem, title_text: String, rows: Array, path: String, key: String) -> void:
	var its := rows.filter(func(r: Dictionary) -> bool: return path == "" or r.path == path)
	if its.is_empty():
		return
	var head := tree.create_item(under)
	head.set_text(0, "%s (%d)" % [title_text, its.size()])
	head.set_metadata(0, under.get_metadata(0) if under != tree.get_root() else null)
	for r: Dictionary in its:
		var row := tree.create_item(head)
		var place: String = "" if path != "" else r.path.trim_prefix("res://") + ": "
		row.set_text(0, place + ("line %d: " % r.line if r.has("line") else "") + r[key])
		row.set_autowrap_mode(0, TextServer.AUTOWRAP_WORD_SMART)
		row.set_tooltip_text(0, r[key])
		row.set_metadata(0, {"path": r.path, "line": r.get("line", 1)})


func _selected() -> void:
	var at: Variant = tree.get_selected().get_metadata(0)
	changes.clear()
	if not at is Dictionary or not port.changed().has(at.path):
		return
	changes.push_mono()
	for row: Array in port.diff(at.path):
		if row[0] == "@":
			changes.push_color(Color(0.55, 0.6, 0.7))
			changes.add_text("line %s\n" % row[1])
			changes.pop()
			continue
		var tint := {"-": Color(0.95, 0.45, 0.45), "+": Color(0.45, 0.85, 0.5)}
		if tint.has(row[0]):
			changes.push_color(tint[row[0]])
		changes.add_text("%s %s\n" % row)
		if tint.has(row[0]):
			changes.pop()
	changes.pop()


func _open() -> void:
	var at: Variant = tree.get_selected().get_metadata(0)
	if at is Dictionary and ResourceLoader.exists(at.path):
		EditorInterface.edit_script(load(at.path), at.line)
		EditorInterface.set_main_screen_editor("Script")


func _apply() -> void:
	var changed: PackedStringArray = port.changed()
	var unwritten: PackedStringArray = port.write()
	var done := PackedStringArray()
	for path in changed:
		if not unwritten.has(path):
			done.append(path)
	if not unwritten.is_empty():
		EditorInterface.get_editor_toaster().push_toast("Not written, as they changed meanwhile: %s. Ask for Make Simulated again." % ", ".join(unwritten),
			EditorToaster.SEVERITY_WARNING)
	written.emit(done)
