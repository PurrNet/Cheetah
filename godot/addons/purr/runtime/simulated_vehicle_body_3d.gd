@icon("res://addons/purr/icons/SimulatedVehicleBody3D.svg")
## A VehicleBody3D simulated in the match, the same on every machine: a car on its VehicleWheel3D children. Godot's own
## physics never moves it. In simulated code, set `engine_force`, `steering` and `brake`, here or on one wheel.
## Its CollisionShape3D children are its shapes.
class_name SimulatedVehicleBody3D
extends VehicleBody3D

## Records this body for `Simulated.rewind_3d()`. Needs `cheetah/max_rewind` above 0.
@export var rewind := false
## The entity this node shows: {birth, lineage}. Empty until the match creates it.
var entity: Dictionary = preload("res://addons/purr/runtime/simulated_only.gd").entity_of(self)
## Whether the entity is still in the match. A destroyed node is hidden first, since a rollback can bring it back.
var alive := false
## Whether this machine's player owns the entity.
var is_owner := false
## The ID of the player who owns the entity, or 0 for none.
var owner_id := 0
## The simulation's tick. Write `#@simulate` above a function to run it every tick.
@warning_ignore("unused_signal")
signal tick(delta: float)
## Emitted when the entity is created, before its first tick. Handle it with `#@on(early_spawned)`.
@warning_ignore("unused_signal")
signal early_spawned
## Emitted when the entity is created. Write `#@on(spawned)` above a function that handles it in the match, and
## `#@on(spawned) @local` above one for this machine.
@warning_ignore("unused_signal")
signal spawned
## Emitted when the entity is destroyed. Handle it with `#@on(destroyed)`, like `spawned`.
@warning_ignore("unused_signal")
signal destroyed
## Emitted when this machine starts showing the entity. Handle it with `#@on(shown) @local`.
@warning_ignore("unused_signal")
signal shown
## Emitted when this machine stops showing the entity. Handle it with `#@on(hidden) @local`.
@warning_ignore("unused_signal")
signal hidden
## Emitted when a joint of this body breaks, because it was pulled or turned too hard. `other` is the body it held this
## one to.
@warning_ignore("unused_signal")
signal joint_broke(other: Node3D, force: Vector3, torque: Vector3)


## Gives this node to `player`. Simulated code only.
func give_ownership(_player: int) -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("give_ownership")


## Removes this node's owner. Simulated code only.
func remove_ownership() -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("remove_ownership")


func _enter_tree() -> void:
	if not Engine.is_editor_hint():
		# Box3D enforces axis locks in the simulation; clear them on the frozen visual follower so Godot's physics
		# server never clamps global_transform back toward 0 on locked axes.
		axis_lock_linear_x = false
		axis_lock_linear_y = false
		axis_lock_linear_z = false
		axis_lock_angular_x = false
		axis_lock_angular_y = false
		axis_lock_angular_z = false
		freeze_mode = RigidBody3D.FREEZE_MODE_STATIC
		freeze = true
