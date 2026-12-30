class_name Strider
extends CharacterBody3D

@onready var agent: NavigationAgent3D = $NavigationAgent3D
var speed = 4.0


func _ready():
	# As before Purr
	agent.velocity_computed.connect(Callable(_on_velocity_computed))
	agent.target_reached.connect(_on_there)


func _physics_process(_delta):
	agent.set_target_position(Vector3(4, 0, 0))
	if agent.is_navigation_finished():
		return
	var new_velocity: Vector3 = position.direction_to(agent.get_next_path_position()) * speed
	if agent.avoidance_enabled:
		agent.set_velocity(new_velocity)
	else:
		_on_velocity_computed(new_velocity)


func _on_velocity_computed(safe_velocity: Vector3):
	velocity = safe_velocity
	move_and_slide()


func _on_there():
	print("there")
