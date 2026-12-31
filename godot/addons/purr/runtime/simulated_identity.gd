@icon("res://addons/purr/icons/SimulatedIdentity.svg")
## A node simulated in the match. Its typed fields are match state, the same on every machine.
## The line above a function says what runs it in the match: `#@simulate` (every tick), `#@on(damaged)` (a signal) or
## `#@command @with_ownership` (its owner's machine sends it).
## `_process`, functions with `@local` and `Simulated.view` run only on this machine.
## See addons/purr/docs/getting-started.md.
class_name SimulatedIdentity
extends Node3D

## The entity this node shows: {birth, lineage}. Empty until the match creates it.
var entity: Dictionary = preload("res://addons/purr/runtime/simulated_only.gd").entity_of(self)
## Whether the entity is still in the match. A destroyed node is hidden first, since a rollback can bring it back.
var alive := false
## Whether this machine's player owns the entity. Not for simulated code.
var is_owner := false
## The ID of the player who owns the entity, or 0 for none.
var owner_id := 0

## The simulation's tick. Write `#@simulate` above a function to run it every tick.
@warning_ignore("unused_signal")
signal tick(delta: float)
## Emitted when the entity is created, before its first tick. Handle it with `#@on(early_spawned)`.
@warning_ignore("unused_signal")
signal early_spawned
## Emitted when the entity is created or destroyed. Write `#@on(spawned)` above a function that handles
## it in the match, and `#@on(spawned) @local` above one for this machine.
@warning_ignore("unused_signal")
signal spawned
## Emitted when the entity is destroyed. Handle it with `#@on(destroyed)`, like `spawned`.
@warning_ignore("unused_signal")
signal destroyed
## Emitted when this machine starts or stops showing the entity. Handle them with
## `#@on(shown) @local`.
@warning_ignore("unused_signal")
signal shown
## Emitted when this machine stops showing the entity. Handle it with `#@on(hidden) @local`.
@warning_ignore("unused_signal")
signal hidden


## Gives this node to `player`. Simulated code only.
func give_ownership(_player: int) -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("give_ownership")


## Removes this node's owner. Simulated code only.
func remove_ownership() -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("remove_ownership")
