class_name Lost
extends SimulatedCharacterBody3D

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var seen := 0.0


#@simulate
func _walk(_delta: float) -> void:
	agent.get_rid()
	agent.pathfinding_algorithm = 0
	agent.set_path_max_distance(2.0)
	agent.set_navigation_map(1)
	agent.target_position = 3
	agent.target_position.w = 1.0
	agent.navigation_layers = 1.5
	seen = agent.simplify_epsilon
	agent.get_next_path_position(1)
	agent.target_reached.emit()
	agent.set_navigation_layer_value(2)
	agent.simplify_path = true


#@on(agent.link_reached)
func _linked(_details: Dictionary) -> void:
	seen += 1.0


#@on(agent.waypoint_reached)
func _corner() -> void:
	seen += 1.0


#@on_changed(agent)
func _new_agent() -> void:
	seen += 1.0


#@on(agent.waypoint_reached)
func _met(details: Dictionary) -> void:
	seen = details.position.x
	if details.owner == null:
		seen = details["type"]
	details.position = Vector3.ZERO
	print(details)


#@on(agent.waypoint_reached)
func _older(at: Vector3) -> void:
	seen = at.x
