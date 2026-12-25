@icon("res://addons/purr/icons/SimulatedIdentity2D.svg")
## A 2D node simulated in the match, without a physics body. Its typed fields are match state, the same on every machine.
## Connect match code at the top of `_ready` with `Simulated.on(tick, _move)`, `Simulated.on(damaged, _hurt)` or
## `Simulated.command(fn).with_sender()` / `.with_ownership()`.
## `_process`, `Simulated.local`, `Simulated.verified` and `Simulated.view` run only on this machine.
## See addons/purr/docs/getting-started.md.
class_name SimulatedIdentity2D
extends Node2D

## The entity this node shows: {birth, lineage}. Empty until the match creates it.
var entity: Dictionary = {}
## Whether the entity is still in the match. A destroyed node is hidden first, since a rollback can bring it back.
var alive := false
## Whether this machine's player owns the entity. Not for simulated code.
var is_owner := false
## The ID of the player who owns the entity, or 0 for none.
var owner_id := 0

## Emitted every simulation tick. Connect it in `_ready` with `Simulated.on(tick, _move)`.
@warning_ignore("unused_signal")
signal tick(delta: float)
## Emitted when the entity is created, before its first tick. Connect it with `Simulated.on(early_spawned, _setup)`.
@warning_ignore("unused_signal")
signal early_spawned
## Emitted when the entity is created or destroyed. Connect them with `Simulated.on` in the match, or
## `Simulated.local` / `Simulated.verified` on this machine.
@warning_ignore("unused_signal")
signal spawned
@warning_ignore("unused_signal")
signal destroyed
## Emitted when this machine starts or stops showing the entity. Connect them with `Simulated.local` or
## `Simulated.verified`.
@warning_ignore("unused_signal")
signal shown
# hidden is CanvasItem's own signal, which the runner emits as the 3D bases'


## Gives this node to `player`. Simulated code only.
func give_ownership(_player: int) -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("give_ownership")


## Removes this node's owner. Simulated code only.
func remove_ownership() -> void:
	preload("res://addons/purr/runtime/simulated_only.gd").say("remove_ownership")
