## The editor's Cheetah panel: what the last build or check found, a row a problem, at its script's line. Double-click a
## row to open the script there.
@tool
class_name PurrDock
extends VBoxContainer

var _summary: Label
var _list: Tree


var _note: Label


## A line above the rest, for what is on its way (the addon's purr being fetched); "" hides it
func show_note(text: String) -> void:
	_note.text = text
	_note.visible = text != ""


## The PurrNet project's link (addons/purrnet), on top: the autoload that runs the match has no inspector, so this is
## where a project links
const LINK_ROW := "res://addons/purrnet/purrnet_link_row.gd"
const UPDATE_ROW := "res://addons/purr/build/purr_update_row.gd"
const NO_LINK := "To link a PurrNet project, which exported games need for Consensus rooms, add the PurrNet addon: copy addons/purrnet from the Cheetah zip into this project's addons folder, then choose Project > Reload Current Project."
const ADDON_ZIP := "https://github.com/PurrNet/Cheetah-Godot/archive/refs/heads/main.zip"


# Load the optional editor scripts only after the first scan has finished reloading them.
func add_project_link() -> void:
	var row: Control = load(LINK_ROW).new() if ResourceLoader.exists(LINK_ROW) else _without_link()
	add_child(row)
	move_child(row, 0)
	if DisplayServer.get_name() == "headless":
		return   # Nobody is there to press Update
	var update: Control = load(UPDATE_ROW).new()
	add_child(update)
	move_child(update, 0)
	update.watch()


# In the link's place where the project has addons/purr alone: what is missing, and where it is
func _without_link() -> Control:
	var row := HBoxContainer.new()
	var why := Label.new()
	why.text = NO_LINK
	why.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	why.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	row.add_child(why)
	var download := Button.new()
	download.text = "Download"
	download.tooltip_text = ADDON_ZIP
	download.pressed.connect(func() -> void: OS.shell_open(ADDON_ZIP))
	row.add_child(download)
	return row


func _init() -> void:
	custom_minimum_size = Vector2(0, 160)
	_note = Label.new()
	_note.visible = false
	add_child(_note)
	_summary = Label.new()
	_summary.text = "Purr: builds the game before Play and checks simulated scripts when you save."
	_summary.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	add_child(_summary)
	_list = Tree.new()
	_list.hide_root = true
	_list.columns = 2
	_list.set_column_expand(0, false)
	_list.set_column_custom_minimum_width(0, 260)
	_list.size_flags_vertical = Control.SIZE_EXPAND_FILL
	# Room for five rows whatever is above the list: the link's row is three lines tall while no project is linked,
	# and a list squeezed into the panel's last 46 px has its first row under the toast of the problem it lists
	_list.custom_minimum_size = Vector2(0, 120)
	_list.item_activated.connect(_open)
	add_child(_list)


## `res://player.gd:12:5: error PGD0018: ...`: a problem as one line, as the Output panel shows it
static func line_of(d: Dictionary) -> String:
	var at: String = d.file
	if d.line > 0:
		at += ":%d:%d" % [d.line, d.col]
	var head: String = (at + ": " if at != "" else "") + d.severity
	if d.code != "":
		head += " " + d.code
	head += ": " + d.message
	for n in d.notes:
		head += "\n    note: " + n
	return head


static func _headless_lines(built: bool, diagnostics: Array[Dictionary], output: String) -> PackedStringArray:
	var lines := PackedStringArray()
	var explained := false
	for d in diagnostics:
		if d.severity == "error" or d.severity == "warning":
			lines.append(line_of(d))
		if d.severity == "error":
			explained = true
	if not built and not explained:
		lines.append("Cheetah: simulation build failed. Run the separate build steps in the Testing guide.\n" + output.strip_edges())
	return lines


func show_result(build: PurrBuild, full: bool) -> void:
	_list.clear()
	var root := _list.create_item()
	var errors := 0
	var warnings := 0
	for d in build.diagnostics + build.hints:
		if d.severity == "error":
			errors += 1
		else:
			warnings += 1
		var row := _list.create_item(root)
		var at: String = d.file.get_file() if d.file != "" else "Purr"
		if d.line > 0:
			at += ":%d" % d.line
		row.set_text(0, at)
		row.set_tooltip_text(0, d.file)
		row.set_text(1, ("%s: " % d.code if d.code != "" else "") + d.message)
		row.set_tooltip_text(1, line_of(d))
		row.set_custom_color(1, get_theme_color("error_color", "Editor") if d.severity == "error" else get_theme_color("warning_color", "Editor"))
		row.set_metadata(0, d)
		for n in d.notes:
			var sub := _list.create_item(row)
			sub.set_text(1, n)
			sub.set_metadata(0, d)
	if errors == 0 and warnings == 0:
		_summary.text = "Purr: %s. No problems." % ("game built" if full else "simulated scripts checked")
	else:
		_summary.text = "Purr: %d error%s, %d warning%s.%s Double-click one to open its script." % [
			errors, "" if errors == 1 else "s", warnings, "" if warnings == 1 else "s",
			" Fix the errors to play." if full and errors > 0 else ""]


func _open() -> void:
	var row := _list.get_selected()
	if row == null:
		return
	var d: Dictionary = row.get_metadata(0)
	var file: String = d.file
	if file == "" or not file.begins_with("res://") or not ResourceLoader.exists(file):
		return
	var res := load(file)
	if res is Script:
		EditorInterface.edit_script(res, max(int(d.line), 1), max(int(d.col) - 1, 0))
		EditorInterface.set_main_screen_editor("Script")
	else:
		EditorInterface.edit_resource(res)
