class_name Thing
extends SimulatedIdentity

var count := 0


func _process(_delta: float) -> void:
	_later(add, [1])


func _later(command: Callable, arguments: Array) -> void:
	Simulated.send_command(command, arguments)


#@command @sender
func add(_sender: int, amount: int) -> void:
	count += amount
