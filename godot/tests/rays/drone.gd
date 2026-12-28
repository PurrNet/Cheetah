class_name RigDrone
extends SimulatedIdentity

# Test-only: made by code, with a ray under it that it names where it asks it

var below := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	if $"Under/Ray".is_colliding():
		below = $"Under/Ray".get_collision_point()
