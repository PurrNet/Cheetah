class_name Boat
extends SimulatedIdentity

var buoy: Buoy


#@on(spawned)
func _launch() -> void:
	var b := preload("res://buoy.tscn").instantiate() as Buoy
	b.position = position
	buoy = b
	add_sibling(b)
	buoy = b
