## Edits in every editor of a match: the game's side of it, for a game the editor plays. The
## match's lines (purr/embed.h) go to the editor over Godot's debugger (purr_edits.gd), and what the editor's tool
## answers goes into the match. No export has it.
extends Node

const CAPTURE := "purr_edits"

var _runner: PurrRunner
var _heard := PurrFromEditor.new()


func follow(runner: PurrRunner) -> void:
	_runner = runner
	runner.add_child(self)


func _ready() -> void:
	EngineDebugger.register_message_capture(CAPTURE, _heard.hear)
	EngineDebugger.send_message(CAPTURE + ":start", [])


func _exit_tree() -> void:
	EngineDebugger.unregister_message_capture(CAPTURE)


func _process(_delta: float) -> void:
	_heard.each(_told)
	while true:
		var line: String = _runner.simulation.edits_next()
		if line == "":
			return
		EngineDebugger.send_message(CAPTURE + ":line", [line])


func _told(_what: String, data: Array) -> void:
	var line: String = data[0]
	if line.begins_with("from\t"):
		_runner.held_folder = line.trim_prefix("from\t")
	_runner.simulation.edits_take(line)
