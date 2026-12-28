class_name Thing
extends SimulatedIdentity

var count := 0


#@command @sender
func add(_sender: int, amount: int) -> void:
	count += amount


func reset() -> void:
	count = 0
