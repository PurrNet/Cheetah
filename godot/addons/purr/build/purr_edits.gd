## Edits in every editor of a match: the editor's side of it. `purr edits` does the work, and
## runs while a game this editor started plays: what the games' matches say (purr_edits_game.gd, over Godot's debugger)
## goes to it, and its answers go back. What it asks and tells the person is shown here.
@tool
extends RefCounted

const CAPTURE := "purr_edits"
const FOLDER := "res://.godot/purr/play"
const Said := preload("res://addons/purr/build/purr_said.gd")
const Program := preload("res://addons/purr/build/purr_program.gd")
## There once the person answered Always: this project's on this machine, and in no commit
const ALWAYS := "res://.godot/purr/take-host-edits"


## A `purr edits` under way
class _Tool:
	var _program := Program.new()
	var _reader := Thread.new()
	var _lock := Mutex.new()
	var _said := PackedStringArray()
	var ending := false

	## "", or why it couldn't start
	func start(purr: String) -> String:
		if not _program.start(purr, ["edits", ProjectSettings.globalize_path(FOLDER), "--godot",
				"--always", ProjectSettings.globalize_path(ALWAYS), "--messages", "json"]):
			return "%s can't be started%s" % [purr, Said.because(_program.why)]
		return "" if _reader.start(_read) == OK else "there's no thread to hear `purr edits` on"

	func _read() -> void:
		var had := PackedByteArray()
		while true:
			var bytes: PackedByteArray = _program.read()   # waits for some
			if bytes.is_empty():
				return   # it ended
			var end := bytes.rfind(0x0a)
			if end < 0:
				had.append_array(bytes)
				continue
			had.append_array(bytes.slice(0, end))
			var lines := had.get_string_from_utf8().split("\n")
			had = bytes.slice(end + 1)
			_lock.lock()
			_said.append_array(lines)
			_lock.unlock()

	func tell(line: String) -> void:
		if not ended():
			_program.write(line + "\n")

	func said() -> PackedStringArray:
		_lock.lock()
		var lines := _said
		_said = PackedStringArray()
		_lock.unlock()
		return lines

	func ended() -> bool:
		return not _reader.is_alive()

	## Once it ended, or as it does: what it said was wrong
	func close() -> String:
		_reader.wait_to_finish()
		var heard := Said.read(0, _program.read_all(true))
		return heard.messages[0].text if heard.messages.size() > 0 else heard.output.strip_edges()


var _debugger: EditorDebuggerPlugin
var _note: Callable   # says a line in the Cheetah panel
var _purr := ""
var _built := ""      # the line that says what the project's last build is of
var _tool: _Tool
var _ending: Array[_Tool] = []
var _games := {}      # the debugger's sessions that play
var _dialog: AcceptDialog


func _init(debugger: EditorDebuggerPlugin, note: Callable) -> void:
	_debugger = debugger
	_note = note


## The project was built for the running game
func built(purr: String, project_args: PackedStringArray) -> void:
	_purr = purr
	_built = "\t".join(PackedStringArray(["", "built", ProjectSettings.globalize_path(PurrBuild.SOURCE), ProjectSettings.globalize_path(PurrBuild.OUT)]) + project_args)
	if _tool != null:
		_tell(_built)
	elif not _games.is_empty():
		_start()


func heard(message: String, data: Array, id: int) -> void:
	match message.trim_prefix(CAPTURE + ":"):
		"start":
			gone(id)
			_games[id] = true
			if _tool == null and _purr != "":
				_start()
		"line":
			_tell("%d\t%s" % [id, data[0]])


## A game ended
func gone(id: int) -> void:
	if not _games.erase(id):
		return
	_tell("%d\tover" % id)
	if not _games.is_empty():
		return
	_end()
	_close_dialog()
	_note.call("")


func poll() -> void:
	for tool: _Tool in _ending.duplicate():
		if tool.ended():
			tool.close()
			_ending.erase(tool)
	if _tool == null:
		return
	var ended := _tool.ended()   # before what it said last is read
	for line in _tool.said():
		_heard(line)
	if ended and _tool != null:
		var why := _tool.close()
		_tool = null
		_close_dialog()
		_error("the edits of this match's players aren't shared any more, as `purr edits` ended%s. Stop the game and play again." % (": " + why.trim_suffix(".") if why != "" else ""))


func stop() -> void:
	_games.clear()
	_end()
	for tool in _ending:
		tool.close()
	_ending.clear()
	_close_dialog()


func _start() -> void:
	_tool = _Tool.new()
	var why := _tool.start(_purr)
	if why != "":
		_tool = null
		_error("the edits of this match's players aren't shared: %s. Check that the file is there and can be run, stop the game and play again." % why)
		return
	if _built != "":
		_tell(_built)


func _end() -> void:
	if _tool == null:
		return
	_tell("\tover")
	_ending.append(_tool)
	_tool = null


func _tell(line: String) -> void:
	if _tool != null:
		_tool.tell(line)


func _heard(line: String) -> void:
	var id := line.get_slice("\t", 0)
	var said := line.substr(id.length() + 1)
	match said.get_slice("\t", 0):
		"ask":
			_ask(said.split("\t"))
		"dismiss":
			_close_dialog()
		"note":
			var text := _text(said)
			_note.call("Purr: " + text if text != "" else "")
		"warn":
			_warn(_text(said))
		_:
			var session := _debugger.get_session(int(id))
			if session != null and session.is_active():
				session.send_message(CAPTURE + ":line", [said])


static func _text(said: String) -> String:
	return said.get_slice("\t", 1).replace("\v", "\n")


func _warn(text: String) -> void:
	push_warning("Purr: " + text)
	_note.call("Purr: " + text)
	EditorInterface.get_editor_toaster().push_toast("Purr: " + text, EditorToaster.SEVERITY_WARNING)


func _error(text: String) -> void:
	push_error("Purr: " + text)
	_note.call("Purr: " + text)


# title, question, what it means, yes, always, no, and what each of those is
func _ask(said: PackedStringArray) -> void:
	_close_dialog()
	_dialog = AcceptDialog.new()
	_dialog.title = said[1]
	_dialog.dialog_text = (said[2] + "\n\n" + said[3]).replace("\v", "\n")
	_dialog.exclusive = false   # the editor goes on being used
	_dialog.ok_button_text = said[4]
	_dialog.get_ok_button().tooltip_text = said[7]
	_dialog.add_button(said[5], true, "always").tooltip_text = said[8]
	_dialog.add_cancel_button(said[6]).tooltip_text = said[9]
	_dialog.confirmed.connect(_answer.bind("yes"))
	_dialog.custom_action.connect(func(_action: StringName) -> void: _answer("always"))
	_dialog.canceled.connect(_answer.bind("no"))
	EditorInterface.popup_dialog_centered(_dialog)
	DisplayServer.window_request_attention()   # the game's window is in front


func _answer(word: String) -> void:
	_tell("\tanswer\t" + word)
	_close_dialog()


func _close_dialog() -> void:
	if _dialog != null:
		_dialog.queue_free()
		_dialog = null
