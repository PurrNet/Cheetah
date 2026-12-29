class_name Lost
extends SimulatedCharacterBody3D

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var seen := 0.0


#@simulate
func _walk(_delta: float) -> void:
	agent.avoidance_enabled = true
	agent.velocity = Vector3.ZERO
	agent.set_target_position(Vector3.ZERO)
	agent.set_navigation_map(1)
	agent.target_position = 3
	agent.target_position.w = 1.0
	agent.navigation_layers = 1.5
	seen = agent.time_horizon_agents
	agent.get_next_path_position(1)
	agent.target_reached.emit()
	agent.set_navigation_layer_value(2)
	agent.simplify_path = true


#@on(agent.velocity_computed)
func _safe(_velocity: Vector3) -> void:
	seen += 1.0


#@on(agent.waypoint_reached)
func _corner() -> void:
	seen += 1.0


#@on_changed(agent)
func _new_agent() -> void:
	seen += 1.0
