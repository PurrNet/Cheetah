class_name Patrol
extends SimulatedCharacterBody3D

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D


#@on(spawned)
func _start() -> void:
	agent.set_target_position(Vector3(4, 0, 0))
	agent.avoidance_enabled = true
	agent.radius = 0.6
	agent.height = 1.8
	agent.max_speed = 6
	agent.neighbor_distance = 12.0
	agent.max_neighbors = 4
	agent.time_horizon_agents = 1.5
	agent.time_horizon_obstacles = 0.25
	agent.avoidance_layers = 1 | 1 << 2
	agent.avoidance_mask |= 4
	agent.avoidance_priority = 0.5
	agent.use_3d_avoidance = false
	agent.keep_y_velocity = not agent.keep_y_velocity
	agent.set_avoidance_layer_value(2, true)
	agent.set_avoidance_mask_value(3, agent.get_avoidance_mask_value(2) or agent.get_avoidance_layer_value(1))


# As Godot's docs have it, where avoidance is off too
#@simulate
func _walk(_delta: float) -> void:
	var new_velocity := position.direction_to(agent.get_next_path_position()) * 4.0
	if agent.avoidance_enabled:
		agent.set_velocity(new_velocity)
	else:
		_on_velocity_computed(new_velocity)


#@on(agent.velocity_computed)
func _on_velocity_computed(safe_velocity: Vector3) -> void:
	velocity = safe_velocity
	move_and_slide()


#@simulate
func _slow(delta: float) -> void:
	agent.velocity.y = 0.0
	agent.velocity *= 1.0 - delta
	if agent.velocity.length() < 0.1:
		agent.avoidance_enabled = false
