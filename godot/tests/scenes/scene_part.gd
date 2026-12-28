class_name ScenePart
extends SimulatedIdentity

# Test-only: the root of part.tscn, a scene SceneArena opens beside the level and lets go of. It has nodes with no script
# and a simulated node of its own (SceneGuard) under it.

var opened_at := -1


#@on(early_spawned)
func _setup() -> void:
	opened_at = Match.tick
