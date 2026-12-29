class_name RigGuard
extends SimulatedCharacterBody3D

# Test-only: a body that goes to one place and back, moved by its velocity as Godot's docs have it, and what its agent told
# this machine

@export var goal: Vector3
@export var speed := 5.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var home := Vector3.ZERO
var arrivals := 0
var _cheers := 0


#@on(spawned)
func _start() -> void:
	home = position


#@simulate
func _patrol(_delta: float) -> void:
	agent.target_position = goal if arrivals % 2 == 0 else home
	if agent.is_navigation_finished():
		arrivals += 1
		return
	velocity = position.direction_to(agent.get_next_path_position()) * speed
	velocity.y = -1.0
	move_and_slide()


#@on(agent.target_reached) @local
func _cheer() -> void:
	_cheers += 1
