class_name Wardens
extends SimulatedSystem


#@simulate
static func _shut(door: Door) -> void:
	if door.shut:
		door.wall.carve_navigation_mesh = true
	door.wall.position.y = 0.0


#@simulate
static func _lay(crate: Crate) -> void:
	if crate.wide > 3.0:
		var floor_ := Geometry.MeshData.new()
		Navigation.set_ground(crate, Navigation.NavMesh.from_mesh(floor_), 0.25)
