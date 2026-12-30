class_name RigVisitor
extends SimulatedIdentity

# Test-only: goes across a gate and back, a region of its own that it opens and shuts itself. Where it was before each time is
# kept for play_agents.gd

@export var gate: NavigationRegion3D
@export var to: Vector3

@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D

var ticks := 0
var home := Vector3.ZERO
var stood: Array[Vector3] = []


#@simulate
func _visit(delta: float) -> void:
	ticks += 1
	if ticks == 1:
		home = position
	if ticks % 500 == 0 and ticks <= 2000:
		stood.append(position)
	if ticks == 500:
		gate.enabled = true
	if ticks == 1000:
		gate.navigation_layers = 1 << 5
	if ticks == 1500:
		gate.set_navigation_layer_value(1, true)
	agent.target_position = to if ticks <= 1000 else home
	if not agent.is_navigation_finished():
		position = position.move_toward(agent.get_next_path_position(), 4.0 * delta)
