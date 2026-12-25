class_name Tug
extends SimulatedRigidBody3D

# A RigidBody3D's forces, impulses, torques and mass, its own and another node's; and another node's field changed
# through `(node as Tug)`

var pulls := 0
var home := Vector3.ZERO
var other: Tug


func _ready() -> void:
	Simulated.on(tick, _step)
	Simulated.on(body_entered, _entered)


func _step(_delta: float) -> void:
	apply_central_impulse(Vector3.UP * mass)
	apply_impulse(Vector3(10.0, 0.0, 0.0), Vector3(0.0, 1.0, 0.0))
	apply_impulse(Vector3.UP)
	apply_central_force(Vector3.UP * 4.0)
	apply_force(Vector3(5.0, 0.0, 0.0), Vector3(0.0, 1.0, 0.0))
	apply_torque_impulse(Vector3.UP)
	apply_torque(Vector3.UP * 2.0)
	mass = 3.0
	if other != null:
		other.apply_central_force(Vector3.UP * other.mass)
		other.apply_torque_impulse(Vector3.UP)
		other.apply_torque(Vector3.UP)
		if other.linear_velocity.length() > 9.0:
			other.linear_velocity *= 0.5
			other.angular_velocity.y = 0.0


func _entered(body: Node3D) -> void:
	if body is Tug:
		(body as Tug).pulls += 1
		(body as Tug).home.y = 2.0
		(body as Tug).linear_velocity = Vector3.ZERO
