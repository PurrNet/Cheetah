class_name Leaper
extends SimulatedCharacterBody3D

@export var goal: Node3D
@export var speed := 4.0
@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var leaping := false
var ladders := 0
var landed := Vector3.ZERO


#@on(spawned)
func _start() -> void:
	agent.target_position = goal.position


#@simulate
func _run(delta: float) -> void:
	if leaping:
		velocity += get_gravity() * delta
	elif agent.is_navigation_finished():
		return
	else:
		velocity = position.direction_to(agent.get_next_path_position()) * speed
	move_and_slide()
	leaping = leaping and not is_on_floor()


#@on(agent.link_reached)
func _leap(details: Dictionary) -> void:
	velocity = (details.link_exit_position - position) / 0.8 - get_gravity() * 0.4
	leaping = true


#@on(agent.link_reached)
func _climb(details: Dictionary) -> void:
	if details.owner is Ladder or details["owner"] == goal:
		ladders += 1
	var way := details.owner as NavigationLink3D
	if way.travel_cost > 2.0 and details.type == NavigationPathQueryResult3D.PATH_SEGMENT_TYPE_LINK:
		way.enabled = false
	details.owner.navigation_layers = 2
	landed = details.get("link_exit_position") - details["link_entry_position"] + details.get("position")


# What's added to the link goes under that: `details.owner` is no node's `owner`
#@on(agent.link_reached)
func _raise(details: Dictionary) -> void:
	var one := preload("res://ladder.tscn").instantiate() as Ladder
	details.owner.add_child(one)
	var beside := preload("res://ladder.tscn").instantiate() as Ladder
	(details.owner as Node3D).add_sibling(beside)
	var way = details.owner
	var last := preload("res://ladder.tscn").instantiate() as Ladder
	way.add_child(last)


#@on(agent.waypoint_reached)
func _corner(details) -> void:
	if details.type == NavigationPathQueryResult3D.PATH_SEGMENT_TYPE_LINK and details.owner != null:
		landed = details.link_exit_position
	if details.has("link_entry_position"):
		landed = details.link_entry_position
	if "link_exit_position" in details and details.has("position"):
		landed = details.get("link_exit_position", details.position)
