class_name Rack
extends SimulatedIdentity

# Turns nodes it puts in lists, one of its own and one of a function's: kept

var spokes: Array[Spoke] = []
var turns := 0


#@on(spawned)
func _begin() -> void:
	for one: Spoke in Simulated.find_all(Spoke):
		spokes.append(one)


#@simulate
func _spin(delta: float) -> void:
	for one in spokes:
		one.rotation.x += delta
	spokes[next()].rotation.y += step()   # (which one, then how far)


func next() -> int:
	turns += 1
	return turns % 2


func step() -> float:
	turns += 1
	return 0.1 * turns
