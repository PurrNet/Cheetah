class_name SceneItem
extends SimulatedIdentity

# Test-only: lies on a plain node of the first level till ScenePack takes it. A copy of the level has one again.

var steps := 0


#@simulate
func _step(_delta: float) -> void:
	steps += 1
