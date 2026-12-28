@icon("res://addons/purr/icons/SimulatedAnimatableBody3D.svg")
## An AnimatableBody3D simulated in the match. Simulated code moves it and it pushes dynamic bodies.
## Its CollisionShape3D children are its shapes.
class_name SimulatedAnimatableBody3D
extends AnimatableBody3D

## Records this body for `Simulated.rewind_3d()`. Needs `cheetah/max_rewind` above 0.
@export var rewind := false
var entity: Dictionary = preload("res://addons/purr/runtime/simulated_only.gd").entity_of(self)
var alive := false
## Whether this machine's player owns the entity.
var is_owner := false
## The ID of the player who owns the entity, or 0 for none.
var owner_id := 0
@warning_ignore("unused_signal")
signal tick(delta: float)
@warning_ignore("unused_signal")
signal early_spawned
@warning_ignore("unused_signal")
signal spawned
@warning_ignore("unused_signal")
signal destroyed
@warning_ignore("unused_signal")
signal shown
@warning_ignore("unused_signal")
signal hidden
@warning_ignore("unused_signal")
signal joint_broke(other: Node3D, force: Vector3, torque: Vector3)


func give_ownership(_player: int) -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("give_ownership")


func remove_ownership() -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("remove_ownership")


func _enter_tree() -> void:
	if not Engine.is_editor_hint():
		sync_to_physics = false
