class_name Gate
extends SimulatedIdentity

@export var open := true
@export var ways: Array[NavigationLink3D] = []
@onready var over: NavigationLink3D = $Over


#@simulate
func _hold(delta: float) -> void:
	$OverLink.enabled = open
	$Way.bidirectional = not open
	if over.enabled and over.is_bidirectional() and not over.is_enabled():
		over.set_bidirectional(false)
	over.navigation_layers |= 1 << 30
	over.set_navigation_layer_value(1, not over.get_navigation_layer_value(1))
	over.start_position = Vector3(0, 0, 1)
	over.end_position.z -= delta
	over.enter_cost = 2
	over.travel_cost *= 1.5
	over.set_global_end_position(over.get_global_start_position() + Vector3.UP * over.get_travel_cost())
	over.position.y = 1.0
	for way in ways:
		way.set_enabled(way.global_position.distance_to(position) < way.end_position.length())


func _process(_delta: float) -> void:
	show_open(over.enabled, over.end_position)


func show_open(_open: bool, _end: Vector3) -> void:
	pass
