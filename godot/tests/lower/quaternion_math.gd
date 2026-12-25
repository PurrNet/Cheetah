class_name TurretMath
extends SimulatedIdentity

var target_euler: Vector3 = Vector3(0.0, 1.5, 0.0)
var last_euler: Vector3 = Vector3.ZERO
var align_dot: float = 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var desired := Quaternion.from_euler(target_euler)
	quaternion = quaternion.slerp(desired, clampf(delta * 4.0, 0.0, 1.0)).normalized()
	align_dot = quaternion.dot(desired)
	last_euler = quaternion.get_euler()
