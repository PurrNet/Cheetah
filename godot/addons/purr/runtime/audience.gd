## A set of players who receive simulated state.
## Use it with [Visibility] to hide entities or components from everyone else.
class_name Audience
extends RefCounted

const _Only = preload("res://addons/purr/runtime/simulated_only.gd")

## Every player in the match.
static var all: Audience:
	get:
		return new()

## No players.
static var none: Audience:
	get:
		return new()

## An audience containing only this player.
static func only(_player: int) -> Audience:
	_Only.say("Audience.only")
	return new()

## An audience containing every player in the list.
static func from(_players: Array[int]) -> Audience:
	_Only.say("Audience.from")
	return new()

## Adds a player to this writable audience.
func add(_player: int) -> void:
	_Only.say("Audience.add")

## Removes a player from this writable audience.
func remove(_player: int) -> void:
	_Only.say("Audience.remove")

## Whether this audience includes the given player.
func contains(_player: int) -> bool:
	_Only.say("Audience.contains")
	return false
