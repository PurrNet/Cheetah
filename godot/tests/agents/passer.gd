class_name RigPasser
extends SimulatedIdentity

# Test-only: goes straight to a place by the velocity its agent hands back, over nothing it could walk. Where it was each
# tick is kept for play_agents.gd

@export var to: Vector3
@export var speed := 3.0

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var ticks := 0
var step := 0.0
var wanted := Vector3.ZERO
var late := 0   # the ticks it was handed another than it had just set, of those it avoids nobody in
var trail: Array[Vector3] = []


#@simulate
func _pass(delta: float) -> void:
	ticks += 1
	step = delta
	wanted = (to - position).limit_length(minf(speed, ticks * 0.1))
	agent.velocity = wanted


#@on(agent.velocity_computed)
func _on_velocity_computed(safe_velocity: Vector3) -> void:
	if not agent.avoidance_enabled and safe_velocity != wanted:
		late += 1
	position += safe_velocity * step
	trail.append(position)
