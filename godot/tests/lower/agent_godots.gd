class_name Astray
extends SimulatedCharacterBody3D

@onready var agent: NavigationAgent3D = $NavigationAgent3D
@export var region: NavigationRegion3D
@export var flat_agent: NavigationAgent2D

var goal := Vector3.ZERO


#@simulate
func _walk(_delta: float) -> void:
	var path := NavigationServer3D.map_get_path(get_world_3d().navigation_map, position, goal, true)

