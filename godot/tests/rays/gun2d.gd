class_name RigGun2D
extends SimulatedIdentity2D

# Test-only: turns, and looks along the ray on its scaled mount in the same tick

@export var sight: RayCast2D
@export var drone: PackedScene
var ticks := 0
var seen := Vector2.ZERO


func _ready() -> void:
	Simulated.on(tick, _step)


func _step(_delta: float) -> void:
	ticks += 1
	if ticks == 20:
		rotation = PI / 2
		sight.force_raycast_update()
		seen = sight.get_collision_point()
		var made := drone.instantiate() as RigDrone2D
		made.position = Vector2(0, 980)
		get_parent().add_child(made)
