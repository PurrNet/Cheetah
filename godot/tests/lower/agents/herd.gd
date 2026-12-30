class_name Herd
extends SimulatedSystem


#@simulate
static func _graze(sheep: Sheep, agent: PurrNavigationAgent3D, delta: float) -> void:
	agent.target_position = sheep.pasture
	agent.path_desired_distance = maxf(agent.path_desired_distance, 0.5)
	agent.target_position.y -= 0.5
	sheep.position += (agent.get_next_path_position() - sheep.position).limit_length(delta)


#@on(PurrNavigationAgent3D.target_reached)
static func _full(sheep: Sheep) -> void:
	sheep.meals += 1


#@on(PurrNavigationAgent3D.waypoint_reached)
static func _step(details: Dictionary, sheep: Sheep) -> void:
	sheep.last = details["position"]


#@on(PurrNavigationAgent3D.path_changed) @local
static func _bleat(sheep: Sheep, agent: PurrNavigationAgent3D) -> void:
	print(sheep.name, agent.target_position)
