# The match has a Layers of its own for bodies: what's hidden and counted here is this one
class_name Layers
extends SimulatedIdentity

var left := 3


#@simulate
func _step(_delta: float) -> void:
	if left == 3:
		Visibility.set_component(self, Layers, Audience.none)
	if left == 0:
		Visibility.reset_component(self, Layers)
	if Simulated.find_all(Layers).size() > 1 or Simulated.find_all(Layers).is_empty():
		left -= 1
