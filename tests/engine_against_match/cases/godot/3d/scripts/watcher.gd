class_name Watcher
extends SimulatedIdentity

# Reads the RayCast3D under it, and moves

@export var way := Vector3.ZERO
@export var turn := 0.0
@onready var ray: RayCast3D = $Ray
var hit := false
var at := Vector3.ZERO
var normal := Vector3.ZERO


#@simulate
func _look(delta: float) -> void:
	position += way * delta
	rotation.y += turn * delta
	hit = ray.is_colliding()
	at = ray.get_collision_point() if hit else Vector3.ZERO
	normal = ray.get_collision_normal() if hit else Vector3.ZERO
