class_name Marshal
extends SimulatedIdentity

# After every racer's ticks, a champion's own among them

var seen := 0


#@simulate @after(Racer)
func _watch(_delta: float) -> void:
	seen += 1
