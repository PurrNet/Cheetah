class_name Crowd
extends SimulatedSystem


#@simulate
static func _wander(bird: Bird, agent: PurrNavigationAgent3D) -> void:
	agent.velocity = bird.goal - bird.position


#@on(PurrNavigationAgent3D.velocity_computed)
static func _fly(safe_velocity: Vector3, bird: Bird, delta: float) -> void:
	bird.position += safe_velocity * delta


#@on(PurrNavigationAgent3D.velocity_computed)
static func _tire(safe_velocity: Vector3, bird: Bird, agent: PurrNavigationAgent3D) -> void:
	bird.flown += safe_velocity.length() / agent.max_speed


#@on(PurrNavigationAgent3D.velocity_computed) @local
static func _flap(safe_velocity: Vector3, bird: Bird) -> void:
	print(bird.name, safe_velocity)
