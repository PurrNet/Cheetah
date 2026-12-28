class_name Strider
extends SimulatedIdentity

# Test-only, in purr_godot_demo's arena: it slides along x by its stride, which a Sprinter writes again.


#@simulate
func _step(delta: float) -> void:
	position.x += delta * stride()


func stride() -> float:
	return 1.0
