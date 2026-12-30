class_name RigStroller
extends SimulatedCharacterBody3D

# Test-only: moves by the pattern Godot's docs have, which calls the signal's own function where avoidance is off, and turns
# that off and on

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var ticks := 0
var moves := 0


#@simulate
func _stroll(_delta: float) -> void:
	ticks += 1
	if ticks % 40 == 0:
		agent.avoidance_enabled = not agent.avoidance_enabled
	var new_velocity := Vector3(1, 0, 0)
	if agent.avoidance_enabled:
		agent.set_velocity(new_velocity)
	else:
		_on_velocity_computed(new_velocity)


#@on(agent.velocity_computed)
func _on_velocity_computed(safe_velocity: Vector3) -> void:
	moves += 1
	velocity = safe_velocity
	move_and_slide()
