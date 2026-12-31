## What the editor tells a game it plays, in the order it was said. Godot looks for messages between two lines of a script
## too (EngineDebugger::line_poll), and there the function that hears one is interrupted at its first line by the next: those
## that came together are heard last to first, in the middle of whatever the game was doing. So the editor numbers what it
## says, and here it waits for whoever it's for to ask.
class_name PurrFromEditor
extends RefCounted

static var _said := 0
var _waits := []   # [its number, what, the data]


## The editor's side: tells the game of `session`, an EditorDebuggerSession or null, what `to` hears
static func say(session: RefCounted, to: String, what: String, data: Array) -> void:
	if session != null and session.is_active():
		_said += 1
		session.send_message(to + ":" + what, data + [_said])


## The game's: for EngineDebugger.register_message_capture
func hear(what: String, data: Array) -> bool:
	_waits.append([data.pop_back(), what, data])
	return true


## Calls `on` with what was said, and its data, for each since this was last called
func each(on: Callable) -> void:
	var said := _waits
	_waits = []
	said.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0])
	for one: Array in said:
		on.call(one[1], one[2])
