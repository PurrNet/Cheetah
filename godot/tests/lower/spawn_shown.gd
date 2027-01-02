# A node that was made, which only a view uses once it's in the match
class_name Gun
extends SimulatedRigidBody3D

const GUN := preload("res://gun.tscn")

var shot := 0.0


#@simulate
func _step(_delta: float) -> void:
	var shell := GUN.instantiate() as Gun
	get_parent().add_child(shell)
	Simulated.view(func(): print(shell))
	var other := GUN.instantiate() as Gun
	other.shot = 2.0
	get_parent().add_child(other)
	if shot > 1.0:
		Simulated.view(func(): print(other.shot))
	var unseen := GUN.instantiate() as Gun
	unseen.shot = 1.0
	get_parent().add_child(unseen)
