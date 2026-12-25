class_name Crate
extends SimulatedRigidBody3D

# A simulated RigidBody3D that players and bullets can push. Restart puts it back.

@warning_ignore("unused_signal")   # emitted by the arena
signal restarted

var home := Vector3.ZERO
var facing := Quaternion.IDENTITY


func _ready() -> void:
	Simulated.on(early_spawned, _setup)
	Simulated.on(restarted, _reset)


func _setup() -> void:
	home = position
	facing = quaternion


func _reset() -> void:
	position = home
	quaternion = facing
	linear_velocity = Vector3.ZERO
	angular_velocity = Vector3.ZERO
