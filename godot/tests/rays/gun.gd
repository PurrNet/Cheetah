class_name RigGun
extends SimulatedIdentity

# Test-only: turns, and looks along the ray on its scaled mount in the same tick

@export var sight: RayCast3D
@export var drone: PackedScene
var ticks := 0
var seen := Vector3.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 20:
		quaternion = Quaternion(Vector3.UP, PI / 2)
		sight.force_raycast_update()
		seen = sight.get_collision_point()
		var made := drone.instantiate() as RigDrone
		made.position = Vector3(0, 2, 60)
		get_parent().add_child(made)
