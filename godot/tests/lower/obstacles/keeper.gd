class_name Keeper
extends SimulatedCharacterBody3D

@export var door: Door
@export var walls: Array[NavigationObstacle3D] = []
@export var ways: Array[NavigationRegion3D] = []
@onready var keep_out: NavigationObstacle3D = $KeepOut
@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var seen := 0
var kept := Navigation.Obstacle.new()


#@simulate
func _guard(delta: float) -> void:
	agent.target_position = door.position
	keep_out.velocity = velocity
	keep_out.radius = move_toward(keep_out.radius, 2.0, delta)
	keep_out.velocity.y = 0.0
	if keep_out.get_avoidance_layer_value(3):
		keep_out.set_avoidance_layer_value(3, false)
	keep_out.avoidance_layers |= 1 << 4
	if door != null and door.wall.affect_navigation_mesh:
		door.wall.height += 0.5
		door.way.navigation_layers = 3
	for wall in walls:
		wall.set_avoidance_enabled(wall.global_position.distance_to(position) > wall.get_radius())
		seen += wall.vertices.size()
	if ways.size() > 1 and ways[0].is_enabled():
		ways[1].set_navigation_layer_value(2, not ways[0].get_navigation_layer_value(2))


#@on(agent.waypoint_reached)
func _drop(details: Dictionary) -> void:
	var made := preload("res://crate.tscn").instantiate() as Crate
	made.position = details.position
	get_parent().add_child(made)
	var shape := Navigation.Obstacle.new()
	shape.radius = 0.5
	shape.velocity = Vector3.RIGHT
	Navigation.set_obstacle(made, shape)
	kept = shape
	kept.height = 2


#@on(body_entered)
func _met(other: Node3D) -> void:
	if other is NavigationObstacle3D:
		(other as NavigationObstacle3D).use_3d_avoidance = true


# An obstacle that code picks, told what more code works out
#@on(Simulated.player_joined)
func _let_in(_player: int) -> void:
	walls[next()].radius = wider()
	walls[next()].velocity.y += wider()


func next() -> int:
	seen += 1
	return seen % 2


func wider() -> float:
	seen += 1
	return seen * 0.5
