class_name SceneGuard
extends SimulatedIdentity

# Test-only: a node of part.tscn, which stands on that scene's own ground.

var steps := 0
var on_ground := false


#@simulate
func _step(_delta: float) -> void:
	steps += 1
	var down := PhysicsRayQueryParameters3D.create(global_position, global_position + Vector3.DOWN * 2.0)
	var hit := get_world_3d().direct_space_state.intersect_ray(down)
	on_ground = not hit.is_empty()
