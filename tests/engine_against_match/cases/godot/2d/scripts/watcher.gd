class_name Watcher
extends SimulatedIdentity2D

# Reads the RayCast2D under it, and moves

@export var way := Vector2.ZERO
@export var turn := 0.0
@onready var ray: RayCast2D = $Ray
var hit := false
var at := Vector2.ZERO
var normal := Vector2.ZERO


#@simulate
func _look(delta: float) -> void:
	position += way * delta
	rotation += turn * delta
	hit = ray.is_colliding()
	at = ray.get_collision_point() if hit else Vector2.ZERO
	normal = ray.get_collision_normal() if hit else Vector2.ZERO
