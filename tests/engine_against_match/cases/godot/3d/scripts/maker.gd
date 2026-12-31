class_name Maker
extends SimulatedIdentity

# Makes a node with angles past a round, turns it on, and says what they are

const BOLT := preload("res://scripts/bolt.tscn")
var made: Bolt
var angles := Vector3.ZERO
var heading := 0.0


#@simulate
func _step(delta: float) -> void:
	if made == null:
		var bolt := BOLT.instantiate() as Bolt
		bolt.rotation = Vector3(2, 7, 0)
		add_child(bolt)
		made = bolt
	else:
		made.rotation.y += delta
	angles = made.rotation
	heading = made.heading
