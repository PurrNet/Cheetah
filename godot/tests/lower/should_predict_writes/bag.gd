class_name Bag
extends SimulatedComponent

var owner_was := 0
var left := 3


func take() -> int:
	left -= 1
	return left
