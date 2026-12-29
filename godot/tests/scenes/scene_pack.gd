class_name ScenePack
extends SimulatedIdentity

# Test-only: the root of pack.tscn, which SceneKeeper makes in the first level and which is kept across scene changes, as a
# player's node is. It loses its lid and takes the item that lies in that level, which goes along with it.

var steps := 0


#@on(early_spawned)
func _setup() -> void:
	reparent(get_tree().root)


#@simulate
func _step(_delta: float) -> void:
	steps += 1
	if steps != 5:
		return
	for item: SceneItem in Simulated.find_all(SceneItem):
		item.reparent(self)
