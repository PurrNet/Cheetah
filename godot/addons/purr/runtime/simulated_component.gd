@icon("res://addons/purr/icons/SimulatedComponent.svg")
## Simulated data added to an entity by a child node of a simulated node.
## Its typed fields belong to the same entity as its parent, so you can combine several without inheritance.
## This machine's code (`_process`, `_ready`, view lambdas) can read them every frame.
class_name SimulatedComponent
extends Node

## The entity this component belongs to: {birth, lineage}. Empty until the match creates it.
var entity: Dictionary = preload("res://addons/purr/runtime/simulated_only.gd").entity_of(self)
## Whether the entity is still in the match.
var alive := false
## The ID of the player who owns the entity, or 0 for none.
var owner_id := 0
## Whether this machine's player owns the entity. Not for simulated code.
var is_owner := false
