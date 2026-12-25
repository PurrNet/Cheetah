class_name Marksman
extends SimulatedRigidBody3D

# Historical collider queries: opting this body into rewind history, rewinding to the owning player's view time,
# checking availability, and casting rays and shapes against the rewound space state.

var hit_y := 0.0
var seen: Node3D
var near := 0
var drop := 0.0


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	rewind = true
	var space := Simulated.rewind_3d()
	if space == null:
		return
	var shot := space.intersect_ray(PhysicsRayQueryParameters3D.create(position, position + Vector3.FORWARD * 10.0))
	if shot:
		hit_y = shot.position.y
		seen = shot.collider
	var hull := SphereShape3D.new()
	hull.radius = 1.5
	var around := PhysicsShapeQueryParameters3D.new()
	around.shape = hull
	around.transform = global_transform
	around.exclude = [self]
	var crowd := space.intersect_shape(around)
	if crowd:
		for other in crowd:
			near += 1
	var fall := PhysicsShapeQueryParameters3D.new()
	fall.shape = BoxShape3D.new()
	fall.transform = Transform3D(Basis(), position)
	fall.motion = Vector3.DOWN * 4.0
	fall.exclude = [self]
	var moved := space.cast_motion(fall)
	drop = moved[0] * 4.0
