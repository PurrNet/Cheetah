class_name SceneWeight
extends SimulatedRigidBody3D

# Test-only: a body of two shapes under SceneKeeper in the level's file, kept with that node through every change, and freed
# with a later copy's.

var born := -1
var steps := 0
var whole := false   # its second shape is there


#@on(early_spawned)
func _begin() -> void:
	born = Match.tick


#@simulate
func _step(_delta: float) -> void:
	steps += 1
	var from := global_position + Vector3(3, 3, 0)
	var hit := get_world_3d().direct_space_state.intersect_ray(PhysicsRayQueryParameters3D.create(from, from + Vector3.DOWN * 4.0))
	whole = not hit.is_empty()
