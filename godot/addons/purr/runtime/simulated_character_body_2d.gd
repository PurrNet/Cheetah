@icon("res://addons/purr/icons/SimulatedCharacterBody2D.svg")
## A CharacterBody2D simulated in the match. In simulated code, use `velocity`, `move_and_slide()`, `is_on_floor()`,
## `is_on_wall()`, `is_on_ceiling()`, `get_floor_normal()` and `get_wall_normal()` as in Godot. A moving platform takes it along.
## It needs exactly one CollisionShape2D or CollisionPolygon2D child. See addons/purr/docs/getting-started.md.
class_name SimulatedCharacterBody2D
extends CharacterBody2D

## Records this body for `Simulated.rewind_2d()`. Needs `cheetah/max_rewind` above 0.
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
# `hidden` is CanvasItem's own signal, which the runner emits as the 3D bases'


## Gives this node to `player`. Simulated code only.
func give_ownership(_player: int) -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("give_ownership")


## Removes this node's owner. Simulated code only.
func remove_ownership() -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("remove_ownership")
