class_name Maker
extends SimulatedIdentity2D

# Makes a node with an angle past a round, turns it on, and says what it is

const BOLT := preload("res://scripts/bolt.tscn")
var made: Bolt
var angle := 0.0
var heading := 0.0


#@simulate
func _step(delta: float) -> void:
	if made == null:
		var bolt := BOLT.instantiate() as Bolt
		bolt.rotation = 7.0
		add_child(bolt)
		made = bolt
	else:
		made.rotation += delta
	angle = made.rotation
	heading = made.heading
