class_name MarkedRacer
extends SimulatedIdentity

# Test-only: a player of purr_godot_attributes (attributes_host.gd). Its `#@...` say what the match runs, what this
# machine runs, as predicted and once the server confirms it, and what its players and its console send.

signal damaged(amount: int)

@export var tank: MarkedTank
var ticks := 0
var turned := 0.0
var shots := 0
var was_fire := false
var hp := 10
var called := ""
var asked_by := 0
var steps := ""   # which half of the tick ran first, in the last tick

# This machine's
var _flashes := 0
var _confirmed := 0
var _shown_hp: Array[int] = []    # each hp it had and got, as predicted
var _scored_hp: Array[int] = []   # each hp it got, once confirmed
var _rung := 0


# A tick in two functions, the one below first
#@simulate @after(_turn)
func _shoot(_delta: float, look: MarkedLook) -> void:
	steps += "shoot"
	if look.fire and not was_fire:
		shots += 1
		tank.leaked.emit(1)
		damaged.emit(2)
	was_fire = look.fire


#@simulate
func _turn(_delta: float, look: MarkedLook) -> void:
	steps = "turn "
	ticks += 1
	turned = look.yaw


#@on(damaged)
func hurt(amount: int) -> void:
	hp -= amount


#@command @with_ownership
func rename(to: String) -> void:
	called = to


#@command @sender
func claim(sender: int) -> void:
	asked_by = sender


# On this machine, and once more when the server confirms it
#@on(damaged) @local
#@on(damaged) @local @verified
func _flash(_amount: int) -> void:
	_flashes += 1


#@on(damaged) @local, @verified
func _confirm(_amount: int) -> void:
	_confirmed += 1


#@on_changed(hp) @local
func _show_hp(was: int, now: int) -> void:
	_shown_hp.append_array([was, now])


#@on_changed(hp) @local @verified
func _score_hp(now: int) -> void:
	_scored_hp.append(now)


#@on(MarkedEvents.rang) @local
func _hear_ring(_times: int) -> void:
	_rung += 1


#@command @dev @local
func _say_hello() -> String:
	return "hello from " + name
