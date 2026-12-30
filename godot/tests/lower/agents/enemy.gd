class_name Enemy
extends SimulatedCharacterBody3D

@export var target: Enemy
@export var speed := 4.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var arrivals := 0
var corner := Vector3.ZERO
var left := 0.0
var way: Array[Vector3] = []


#@simulate
func _chase(_delta: float) -> void:
	agent.target_position = target.position
	if agent.is_navigation_finished():
		return
	velocity = position.direction_to(agent.get_next_path_position()) * speed
	move_and_slide()


#@on(spawned)
func _start() -> void:
	agent.path_desired_distance = 0.5
	agent.target_desired_distance *= 2.0
	agent.path_max_distance = 3.0
	agent.path_height_offset -= 0.25
	agent.navigation_layers = 3
	agent.navigation_layers |= 1 << 4
	agent.set_navigation_layer_value(2, false)


#@simulate
func _look(_delta: float) -> void:
	left = agent.distance_to_target()
	if agent.is_target_reachable() and not agent.is_target_reached():
		corner = agent.get_final_position()
	way = agent.get_current_navigation_path()
	if agent.get_current_navigation_path_index() < way.size() and agent.get_navigation_layer_value(2):
		corner = way[agent.get_current_navigation_path_index()]
	if agent.target_position.y > 2.0:
		agent.target_position.y = 0.0
		agent.target_position += Vector3.UP


#@on(agent.navigation_finished)
func _arrived() -> void:
	arrivals += 1


#@on(agent.waypoint_reached)
func _passed(details: Dictionary) -> void:
	corner = details.position


#@on(agent.target_reached) @local
func _cheer() -> void:
	print("there")


func flee(from: Vector3) -> void:
	agent.target_position = position + (position - from)
