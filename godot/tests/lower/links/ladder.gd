class_name Ladder
extends SimulatedIdentity

@export var tall := 3.0
var rungs: Array[Navigation.Link] = []


#@on(spawned)
func _stand() -> void:
	var up := Navigation.Link.new()
	up.start_position = Vector3(0, 0, 1)
	up.end_position = Vector3(0, tall, -1)
	up.bidirectional = false
	up.travel_cost = 3.0
	up.navigation_layers = 1 | 1 << 2
	Navigation.set_links(self, [up])


#@command @with_ownership
func add_drop() -> void:
	var down := Navigation.Link.new()
	down.start_position = Vector3(0, tall, -1)
	down.end_position.z = 2.0
	rungs.append(down)
	rungs[0].enabled = tall > down.end_position.z
	Navigation.set_links(self, rungs)


#@command @with_ownership
func fold() -> void:
	Navigation.set_links(self, [])
