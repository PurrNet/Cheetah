class_name Boat
extends SimulatedIdentity

var buoy: Buoy


func _ready() -> void:
	Simulated.on(spawned, _launch)


func _launch() -> void:
	var b := preload("res://buoy.tscn").instantiate() as Buoy
	b.position = position
	buoy = b
	add_sibling(b)
	buoy = b
