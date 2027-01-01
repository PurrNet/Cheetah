class_name PushSystem
extends SimulatedSystem


#@simulate
static func _push(body: E, time: float) -> void:
	body.linear_velocity += Vector3.UP * time
	body.hits += 1


#@simulate
static func _pull(enemy: Enemy, world: float) -> void:
	enemy.health += world
	enemy.position += Vector3.UP * world
