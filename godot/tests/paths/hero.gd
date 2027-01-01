class_name RigHero
extends SimulatedIdentity

# Test-only: made by code, and finds what the scene has from its root

var center: RigCenter
var number := 0
var mark := Vector3.ZERO
var unmarked := false


#@on(spawned)
func _came() -> void:
	center = get_tree().current_scene.get_node("Center") as RigCenter
	number = center.number
	var found := get_tree().current_scene.get_node_or_null("Spots/Mark") as Node3D
	unmarked = found == null
	if found != null:
		mark = found.global_position


#@simulate
func _step(_delta: float) -> void:
	if is_instance_valid(center):
		center.met += 1
		position = center.position
