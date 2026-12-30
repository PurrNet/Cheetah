class_name SceneMark
extends SimulatedRigidBody3D

# Test-only: a body that SceneKeeper, which is in no scene, adds to the tree's root, where it stays through every change
# (`stays`), and one to each scene the match has, which goes with it.

var stays := false
var born := -1
var steps := 0


#@on(early_spawned)
func _begin() -> void:
	born = Match.tick


#@simulate
func _step(_delta: float) -> void:
	steps += 1
