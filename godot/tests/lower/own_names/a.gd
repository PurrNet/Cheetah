# What `sort` calls the two it compares
class_name A
extends SimulatedIdentity

var order: Array[int] = [3, 1, 2]


#@simulate
func _step(_delta: float) -> void:
	order.sort()
	order.append(order.size())
