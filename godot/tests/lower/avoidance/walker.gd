class_name Walker
extends SimulatedCharacterBody3D

@export var goal: Marker
@export var speed := 4.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var furthest := 0.0


#@simulate
func _walk(_delta: float) -> void:
	agent.target_position = goal.position
	agent.velocity = position.direction_to(agent.get_next_path_position()) * speed


#@on(agent.velocity_computed)
func _on_velocity_computed(safe_velocity: Vector3) -> void:
	velocity = safe_velocity
	move_and_slide()


#@simulate @after(_on_velocity_computed)
func _measure(_delta: float) -> void:
	furthest = maxf(furthest, position.length())
