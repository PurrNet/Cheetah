extends Node

# What runs a command here, or hands it to Godot, which would; and a function that is no command, which nothing can send

signal pressed(sender: int, amount: int)

var thing: Thing


func _ready() -> void:
	pressed.connect(thing.add)
	send_later(thing.add.bind(1), [1])
	thing.add.call(1, 1)
	thing.add(1, 1)
	send_later(thing.reset, [])
	create_tween().tween_callback(thing.add)


func send_later(command: Callable, arguments: Array) -> void:
	Simulated.send_command(command, arguments)
