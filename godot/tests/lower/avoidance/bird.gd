class_name Bird
extends SimulatedIdentity

@export var goal := Vector3.ZERO
@onready var agent: PurrNavigationAgent3D = $PurrNavigationAgent3D
var flown := 0.0


#@on(agent.velocity_computed) @local
func _chirp(safe_velocity: Vector3) -> void:
	print("off to ", safe_velocity)
