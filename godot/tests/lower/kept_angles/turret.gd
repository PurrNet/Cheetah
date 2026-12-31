class_name Turret
extends SimulatedIdentity

# Turns a child, through a function too, and lets go of its own angles in each way there is

var gun: Gun
const BOLT := preload("res://bolt.tscn")
var seen := Vector3.ZERO


#@simulate
func _aim(delta: float) -> void:
	gun.rotation.x += delta
	raise(gun, delta)
	var turned := rotation
	turned.x += delta
	rotation = turned
	seen = rotation
	rotate_y(delta)
	seen = rotation
	quaternion = quaternion
	seen = rotation
	look_at(gun.global_position)
	seen = rotation


func raise(what: Node3D, by: float) -> void:
	what.rotation_degrees.x += by


#@on(spawned)
func _begin() -> void:
	for one: Gun in Simulated.find_all(Gun):
		gun = one
	var made := BOLT.instantiate() as Bolt
	made.rotation = Vector3(0, 7, 0)
	add_child(made)
	var other := BOLT.instantiate() as Bolt
	add_child(other)
