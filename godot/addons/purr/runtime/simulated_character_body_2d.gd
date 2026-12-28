@icon("res://addons/purr/icons/SimulatedCharacterBody2D.svg")
## A CharacterBody2D simulated in the match. In simulated code, use `velocity`, `move_and_slide()`, `is_on_floor()`,
## `is_on_wall()`, `is_on_ceiling()`, `get_floor_normal()` and `get_wall_normal()` as in Godot. A moving platform takes it along.
## It needs exactly one CollisionShape2D or CollisionPolygon2D child. See addons/purr/docs/getting-started.md.
class_name SimulatedCharacterBody2D
extends CharacterBody2D

## Records this body for `Simulated.rewind_2d()`. Needs `cheetah/max_rewind` above 0.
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
# `hidden` is CanvasItem's own signal, which the runner emits as the 3D bases'


func give_ownership(_player: int) -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("give_ownership")


func remove_ownership() -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("remove_ownership")
