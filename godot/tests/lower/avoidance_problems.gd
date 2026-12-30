class_name Astray
extends SimulatedCharacterBody3D

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D
@onready var _old: NavigationAgent3D = $NavigationAgent3D
var seen := 0.0


#@simulate
func _walk(_delta: float) -> void:
	agent.set_time_horizon_obstacles(1.0)
	agent.velocity = 3
	agent.velocity.w = 3.0
	agent.set_velocity(1.0)
	agent.avoidance_enabled = 1
	agent.set_max_speed(1.0)
	agent.set_avoidance_mask_value(2)
	agent.velocity_computed.emit(Vector3.ZERO)
	_safe(Vector3.ZERO, 1)
	seen = agent.get_velocity().x


#@on(agent.velocity_computed) @before(Stages.PHYSICS)
func _safe(_velocity: Vector3) -> void:
	seen += 1.0


#@on(agent.velocity_computed)
func _none() -> void:
	seen += 1.0


#@on(_old.velocity_computed)
func _olds(_velocity: Vector3) -> void:
	seen += 1.0


#@on(agent.velocity_computed) @local @verified
func _show(_velocity: Vector3) -> void:
	pass
