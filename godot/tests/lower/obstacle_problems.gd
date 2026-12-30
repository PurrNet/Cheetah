class_name Gate
extends SimulatedIdentity

@export var wall: NavigationObstacle3D
@export var way: NavigationRegion3D
@export var flat: NavigationObstacle2D
var seen := 0.0


#@simulate
func _run(_delta: float) -> void:
	wall.affect_navigation_mesh = 1
	wall.velocity.w = 1.0
	wall.radius.x = 1.0
	wall.vertices = [1, 2]
	wall.avoidance_enabled |= true
	wall.set_navigation_map(get_world_3d().navigation_map)
	seen = wall.get_radius(1)
	wall.set_avoidance_layer_value(1)
	way.navigation_mesh = null
	way.travel_cost = 2.0
	way.bake_navigation_mesh()
	var made := NavigationObstacle3D.new()
	var shape := Navigation.Obstacle.new()
	shape.size = 1.0
	shape.radius = Vector3.ONE
	Navigation.set_obstacle(shape)
	Navigation.set_obstacle(self, wall)
	Navigation.remove_obstacle(self, shape)
	Navigation.set_ground(self, Navigation.NavMesh.from_mesh(Geometry.MeshData.new()), true)


#@on(spawned)
func _start() -> void:
	NavigationServer3D.obstacle_create()
	wall.get_rid()
	wall.vertices.append(Vector3.ZERO)
	wall.vertices += [Vector3.ZERO]
	wall.set_height()
	wall.set_height(true)


#@on_changed(wall)
func _new_wall() -> void:
	seen += 1.0
