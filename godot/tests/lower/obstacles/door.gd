class_name Door
extends SimulatedIdentity

@export var shut := true
@onready var wall: NavigationObstacle3D = $Wall
@onready var way: NavigationRegion3D = $"../Way"


#@simulate
func _hold(_delta: float) -> void:
	if wall.affect_navigation_mesh != shut:
		wall.affect_navigation_mesh = shut
		way.enabled = not shut


#@command @with_ownership
func toggle() -> void:
	shut = not shut


func _process(_delta: float) -> void:
	modulate(wall.affect_navigation_mesh, way.enabled)


func modulate(_shut: bool, _open: bool) -> void:
	pass
