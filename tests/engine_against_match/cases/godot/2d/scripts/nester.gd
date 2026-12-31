class_name Nester
extends SimulatedIdentity2D

# Makes a scene with a node in it that's turned some rounds already, and says that one's angle

const NEST := preload("res://scripts/nest.tscn")
var made: Nest
var angle := 0.0


#@simulate
func _step(_delta: float) -> void:
	if made == null:
		var nest := NEST.instantiate() as Nest
		nest.rotation = 1.0
		add_child(nest)
		made = nest
	angle = made.angle
