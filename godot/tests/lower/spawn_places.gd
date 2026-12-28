class_name SpawnPlaces
extends SimulatedIdentity

# Where a node code adds goes: under this node, beside it, above it by get_parent() and under another. Beside a node at the
# top of the scene is at the top too, and a named node that isn't there is said. A list of scenes the Inspector fills holds
# their numbers

@export var scenes: Array[PackedScene]
@export var other: SpawnPlaces
var made_of := 0


#@on(spawned)
func _begin() -> void:
	var under := preload("res://spawn_places.tscn").instantiate() as SpawnPlaces
	under.position = Vector3(1, 0, 0)
	add_child(under)
	var beside := scenes[made_of].instantiate() as SpawnPlaces
	add_sibling(beside)
	var above := scenes[1].instantiate() as SpawnPlaces
	get_parent().add_child(above)
	if other == null:
		return
	var others := scenes[scenes.size() - 1].instantiate() as SpawnPlaces
	other.add_child(others)
