## Time travel for the debugger's Time Travel tab (purr_travel_tab.gd), the game's side: what the tab says is done to
## the match through the runner, and what the match's ticks are goes back ten times a second while any are kept.
class_name PurrTravel
extends Node

## The name its messages go under, both ways ("purr_travel:pause")
const NAME := "purr_travel"
const SECONDS := 0.1
# <embed_api enums>
## purr_embed_travel_state, as `travel().state` is
enum State { OFF = 0, NONE = 1, LIVE = 2, PAUSED = 3, REPLAY = 4 }
## ...and PURR_TRAVEL_CAN_*, as `travel().can` holds: what each call would do something of now
enum Can { PAUSE = 1, BACK = 2, STEP = 4, CONTINUE = 8, SAVE = 16, OPEN = 32 }
# </embed_api>

## What was asked for and couldn't be done, "" for nothing
var problem := ""
## Who is told the match's state: the editor
var tell := func(state: Dictionary) -> void: EngineDebugger.send_message(NAME + ":state", [state, problem])
## What the tab says
var heard := PurrFromEditor.new()
var _runner: Node   # the PurrRunner: not named, as the runner names this class, and a cycle of names leaks both at exit
var _show := -1      # the tick to show at the next frame: a drag asks for many between two, and the last is enough
var _since := 0.0
var _keeping := false


func follow(runner: Node) -> void:
	_runner = runner
	runner.add_child(self)


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	if EngineDebugger.is_active() and not EngineDebugger.has_capture(NAME):
		EngineDebugger.register_message_capture(NAME, heard.hear)
		EngineDebugger.send_message(NAME + ":ready", [])   # the tab answers with how long to keep


func _exit_tree() -> void:
	if EngineDebugger.has_capture(NAME):
		EngineDebugger.unregister_message_capture(NAME)


func _process(delta: float) -> void:
	heard.each(_do)
	if _show >= 0:
		_runner.show_tick(_show)
		_show = -1
		_since = SECONDS
	_since += delta
	if _keeping and _since >= SECONDS:
		_since = 0.0
		tell.call(_runner.travel())


# Does what the tab says
func _do(what: String, data: Array) -> void:
	problem = ""
	if what != "show" and _show >= 0:   # what comes after a tick asked for is about that tick
		_runner.show_tick(_show)
		_show = -1
	match what:
		"keep":
			_runner.set_time_travel(float(data[0]))
			_keeping = float(data[0]) > 0.0
			if not _keeping:
				tell.call(_runner.travel())
		"pause":
			_runner.pause()
		"resume":
			_runner.resume()
		"show":
			_show = int(data[0])
		"step":
			_runner.step()
		"continue":
			if _runner.continue_from_here():
				_runner.resume()
		"save":
			if not _runner.save_recording(data[0]):
				problem = "Can't save the recording to %s. Check that the match has started and the folder can be written to." % data[0]
		"open":
			var bytes := FileAccess.get_file_as_bytes(data[0])
			if bytes.is_empty():
				problem = "Can't read %s. Choose a .purrrec file." % data[0]
			elif not _runner.replay(bytes) and String(_runner.travel().get("refused", "")) == "":
				problem = "Can't replay %s. Choose a .purrrec file saved by this game." % data[0]
		"end":
			_runner.end_replay()
	_since = SECONDS   # told in this frame
