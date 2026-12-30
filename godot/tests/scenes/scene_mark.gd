class_name SceneMark
extends SimulatedRigidBody3D

# Test-only: a body that SceneKeeper adds to the tree's root, and one beside the first level's own root, which stay there through
# every change (`stays`), and one that it adds, once it's in no scene, to each scene the match has, which goes with it.

var stays := false
var born := -1
var steps := 0


#@on(early_spawned)
func _begin() -> void:
	born = Match.tick


#@simulate
func _step(_delta: float) -> void:
	steps += 1
