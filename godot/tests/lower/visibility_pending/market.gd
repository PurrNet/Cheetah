class_name Market
extends SimulatedIdentity


func _ready() -> void:
	Simulated.on(spawned, _open)


func _open() -> void:
	var lot := preload("res://lot.tscn").instantiate() as Lot
	Visibility.set_group(lot, Visibility.create_group(Audience.none))
	Visibility.set_component(lot, Weight, Audience.none)
	Visibility.reset_component(lot, Weight)
	add_child(lot)
