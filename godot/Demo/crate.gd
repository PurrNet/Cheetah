class_name Crate
extends SimulatedRigidBody3D

# A simulated RigidBody3D that players and bullets can push. Restart puts it back.

signal restarted

var home := Vector3.ZERO
var facing := Quaternion.IDENTITY


#@on(early_spawned)
func _setup() -> void:
	home = position
	facing = quaternion


#@on(restarted)
func _reset() -> void:
	position = home
	quaternion = facing
	linear_velocity = Vector3.ZERO
	angular_velocity = Vector3.ZERO
