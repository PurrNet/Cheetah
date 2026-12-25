## A Consensus room opened from the editor's Play with a build its project doesn't know:
## the editor registers it with the account signed in there, asked over the debugger, so the game never has the
## account's key. The editor's side is build/purr_debugger.gd.
class_name PurrConsensus
extends Node

## The name its messages go under, both ways ("purr_consensus:register")
const NAME := "purr_consensus"

## Who is asked to register a build: the editor
var ask := func(key: String, build: String, players: int) -> void: EngineDebugger.send_message(NAME + ":register", [key, build, players])
var _runner: Node   # the PurrRunner: not named, as the runner names this class, and a cycle of names leaks both at exit
var _build := ""    # what the editor was asked to register, "" for nothing


func follow(runner: Node) -> void:
	_runner = runner
	runner.add_child(self)


func _ready() -> void:
	process_mode = Node.PROCESS_MODE_ALWAYS
	_runner.simulation.consensus_registers(true)
	if EngineDebugger.is_active() and not EngineDebugger.has_capture(NAME):
		EngineDebugger.register_message_capture(NAME, hear)


func _exit_tree() -> void:
	if EngineDebugger.has_capture(NAME):
		EngineDebugger.unregister_message_capture(NAME)


func _process(_delta: float) -> void:
	if _runner.simulation == null or int(_runner.status.get("consensus", 0)) != 1:
		_build = ""
		return
	var waits: Array = _runner.simulation.consensus_unregistered()
	if waits.is_empty():
		_build = ""
	elif _build != waits[0]:
		_build = waits[0]
		ask.call(_runner.project_key(), _build, int(waits[1]))   # one that never answers is the embed's to say


## What the editor says: "registered", the build and "" or why it couldn't be. False for a word it doesn't know.
func hear(what: String, data: Array) -> bool:
	if what != "registered" or data.size() != 2:
		return false
	if _build != "" and data[0] == _build:
		_build = ""
		_runner.simulation.consensus_registered(str(data[1]))
	return true
