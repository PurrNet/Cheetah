## Controls which players receive entities and components. Hidden state is never sent to other players.
## Simulated code only.
class_name Visibility
extends RefCounted

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")

## Creates a visibility group with these players. Entities and components can share it.
static func create_group(_audience: Audience) -> VisibilityGroup:
	_Only.say("Visibility.create_group")
	return VisibilityGroup.new()

## Changes the players of a group, for everything that uses it.
static func update_group(_group: VisibilityGroup, _audience: Audience) -> void:
	_Only.say("Visibility.update_group")

## Destroys a group. Entities that still use it stay hidden.
static func destroy_group(_group: VisibilityGroup) -> void:
	_Only.say("Visibility.destroy_group")

## Sends an entity only to the players in a group.
static func set_group(_target: Node, _group: VisibilityGroup) -> void:
	_Only.say("Visibility.set_group")

## Sends one component of an entity only to an [Audience] or [VisibilityGroup].
## Example: [code]Visibility.set_component(self, SecretVault, Audience.only(owner_id))[/code]
static func set_component(_target: Node, _component_class: Variant, _audience_or_group: Variant) -> void:
	_Only.say("Visibility.set_component")

## Makes a component visible to everyone who receives its entity again.
static func reset_component(_target: Node, _component_class: Variant) -> void:
	_Only.say("Visibility.reset_component")
