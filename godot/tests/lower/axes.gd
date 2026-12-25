class_name Weathercock
extends SimulatedIdentity

# A node's basis, read as Godot code reads it: an axis, and a vector turned by it. Its own in its parent and in the world,
# and another node's. `transform.origin` is its position

var target: Weathercock
var ahead := Vector3.ZERO
var turn := Quaternion.IDENTITY


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(delta: float) -> void:
	var direction := (transform.basis * Vector3(1, 0, delta)).normalized()
	ahead = -global_transform.basis.z
	ahead += -transform.basis.z * delta + global_basis.x + basis * direction
	ahead = global_basis * (ahead + Vector3.UP)
	turn = basis.get_rotation_quaternion() * global_transform.basis.get_rotation_quaternion()
	ahead = transform * Vector3(0, 1, 0) + self.global_transform * ahead
	transform.origin.y += delta
	ahead.x = global_transform.origin.x
	if target != null:
		ahead = -target.global_transform.basis.z + target.global_basis * Vector3(0, 0, 2)
		ahead += target.basis.y + target.transform.basis * ahead
		ahead = target.global_transform * Vector3(0, 1, 0) + target.global_transform.origin
		ahead = target.global_rotation
		target.global_rotation = ahead
		target.global_rotation_degrees.y += 5.0
	for other: Weathercock in Simulated.find_all(Weathercock):
		ahead += other.global_basis.x
