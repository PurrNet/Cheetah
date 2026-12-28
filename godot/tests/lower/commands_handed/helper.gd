extends Node

# A command handed to a function of the project's own, which sends it: naming it runs nothing

var thing: Thing


func _ready() -> void:
	send_later(thing.add, [1])
	self.send_later(thing.add, [2])


func send_later(command: Callable, arguments: Array) -> void:
	Simulated.send_command(command, arguments)
