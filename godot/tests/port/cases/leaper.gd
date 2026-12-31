class_name Leaper
extends CharacterBody3D

@onready var agent: NavigationAgent3D = $NavigationAgent3D
var leaping = false


func _ready():
	agent.link_reached.connect(_on_link_reached)
	agent.waypoint_reached.connect(_on_waypoint_reached)


func _physics_process(delta):
	if leaping:
		velocity += get_gravity() * delta
	else:
		velocity = position.direction_to(agent.get_next_path_position()) * 4.0
	move_and_slide()
	leaping = leaping and not is_on_floor()


# Over the gap
func _on_link_reached(details: Dictionary):
	if details.owner == $"../Ladder":
		return
	velocity = (details.link_exit_position - position) / 0.8 - get_gravity() * 0.4
	leaping = true


func _on_waypoint_reached(details):
	print(details["position"])
