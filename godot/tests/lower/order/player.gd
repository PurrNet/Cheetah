class_name Player
extends SimulatedIdentity

var x := 0.0


#@simulate
func _move(delta: float) -> void:
	x += delta


#@on(spawned) @before(Wolf)
func _arm() -> void:
	x = 1.0
