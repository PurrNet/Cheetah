class_name Rack
extends SimulatedIdentity

# Turns nodes it puts in lists, one of its own and one of a function's: kept

var spokes: Array[Spoke] = []


#@on(spawned)
func _begin() -> void:
	for one: Spoke in Simulated.find_all(Spoke):
		spokes.append(one)


#@simulate
func _spin(delta: float) -> void:
	for one in spokes:
		one.rotation.x += delta
