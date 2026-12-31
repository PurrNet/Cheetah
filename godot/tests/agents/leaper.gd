class_name RigLeaper
extends SimulatedCharacterBody3D

# Test-only: a body that leaps over the links on its way, by the code of docs/pages/navigation.md. Where it was in each tick,
# and as it was told to leap, is kept for play_agents.gd to look at

@export var goals: PackedVector3Array
@export var speed := 4.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var leaping := false
var leg := 0
var trail: Array[Vector3] = []
var starts: Array[Vector3] = []   # where it was told of each link
var exits: Array[Vector3] = []
var landed: Array[int] = []
var over: Array[int] = []   # 1 for each link that was the pit's, 2 for the step's
var _heard: Array = []


#@on(spawned)
func _start() -> void:
	agent.target_position = goals[0]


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


#@simulate
func _note(_delta: float) -> void:
	trail.append(position)
	if starts.size() > landed.size() and not leaping:
		landed.append(trail.size() - 1)


#@on(agent.link_reached)
func _leap(details: Dictionary) -> void:
	velocity = (details.link_exit_position - position) / 0.8 - get_gravity() * 0.4
	leaping = true
	starts.append(position)
	exits.append(details.link_exit_position)


#@on(agent.link_reached)
func _which(details: Dictionary) -> void:
	var step := $"../Step"
	if details.owner == $"../Pit":
		over.append(1)
	if details.owner == step:
		over.append(2)


#@on(agent.navigation_finished)
func _there() -> void:
	if leg + 1 < goals.size():
		leg += 1
		agent.target_position = goals[leg]


#@on(agent.link_reached) @local
func _hear(details: Dictionary) -> void:
	_heard.append([details.owner.name, details.link_exit_position])
