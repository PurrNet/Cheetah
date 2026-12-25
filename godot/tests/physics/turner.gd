class_name Turner
extends SimulatedAnimatableBody3D

# Test-only: what purr_godot_physics's Standing character stands on (rig.tscn): it slides and turns about its own y.
@export var tip := false
var tilt := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	if tip:
		tilt = minf(tilt + 1.2 * delta, 0.12)
		quaternion = Quaternion(Vector3.BACK, tilt)
		return
	position.x += delta
	quaternion = quaternion * Quaternion(Vector3.UP, delta)
